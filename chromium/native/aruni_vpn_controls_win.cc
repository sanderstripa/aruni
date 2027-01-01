#include "chrome/browser/ui/webui_browser/aruni_vpn_controls_win.h"

#include <algorithm>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "base/base64.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/location.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "base/task/thread_pool.h"
#include "base/threading/sequence_bound.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/net/proxy_config_monitor.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/webui_browser/aruni_vpn_host_win.h"
#include "components/os_crypt/async/browser/os_crypt_async.h"
#include "components/os_crypt/async/common/encryptor.h"
#include "components/prefs/pref_service.h"
#include "components/proxy_config/proxy_config_pref_names.h"
#include "net/proxy_resolution/proxy_config_with_annotation.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "url/gurl.h"

namespace aruni {
namespace {

using Reply = base::OnceCallback<void(base::DictValue)>;
constexpr int kAruniProxyPort = 17891;

constexpr auto kAruniVpnTraffic = net::DefineNetworkTrafficAnnotation(
    "aruni_vpn_proxy", R"(
      semantics {
        sender: "Aruni VPN"
        description: "Applies the loopback proxy for an explicitly selected Aruni VPN connection."
        trigger: "The user enables their VPN connection in the browser."
        data: "Browser traffic directed to the selected local SOCKS5 listener."
        destination: OTHER
        destination_other: "Loopback on the local computer."
      }
      policy {
        cookies_allowed: NO
        setting: "Disable the VPN connection in Aruni's VPN controls."
        policy_exception_justification: "The VPN is opt-in and does not override managed proxy policies."
      })");

struct VpnSession {
  base::SequenceBound<VpnHost> host{
      // VpnHost::Stop() waits for the helper process to exit.
      base::ThreadPool::CreateSequencedTaskRunner(
          {base::MayBlock(), base::WithBaseSyncPrimitives(),
           base::TaskPriority::USER_VISIBLE}),
      /*component_mode=*/false};
  bool proxy_applied = false;
};

VpnSession& Session() {
  static base::NoDestructor<VpnSession> session;
  return *session;
}

base::DictValue Failure(std::string_view error) {
  base::DictValue result;
  result.Set("ok", false);
  result.Set("error", error);
  return result;
}

std::optional<std::string> BypassRules(const base::DictValue& settings) {
  const auto* domains = settings.FindString("directDomains");
  std::string bypass = "<-loopback>";
  if (!domains) return bypass;
  if (domains->size() > 65536) return std::nullopt;
  std::set<std::string> seen;
  for (auto line : base::SplitStringPiece(*domains, "\n", base::TRIM_WHITESPACE,
                                         base::SPLIT_WANT_NONEMPTY)) {
    if (line.starts_with("*.")) line.remove_prefix(2);
    const GURL url(line.find("://") == std::string_view::npos
                       ? base::StrCat({"https://", line})
                       : std::string(line));
    if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS() || url.has_username() ||
        url.has_password() || url.host().empty() || url.host().size() > 253 ||
        !std::ranges::all_of(url.host(), [](char c) {
          return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-';
        })) {
      return std::nullopt;
    }
    if (seen.insert(std::string(url.host())).second) {
      if (seen.size() > 500) return std::nullopt;
      base::StrAppend(&bypass, {";", url.host(), ";*.", url.host()});
    }
  }
  return bypass;
}

std::optional<base::DictValue> LoadSettings(PrefService& prefs,
                                          const os_crypt_async::Encryptor& encryptor) {
  auto encoded = prefs.GetString(kVpnSettingsPref);
  if (encoded.empty()) encoded = prefs.GetString("sonect.vpn.settings");
  if (encoded.empty()) {
    base::DictValue initial;
    initial.Set("profiles", base::ListValue());
    initial.Set("defaultProfileId", "");
    initial.Set("lastProfileId", "");
    initial.Set("directDomains", "");
    initial.Set("protocol", "vless");
    initial.Set("link", "");
    initial.Set("address", "");
    initial.Set("region", "");
    return initial;
  }
  std::string ciphertext;
  std::string json;
  if (!base::Base64Decode(encoded, &ciphertext) || !encryptor.DecryptString(ciphertext, &json)) {
    return std::nullopt;
  }
  return base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
}

void RunHost(std::string operation,
             base::DictValue request,
             std::string bypass,
             Reply reply) {
  request.Set("action", operation);
  Session().host.AsyncCall(&VpnHost::Exchange).WithArgs(std::move(request)).Then(
      base::BindOnce([](std::string operation, std::string bypass, Reply reply,
                        base::DictValue result) {
        auto& session = Session();
        if (operation == "disconnect") {
          ProxyConfigMonitor::SetAruniProxyConfig(std::nullopt);
          session.proxy_applied = false;
        }
        if (!result.FindBool("ok").value_or(false)) {
          std::move(reply).Run(std::move(result));
          return;
        }
        const bool connected = result.FindBool("connected").value_or(false);
        if (operation == "connect" && connected) {
          if (result.FindInt("port") != kAruniProxyPort) {
            std::move(reply).Run(Failure("The VPN helper returned an unexpected port"));
            return;
          }
          net::ProxyConfig config;
          config.proxy_rules().ParseFromString("socks5://127.0.0.1:17891");
          config.proxy_rules().bypass_rules.ParseFromString(bypass);
          ProxyConfigMonitor::SetAruniProxyConfig(net::ProxyConfigWithAnnotation(config, kAruniVpnTraffic));
          session.proxy_applied = true;
        }
        if (!connected && session.proxy_applied) {
          std::move(reply).Run(Failure("The VPN listener stopped. Reconnect or disconnect the VPN."));
          return;
        }
        result.Set("state", connected ? "connected" : "disconnected");
        result.Set("scope", "aruni-only");
        std::move(reply).Run(std::move(result));
      }, std::move(operation), std::move(bypass), std::move(reply)));
}

void ReadOrUpdate(base::WeakPtr<Profile> profile,
                  std::string action,
                  base::Value payload,
                  Reply reply,
                  scoped_refptr<os_crypt_async::Encryptor> encryptor) {
  if (!profile || !encryptor) {
    std::move(reply).Run(Failure("VPN storage is unavailable"));
    return;
  }
  auto* prefs = profile->GetPrefs();
  auto settings = LoadSettings(*prefs, *encryptor);
  if (!settings) {
    std::move(reply).Run(Failure("Could not decrypt saved VPN settings"));
    return;
  }
  if (action == "vpn.settings.get") {
    std::move(reply).Run(std::move(*settings));
    return;
  }
  const auto* options = payload.GetIfDict();
  if (!options) {
    std::move(reply).Run(Failure("Invalid VPN request"));
    return;
  }
  if (action == "vpn.settings.set") {
    for (const auto item : *options) settings->Set(item.first, item.second.Clone());
    const auto json = base::WriteJson(*settings);
    std::string ciphertext;
    if (!json || json->size() > 1024 * 1024 || !BypassRules(*settings) ||
        !settings->FindList("profiles") || !encryptor->EncryptString(*json, &ciphertext)) {
      std::move(reply).Run(Failure("Could not securely save the VPN settings"));
      return;
    }
    prefs->SetString(kVpnSettingsPref, base::Base64Encode(ciphertext));
    std::move(reply).Run(std::move(*settings));
    return;
  }
  if (prefs->IsManagedPreference(proxy_config::prefs::kProxy) ||
      prefs->IsManagedPreference(proxy_config::prefs::kProxyOverrideRules)) {
    std::move(reply).Run(Failure("The current profile's proxy is managed"));
    return;
  }
  const auto* profiles = settings->FindList("profiles");
  const auto* parameters = options->FindDict("payload");
  const auto* selection = parameters ? parameters->FindString("profileId") : nullptr;
  if (!selection || selection->empty()) selection = settings->FindString("lastProfileId");
  if (!selection || selection->empty()) selection = settings->FindString("defaultProfileId");
  const auto bypass = BypassRules(*settings);
  if (profiles && selection && !selection->empty() && bypass) {
    for (const auto& item : *profiles) {
      const auto* row = item.GetIfDict();
      const auto* id = row ? row->FindString("id") : nullptr;
      const auto* link = row ? row->FindString("link") : nullptr;
      if (id && *id == *selection && link &&
          (link->starts_with("vless://") || (link->starts_with("tsudoku://") || link->starts_with("sudoku://")))) {
        base::DictValue request;
        request.Set("profileId", *id);
        request.Set("url", *link);
        RunHost("connect", std::move(request), *bypass, std::move(reply));
        return;
      }
    }
  }
  std::move(reply).Run(Failure("Select an available VPN connection"));
}

}  // namespace

bool HandleVpnRequest(Profile* profile,
                      std::string_view action,
                      const base::Value& payload,
                      Reply& reply) {
  if (action == "onboarding.vpn") {
    const auto* options = payload.GetIfDict();
    const auto* link = options ? options->FindString("link") : nullptr;
    const auto* protocol = options ? options->FindString("protocol") : nullptr;
    if (profile->IsOffTheRecord() || !link || link->size() > 16384 || !protocol ||
        !((*protocol == "vless" && link->starts_with("vless://")) ||
          (*protocol == "tsudoku" && (link->starts_with("tsudoku://") || link->starts_with("sudoku://"))))) {
      std::move(reply).Run(Failure("Invalid VPN key"));
      return true;
    }
    base::DictValue validation;
    validation.Set("action", "save_profile");
    validation.Set("url", *link);
    Session().host.AsyncCall(&VpnHost::Exchange).WithArgs(std::move(validation)).Then(
        base::BindOnce([](base::WeakPtr<Profile> profile, base::DictValue options, Reply reply,
                          base::DictValue verified) {
          const auto* id = verified.FindString("id");
          if (!verified.FindBool("ok").value_or(false) || !id || id->empty()) {
            std::move(reply).Run(Failure("The VPN helper could not validate the key"));
            return;
          }
          g_browser_process->os_crypt_async()->GetInstance(base::BindOnce(
              [](base::WeakPtr<Profile> profile, base::DictValue options, std::string id,
                 Reply reply, scoped_refptr<os_crypt_async::Encryptor> encryptor) {
                if (!profile || !encryptor) {
                  std::move(reply).Run(Failure("VPN storage is unavailable"));
                  return;
                }
                auto* prefs = profile->GetPrefs();
                auto settings = LoadSettings(*prefs, *encryptor);
                auto* rows = settings ? settings->FindList("profiles") : nullptr;
                if (!rows) {
                  std::move(reply).Run(Failure("Could not read the VPN profiles"));
                  return;
                }
                auto existing = std::ranges::find_if(*rows, [&](const auto& value) {
                  const auto* row = value.GetIfDict();
                  const auto* row_id = row ? row->FindString("id") : nullptr;
                  return row_id && *row_id == id;
                });
                if (existing == rows->end()) {
                  base::DictValue row;
                  row.Set("id", id);
                  row.Set("name", "Aruni VPN");
                  for (const auto* key : {"link", "protocol", "address", "region"}) {
                    const auto* value = options.FindString(key);
                    row.Set(key, value && value->size() <= 16384 ? *value : "");
                  }
                  rows->Append(std::move(row));
                }
                settings->Set("defaultProfileId", id);
                settings->Set("lastProfileId", id);
                for (const auto* key : {"link", "protocol", "address", "region"}) {
                  const auto* value = options.FindString(key);
                  settings->Set(key, value && value->size() <= 16384 ? *value : "");
                }
                const auto json = base::WriteJson(*settings);
                std::string ciphertext;
                if (!json || json->size() > 1024 * 1024 || !encryptor->EncryptString(*json, &ciphertext)) {
                  std::move(reply).Run(Failure("Could not securely save the VPN profile"));
                  return;
                }
                prefs->SetString(kVpnSettingsPref, base::Base64Encode(ciphertext));
                base::DictValue result;
                result.Set("ok", true);
                result.Set("profileId", std::move(id));
                std::move(reply).Run(std::move(result));
              }, profile, std::move(options), *id, std::move(reply)));
        }, profile->GetWeakPtr(), options->Clone(), std::move(reply)));
    return true;
  }
  if (action == "vpn.send") {
    const auto* options = payload.GetIfDict();
    const auto* operation = options ? options->FindString("action") : nullptr;
    if (operation && *operation == "import_connect" && !profile->IsOffTheRecord()) {
      base::DictValue request;
      request.Set("action", *operation);
      Session().host.AsyncCall(&VpnHost::Exchange).WithArgs(std::move(request)).Then(std::move(reply));
      return true;
    }
    if (!operation || (*operation != "status" && *operation != "disconnect" && *operation != "connect")) {
      std::move(reply).Run(Failure("Unsupported VPN operation"));
      return true;
    }
    if (*operation != "connect") {
      RunHost(*operation, base::DictValue(), {}, std::move(reply));
      return true;
    }
  } else if (action != "vpn.settings.get" && action != "vpn.settings.set") {
    return false;
  }
  if (profile->IsOffTheRecord()) {
    std::move(reply).Run(Failure("Change VPN settings in a regular browser window"));
    return true;
  }
  g_browser_process->os_crypt_async()->GetInstance(base::BindOnce(
      &ReadOrUpdate, profile->GetWeakPtr(), std::string(action), payload.Clone(), std::move(reply)));
  return true;
}

}  // namespace aruni
