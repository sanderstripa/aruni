#include "chrome/browser/ui/webui_browser/aruni_mcp_host.h"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "base/path_service.h"
#include "base/rand_util.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/download/download_prefs.h"
#include "chrome/browser/platform_util.h"
#include "chrome/common/chrome_paths.h"
#include "content/public/browser/file_select_listener.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "third_party/blink/public/mojom/choosers/file_chooser.mojom.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_attributes_entry.h"
#include "chrome/browser/profiles/profile_attributes_storage.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/profiles/profile_window.h"
#include "chrome/browser/profiles/profiles_state.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/startup/startup_types.h"
#include "ui/base/base_window.h"
#include "chrome/browser/ui/webui_browser/aruni_mcp_audit.h"
#include "chrome/browser/ui/webui_browser/aruni_mcp_policy.h"
#include "chrome/browser/ui/webui_browser/aruni_mcp_server.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "crypto/sha2.h"

namespace aruni {
namespace {

struct HostState {
  std::unique_ptr<McpServer> server;
  raw_ptr<BrowserWindowInterface> ai_browser = nullptr;
  bool login_required = false;
  std::string login_url;
  std::vector<McpStateCallback> observers;
  bool started = false;
  std::string client_name = "unknown";
  int confirm_id = 0;
  int next_confirm_id = 0;
  McpConfirmPrompt confirm;
  base::OnceCallback<void(std::string)> confirm_done;
  std::string pending_upload;
};

HostState& State() {
  static base::NoDestructor<HostState> state;
  return *state;
}

PrefService* LocalState() {
  return g_browser_process ? g_browser_process->local_state() : nullptr;
}

void Notify() {
  for (auto& observer : State().observers) {
    observer.Run();
  }
}

std::string HashKey(std::string_view key) {
  return base::HexEncode(crypto::SHA256HashString(key));
}

std::string GenerateKey() {
  return base::HexEncode(base::RandBytesAsVector(32));
}

void ApplyListenState() {
  auto* prefs = LocalState();
  auto& state = State();
  if (!prefs) {
    return;
  }
  const bool enabled = prefs->GetBoolean(mcp::kMcpEnabledPref);
  const auto hash = prefs->GetString(mcp::kMcpKeyHashPref);
  const int port = prefs->GetInteger(mcp::kMcpPortPref) > 0
                       ? prefs->GetInteger(mcp::kMcpPortPref)
                       : mcp::kDefaultPort;
  if (!enabled || hash.empty()) {
    if (state.server) {
      state.server->Stop();
    }
    Notify();
    return;
  }
  if (!state.server) {
    state.server = std::make_unique<McpServer>();
  }
  if (!state.server->listening() || state.server->port() != port) {
    state.server->Start(port, hash);
  }
  Notify();
}

Profile* FindAiProfile() {
  auto* manager = g_browser_process ? g_browser_process->profile_manager() : nullptr;
  auto* prefs = LocalState();
  if (!manager || !prefs) {
    return nullptr;
  }
  const auto stored = prefs->GetString(mcp::kMcpAiProfilePathPref);
  if (!stored.empty()) {
    for (auto* profile : manager->GetLoadedProfiles()) {
      if (profile && profile->GetPath().AsUTF8Unsafe() == stored && IsAiProfile(profile)) {
        return profile;
      }
    }
  }
  for (auto* profile : manager->GetLoadedProfiles()) {
    if (IsAiProfile(profile)) {
      return profile;
    }
  }
  return nullptr;
}

mcp::AllowlistEntry EntryFromDict(const base::DictValue& dict) {
  mcp::AllowlistEntry entry;
  if (const auto* host = dict.FindString("host")) {
    entry.host = mcp::CanonicalHost(*host);
  }
  if (const auto* scheme = dict.FindString("scheme")) {
    entry.scheme = *scheme;
  }
  entry.port = dict.FindInt("port").value_or(0);
  entry.include_subdomains = dict.FindBool("includeSubdomains").value_or(false);
  if (const auto* level = dict.FindString("level")) {
    entry.level = *level == "act" ? "act" : "read";
  }
  return entry;
}

base::DictValue EntryToDict(const mcp::AllowlistEntry& entry) {
  base::DictValue dict;
  dict.Set("host", entry.host);
  dict.Set("scheme", entry.scheme);
  dict.Set("port", entry.port);
  dict.Set("includeSubdomains", entry.include_subdomains);
  dict.Set("level", entry.level);
  return dict;
}

bool SameEntry(const mcp::AllowlistEntry& left, const mcp::AllowlistEntry& right) {
  return left.host == right.host && left.scheme == right.scheme && left.port == right.port &&
         left.include_subdomains == right.include_subdomains;
}

base::DictValue OwnerDenied(std::string error) {
  base::DictValue result;
  result.Set("ok", false);
  result.Set("error", std::move(error));
  return result;
}

bool RequireOwner(Profile* caller, base::DictValue* result, std::string error) {
  if (!mcp::OwnerMayChangeMcpRights(IsAiProfile(caller))) {
    *result = OwnerDenied(std::move(error));
    return false;
  }
  return true;
}

void MarkAiProfile(Profile* profile) {
  if (!profile) {
    return;
  }
  profile->GetPrefs()->SetBoolean(mcp::kAiProfilePref, true);
  ApplyAiDownloadFolder(profile);
  profile->GetPrefs()->SetString("profile.name", "AI-профиль");
  if (auto* prefs = LocalState()) {
    prefs->SetString(mcp::kMcpAiProfilePathPref, profile->GetPath().AsUTF8Unsafe());
  }
  if (auto* manager = g_browser_process->profile_manager()) {
    if (auto* entry = manager->GetProfileAttributesStorage().GetProfileAttributesWithPath(
            profile->GetPath())) {
      entry->SetLocalProfileName(u"AI-профиль", false);
      // Hidden creation marks a profile omitted. The owner asked for the AI
      // profile to appear in the regular profile list.
      if (entry->IsOmitted()) {
        entry->SetIsOmitted(false);
      }
      if (entry->IsEphemeral()) {
        entry->SetIsEphemeral(false);
      }
    }
  }
}

}  // namespace

bool IsAiProfile(const Profile* profile) {
  return profile && !profile->IsOffTheRecord() &&
         profile->GetPrefs()->GetBoolean(mcp::kAiProfilePref);
}

bool IsMcpEnabled() {
  auto* prefs = LocalState();
  return prefs && prefs->GetBoolean(mcp::kMcpEnabledPref);
}

bool IsMcpListening() {
  return State().server && State().server->listening();
}

int McpBoundPort() {
  return State().server && State().server->listening() ? State().server->port() : 0;
}

mcp::SitePolicy CurrentMcpSitePolicy() {
  mcp::SitePolicy policy;
  auto* prefs = LocalState();
  if (!prefs) {
    return policy;
  }
  policy.allowlist_enabled = prefs->GetBoolean(mcp::kAllowlistEnabledPref);
  for (const auto& item : prefs->GetList(mcp::kAllowlistPref)) {
    if (!item.is_dict()) {
      continue;
    }
    auto entry = EntryFromDict(item.GetDict());
    if (!entry.host.empty()) {
      policy.entries.push_back(std::move(entry));
    }
  }
  return policy;
}

std::vector<std::string> CurrentMcpDisabledTools() {
  std::vector<std::string> disabled;
  auto* prefs = LocalState();
  if (!prefs) {
    return disabled;
  }
  const auto& tools = prefs->GetDict(mcp::kToolsPref);
  for (const auto name : mcp::KnownTools()) {
    if (tools.FindBool(name).has_value() && !tools.FindBool(name).value()) {
      disabled.emplace_back(name);
    }
  }
  return disabled;
}

bool McpToolEnabled(std::string_view name) {
  return mcp::ToolEnabled(name, CurrentMcpDisabledTools());
}

void SetCurrentMcpClientName(std::string name) {
  State().client_name = mcp::SanitizeAuditClient(name);
}

std::string CurrentMcpClientName() {
  return State().client_name.empty() ? "unknown" : State().client_name;
}

void EnsureMcpHostStarted() {
  auto& state = State();
  if (state.started) {
    ApplyListenState();
    return;
  }
  state.started = true;
  if (auto* profile = FindAiProfile()) {
    ApplyAiDownloadFolder(profile);
  }
  if (auto* prefs = LocalState()) {
    if (prefs->GetInteger(mcp::kMcpPortPref) <= 0) {
      prefs->SetInteger(mcp::kMcpPortPref, mcp::kDefaultPort);
    }
    if (!prefs->HasPrefPath(mcp::kAllowlistEnabledPref)) {
      prefs->SetBoolean(mcp::kAllowlistEnabledPref, true);
    }
  }
  ApplyListenState();
}

void ShutdownMcpHost() {
  auto& state = State();
  if (state.server) {
    state.server->Stop();
    state.server.reset();
  }
  state.started = false;
}

base::DictValue McpSettingsSnapshot() {
  EnsureMcpHostStarted();
  auto* prefs = LocalState();
  base::DictValue result;
  const int port = prefs && prefs->GetInteger(mcp::kMcpPortPref) > 0
                       ? prefs->GetInteger(mcp::kMcpPortPref)
                       : mcp::kDefaultPort;
  result.Set("enabled", IsMcpEnabled());
  result.Set("listening", IsMcpListening());
  result.Set("port", port);
  result.Set("endpoint", std::string("http://127.0.0.1:") + base::NumberToString(port) +
                             mcp::kEndpointPath);
  result.Set("protocol", mcp::kProtocolVersion);
  result.Set("hasKey", prefs && !prefs->GetString(mcp::kMcpKeyHashPref).empty());
  result.Set("loginRequired", State().login_required);
  result.Set("loginUrl", State().login_url);
  result.Set("aiProfileReady", FindAiProfile() != nullptr);
  result.Set("aiWindowOpen", FindAiBrowser() != nullptr);
  result.Set("bridgeName", "aruni-mcp-bridge.exe");
  base::FilePath exe_dir;
  if (base::PathService::Get(base::DIR_EXE, &exe_dir)) {
    result.Set("bridgePath",
               exe_dir.Append(FILE_PATH_LITERAL("aruni-mcp-bridge.exe")).AsUTF8Unsafe());
  }
  const auto policy = CurrentMcpSitePolicy();
  result.Set("allowlistEnabled", policy.allowlist_enabled);
  result.Set("navigatePolicy", policy.allowlist_enabled ? "allowlist-deny-by-default"
                                                        : "unrestricted-http-in-ai-profile");
  base::ListValue entries;
  for (const auto& entry : policy.entries) {
    entries.Append(EntryToDict(entry));
  }
  result.Set("allowlist", std::move(entries));
  base::DictValue tools;
  const auto disabled = CurrentMcpDisabledTools();
  for (const auto name : mcp::KnownTools()) {
    bool enabled = true;
    for (const auto& item : disabled) {
      if (item == name) {
        enabled = false;
      }
    }
    tools.Set(name, enabled);
  }
  result.Set("tools", std::move(tools));
  result.Set("auditRetentionDays", mcp::kAuditRetentionDays);
  result.Set("filesFolder", McpFilesFolderPath());
  result.Set("confirmTimeoutSeconds", mcp::kConfirmTimeoutSeconds);
  return result;
}

base::DictValue SetMcpEnabled(Profile* caller, bool enabled) {
  base::DictValue result;
  if (!mcp::OwnerMayChangeMcpRights(IsAiProfile(caller))) {
    result.Set("ok", false);
    result.Set("error", "The AI profile cannot change MCP rights");
    return result;
  }
  auto* prefs = LocalState();
  if (!prefs) {
    result.Set("ok", false);
    result.Set("error", "Local state is unavailable");
    return result;
  }
  prefs->SetBoolean(mcp::kMcpEnabledPref, enabled);
  if (!enabled) {
    StopMcpFromOwner(caller);
  }
  ApplyListenState();
  result.Set("ok", true);
  result.Merge(McpSettingsSnapshot());
  return result;
}

base::DictValue IssueMcpKey(Profile* caller) {
  base::DictValue result;
  if (!mcp::OwnerMayChangeMcpRights(IsAiProfile(caller))) {
    result.Set("ok", false);
    result.Set("error", "The AI profile cannot issue a connection key");
    return result;
  }
  auto* prefs = LocalState();
  if (!prefs) {
    result.Set("ok", false);
    result.Set("error", "Local state is unavailable");
    return result;
  }
  const auto key = GenerateKey();
  prefs->SetString(mcp::kMcpKeyHashPref, HashKey(key));
  if (State().server) {
    State().server->DisconnectClients();
  }
  ApplyListenState();
  result.Set("ok", true);
  result.Set("key", key);
  result.Merge(McpSettingsSnapshot());
  return result;
}

base::DictValue RevokeMcpKey(Profile* caller) {
  base::DictValue result;
  if (!mcp::OwnerMayChangeMcpRights(IsAiProfile(caller))) {
    result.Set("ok", false);
    result.Set("error", "The AI profile cannot revoke the connection key");
    return result;
  }
  auto* prefs = LocalState();
  if (!prefs) {
    result.Set("ok", false);
    result.Set("error", "Local state is unavailable");
    return result;
  }
  prefs->SetString(mcp::kMcpKeyHashPref, "");
  if (State().server) {
    State().server->DisconnectClients();
    State().server->Stop();
  }
  ApplyListenState();
  result.Set("ok", true);
  result.Merge(McpSettingsSnapshot());
  return result;
}

base::DictValue OpenAiProfileWindow(Profile* caller) {
  base::DictValue result;
  if (!mcp::OwnerMayChangeMcpRights(IsAiProfile(caller))) {
    result.Set("ok", false);
    result.Set("error", "Open the AI profile from the owner window");
    return result;
  }
  EnsureAiProfileWindow(base::DoNothing());
  result.Set("ok", true);
  result.Merge(McpSettingsSnapshot());
  return result;
}

base::DictValue SetMcpAllowlistEnabled(Profile* caller, bool enabled) {
  base::DictValue result;
  if (!RequireOwner(caller, &result, "The AI profile cannot change the site allowlist")) {
    return result;
  }
  auto* prefs = LocalState();
  if (!prefs) {
    return OwnerDenied("Local state is unavailable");
  }
  prefs->SetBoolean(mcp::kAllowlistEnabledPref, enabled);
  result.Set("ok", true);
  result.Merge(McpSettingsSnapshot());
  Notify();
  return result;
}

base::DictValue AddMcpAllowlistEntry(Profile* caller, const base::DictValue& payload) {
  base::DictValue result;
  if (!RequireOwner(caller, &result, "The AI profile cannot change the site allowlist")) {
    return result;
  }
  auto* prefs = LocalState();
  if (!prefs) {
    return OwnerDenied("Local state is unavailable");
  }
  const auto* input = payload.FindString("input");
  mcp::AllowlistEntry entry;
  std::string error;
  if (!input || !mcp::ParseAllowlistInput(*input,
                                          payload.FindBool("includeSubdomains").value_or(false),
                                          payload.FindString("level") ? *payload.FindString("level")
                                                                      : "read",
                                          &entry, &error)) {
    return OwnerDenied("Invalid allowlist entry");
  }
  ScopedListPrefUpdate update(prefs, mcp::kAllowlistPref);
  for (const auto& item : update.Get()) {
    if (item.is_dict() && SameEntry(EntryFromDict(item.GetDict()), entry)) {
      return OwnerDenied("This site is already on the allowlist");
    }
  }
  update->Append(EntryToDict(entry));
  result.Set("ok", true);
  result.Merge(McpSettingsSnapshot());
  Notify();
  return result;
}

base::DictValue UpdateMcpAllowlistEntry(Profile* caller, const base::DictValue& payload) {
  base::DictValue result;
  if (!RequireOwner(caller, &result, "The AI profile cannot change the site allowlist")) {
    return result;
  }
  auto* prefs = LocalState();
  if (!prefs) {
    return OwnerDenied("Local state is unavailable");
  }
  const auto target = EntryFromDict(payload);
  const auto* level = payload.FindString("level");
  if (target.host.empty() || !level || (*level != "read" && *level != "act")) {
    return OwnerDenied("Invalid allowlist entry");
  }
  ScopedListPrefUpdate update(prefs, mcp::kAllowlistPref);
  bool found = false;
  for (auto& item : update.Get()) {
    if (!item.is_dict()) {
      continue;
    }
    auto entry = EntryFromDict(item.GetDict());
    if (!SameEntry(entry, target)) {
      continue;
    }
    item.GetDict().Set("level", *level);
    if (payload.FindBool("includeSubdomains").has_value()) {
      item.GetDict().Set("includeSubdomains", payload.FindBool("includeSubdomains").value());
    }
    found = true;
    break;
  }
  if (!found) {
    return OwnerDenied("Allowlist entry was not found");
  }
  result.Set("ok", true);
  result.Merge(McpSettingsSnapshot());
  Notify();
  return result;
}

base::DictValue RemoveMcpAllowlistEntry(Profile* caller, const base::DictValue& payload) {
  base::DictValue result;
  if (!RequireOwner(caller, &result, "The AI profile cannot change the site allowlist")) {
    return result;
  }
  auto* prefs = LocalState();
  if (!prefs) {
    return OwnerDenied("Local state is unavailable");
  }
  const auto target = EntryFromDict(payload);
  ScopedListPrefUpdate update(prefs, mcp::kAllowlistPref);
  update->EraseIf([&](const base::Value& item) {
    return item.is_dict() && SameEntry(EntryFromDict(item.GetDict()), target);
  });
  result.Set("ok", true);
  result.Merge(McpSettingsSnapshot());
  Notify();
  return result;
}

base::DictValue SetMcpToolEnabled(Profile* caller, std::string_view tool, bool enabled) {
  base::DictValue result;
  if (!RequireOwner(caller, &result, "The AI profile cannot change MCP tool rights")) {
    return result;
  }
  if (!mcp::IsKnownTool(tool)) {
    return OwnerDenied("Unknown tool");
  }
  auto* prefs = LocalState();
  if (!prefs) {
    return OwnerDenied("Local state is unavailable");
  }
  ScopedDictPrefUpdate update(prefs, mcp::kToolsPref);
  update->Set(tool, enabled);
  result.Set("ok", true);
  result.Merge(McpSettingsSnapshot());
  Notify();
  return result;
}

base::DictValue QueryMcpAuditForOwner(Profile* caller, const base::DictValue& filter) {
  base::DictValue result;
  if (!RequireOwner(caller, &result, "The AI profile cannot read the audit log")) {
    return result;
  }
  const auto* day = filter.FindString("day");
  const auto* site = filter.FindString("site");
  return QueryMcpAudit(day ? *day : "", site ? *site : "");
}

base::DictValue ExportMcpAuditForOwner(Profile* caller, const base::DictValue& filter) {
  base::DictValue result;
  if (!RequireOwner(caller, &result, "The AI profile cannot export the audit log")) {
    return result;
  }
  const auto* format = filter.FindString("format");
  const auto* day = filter.FindString("day");
  const auto* site = filter.FindString("site");
  return ExportMcpAudit(format ? *format : "json", day ? *day : "", site ? *site : "");
}

base::DictValue ClearMcpAuditForOwner(Profile* caller) {
  base::DictValue result;
  if (!RequireOwner(caller, &result, "The AI profile cannot clear the audit log")) {
    return result;
  }
  return ClearMcpAudit();
}

void StopMcpFromOwner(Profile* caller) {
  if (caller && !mcp::OwnerMayChangeMcpRights(IsAiProfile(caller)) &&
      !IsAiProfile(caller)) {
    return;
  }
  // Stop is available to the owner in the AI-profile window as well.
  if (State().server) {
    State().server->DisconnectClients();
  }
  CancelMcpConfirmation("stopped");
  State().pending_upload.clear();
  State().login_required = false;
  State().login_url.clear();
  Notify();
}

void SetLoginRequiredBanner(bool required, std::string url) {
  State().login_required = required;
  State().login_url = std::move(url);
  if (auto* profile = FindAiProfile()) {
    profile->GetPrefs()->SetBoolean(mcp::kLoginRequiredPref, required);
  }
  Notify();
}

bool LoginRequiredBanner() {
  return State().login_required;
}

std::string LoginRequiredUrl() {
  return State().login_url;
}

void RegisterAiWindow(BrowserWindowInterface* browser) {
  if (browser && IsAiProfile(browser->GetProfile())) {
    State().ai_browser = browser;
    Notify();
  }
}

void UnregisterAiWindow(BrowserWindowInterface* browser) {
  if (State().ai_browser == browser) {
    State().ai_browser = nullptr;
    Notify();
  }
}

BrowserWindowInterface* FindAiBrowser() {
  if (State().ai_browser) {
    return State().ai_browser;
  }
  for (BrowserWindowInterface* browser : GetAllBrowserWindowInterfaces()) {
    if (browser && IsAiProfile(browser->GetProfile()) && browser->GetWindow() &&
        browser->GetWindow()->IsVisible()) {
      State().ai_browser = browser;
      return browser;
    }
  }
  return nullptr;
}

void EnsureAiProfileWindow(base::OnceCallback<void(BrowserWindowInterface*)> done) {
  if (auto* existing = FindAiBrowser()) {
    existing->GetWindow()->Show();
    existing->GetWindow()->Activate();
    std::move(done).Run(existing);
    return;
  }
  if (auto* profile = FindAiProfile()) {
    profiles::FindOrCreateNewWindowForProfile(
        profile, chrome::startup::IsProcessStartup::kNo,
        chrome::startup::IsFirstRun::kNo, /*always_create=*/true);
    std::move(done).Run(FindAiBrowser());
    return;
  }
  auto* manager = g_browser_process ? g_browser_process->profile_manager() : nullptr;
  if (!manager || !profiles::IsProfileCreationAllowed()) {
    std::move(done).Run(nullptr);
    return;
  }
  ProfileManager::CreateMultiProfileAsync(
      u"AI-профиль",
      manager->GetProfileAttributesStorage().ChooseAvatarIconIndexForNewProfile(),
      /*is_hidden=*/false,
      base::BindOnce(
          [](base::OnceCallback<void(BrowserWindowInterface*)> done, Profile* profile) {
            if (!profile) {
              std::move(done).Run(nullptr);
              return;
            }
            MarkAiProfile(profile);
            profiles::FindOrCreateNewWindowForProfile(
                profile, chrome::startup::IsProcessStartup::kNo,
                chrome::startup::IsFirstRun::kNo, /*always_create=*/true);
            std::move(done).Run(FindAiBrowser());
          },
          std::move(done)));
}

void AddMcpStateObserver(McpStateCallback callback) {
  State().observers.push_back(std::move(callback));
}

base::FilePath FilesFolderPath() {
  base::FilePath root;
  if (auto* prefs = LocalState()) {
    const auto stored = prefs->GetString(mcp::kMcpAiProfilePathPref);
    if (!stored.empty()) {
      root = base::FilePath::FromUTF8Unsafe(stored);
    }
  }
  if (root.empty() && base::PathService::Get(chrome::DIR_USER_DATA, &root)) {
    root = root.Append(FILE_PATH_LITERAL("AI-профиль"));
  }
  if (root.empty()) {
    root = base::FilePath(FILE_PATH_LITERAL("Aruni AI"));
    return root;
  }
  return root.Append(FILE_PATH_LITERAL("Aruni AI"));
}

std::string McpFilesFolderPath() {
  return FilesFolderPath().AsUTF8Unsafe();
}

std::optional<McpConfirmPrompt> PendingMcpConfirmPrompt() {
  if (State().confirm_id <= 0) {
    return std::nullopt;
  }
  return State().confirm;
}

void FinishConfirmation(std::string decision) {
  auto& state = State();
  auto done = std::move(state.confirm_done);
  state.confirm_id = 0;
  state.confirm = {};
  Notify();
  if (done) {
    std::move(done).Run(std::move(decision));
  }
}

void RequestMcpConfirmation(McpConfirmPrompt prompt,
                            base::OnceCallback<void(std::string decision)> done) {
  if (State().confirm_id > 0) {
    FinishConfirmation("denied");
  }
  auto& state = State();
  state.next_confirm_id += 1;
  state.confirm_id = state.next_confirm_id;
  prompt.id = state.confirm_id;
  prompt.client = CurrentMcpClientName();
  state.confirm = std::move(prompt);
  state.confirm_done = std::move(done);
  Notify();
  const int id = state.confirm_id;
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(
          [](int id) {
            if (State().confirm_id == id) {
              FinishConfirmation("timeout");
            }
          },
          id),
      base::Seconds(mcp::kConfirmTimeoutSeconds));
}

bool RespondMcpConfirmation(Profile* caller, int id, std::string_view decision) {
  if (!caller || State().confirm_id != id) {
    return false;
  }
  if (decision != "allow" && decision != "deny") {
    return false;
  }
  FinishConfirmation(decision == "allow" ? "allowed" : "denied");
  return true;
}

void CancelMcpConfirmation(std::string_view decision) {
  if (State().confirm_id <= 0) {
    return;
  }
  FinishConfirmation(std::string(decision));
}

base::DictValue OpenMcpFilesFolder(Profile* caller) {
  base::DictValue result;
  if (!RequireOwner(caller, &result, "The AI profile cannot open the MCP files folder")) {
    return result;
  }
  const auto folder = FilesFolderPath();
  base::CreateDirectory(folder);
  platform_util::OpenItem(caller, folder, platform_util::OPEN_FOLDER,
                          platform_util::OpenOperationCallback());
  result.Set("ok", true);
  result.Set("filesFolder", folder.AsUTF8Unsafe());
  return result;
}

void SetPendingAiUpload(std::string path) {
  State().pending_upload = std::move(path);
}

std::string TakePendingAiUpload() {
  std::string path = State().pending_upload;
  State().pending_upload.clear();
  return path;
}

bool ConfineAiDownloadPath(std::string_view path) {
  return mcp::PathIsInsideFolder(McpFilesFolderPath(), path);
}

void ApplyAiDownloadFolder(Profile* profile) {
  if (!profile || !IsAiProfile(profile)) {
    return;
  }
  const auto folder = FilesFolderPath();
  base::CreateDirectory(folder);
  if (auto* prefs = DownloadPrefs::FromBrowserContext(profile)) {
    prefs->SetDownloadPath(folder);
  }
}

bool MaybeInterceptAiFileChooser(content::RenderFrameHost* render_frame_host,
                                 content::FileSelectListener* listener) {
  if (!render_frame_host || !listener) {
    return false;
  }
  auto* contents = content::WebContents::FromRenderFrameHost(render_frame_host);
  if (!contents) {
    return false;
  }
  auto* profile = Profile::FromBrowserContext(contents->GetBrowserContext());
  if (!IsAiProfile(profile)) {
    return false;
  }
  const auto pending = TakePendingAiUpload();
  if (pending.empty() || !mcp::PathIsInsideFolder(McpFilesFolderPath(), pending)) {
    if (!pending.empty()) {
      listener->FileSelectionCanceled();
      return true;
    }
    return false;
  }
  const auto path = base::FilePath::FromUTF8Unsafe(pending);
  if (!base::PathExists(path) || base::DirectoryExists(path)) {
    listener->FileSelectionCanceled();
    return true;
  }
  std::vector<blink::mojom::FileChooserFileInfoPtr> files;
  files.push_back(blink::mojom::FileChooserFileInfo::NewNativeFile(
      blink::mojom::NativeFileInfo::New(path, path.BaseName().AsUTF16Unsafe(),
                                        std::vector<std::u16string>())));
  listener->FileSelected(std::move(files), base::FilePath(),
                         blink::mojom::FileChooserParams::Mode::kOpen);
  return true;
}

}  // namespace aruni
