#include "chrome/browser/ui/webui_browser/aruni_message_handler.h"

#include <algorithm>
#include <array>
#include <optional>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

#include "base/containers/fixed_flat_map.h"
#include "base/base64.h"
#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/i18n/case_conversion.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/location.h"
#include "base/memory/ref_counted_memory.h"
#include "base/strings/escape.h"
#include "base/numerics/safe_conversions.h"
#include "base/no_destructor.h"
#include "base/process/launch.h"
#include "base/process/process_handle.h"
#include "chrome/browser/lifetime/application_lifetime.h"
#include "base/path_service.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/bind_post_task.h"
#include "base/task/thread_pool.h"
#include "base/version_info/version_info.h"
#include "build/build_config.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/autocomplete/chrome_autocomplete_provider_client.h"
#include "chrome/browser/autocomplete/chrome_autocomplete_scheme_classifier.h"
#include "chrome/browser/bookmarks/bookmark_model_factory.h"
#include "chrome/browser/bookmarks/bookmark_html_writer.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/history/history_service_factory.h"
#include "chrome/browser/platform_util.h"
#include "chrome/browser/prefs/session_startup_pref.h"
#include "chrome/browser/profiles/delete_profile_helper.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_attributes_entry.h"
#include "chrome/browser/profiles/profile_attributes_storage.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/profiles/profile_metrics.h"
#include "chrome/browser/profiles/profile_window.h"
#include "chrome/browser/profiles/profiles_state.h"
#include "chrome/browser/reading_list/reading_list_model_factory.h"
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "chrome/browser/ssl/chrome_security_state_util.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/importer/importer_list.h"
#include "chrome/browser/importer/external_process_importer_host.h"
#include "chrome/browser/importer/profile_writer.h"
#include "chrome/browser/profiles/keep_alive/scoped_profile_keep_alive.h"
#include "chrome/browser/profiles/keep_alive/profile_keep_alive_types.h"
#include "chrome/browser/extensions/api/passwords_private/passwords_private_delegate.h"
#include "chrome/browser/extensions/api/passwords_private/passwords_private_delegate_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/extensions/extensions_container.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/select_file_policy/chrome_select_file_policy.h"
#include "chrome/browser/ui/thumbnails/thumbnail_tab_helper.h"
#include "chrome/browser/ui/toolbar/toolbar_action_view_model.h"
#include "chrome/browser/ui/toolbar/toolbar_actions_model.h"
#include "chrome/browser/ui/webui_browser/aruni_mcp_host.h"
#include "chrome/browser/ui/webui_browser/aruni_permission_prompt.h"
#include "chrome/browser/ui/webui_browser/aruni_version.h"
#include "content/public/browser/weak_document_ptr.h"
#include "chrome/browser/ui/webui_browser/webui_browser_window.h"
#include "chrome/common/chrome_isolated_world_ids.h"
#include "chrome/common/chrome_paths.h"
#include "chrome/common/pref_names.h"
#include "chrome/grit/webui_browser_resources.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_utils.h"
#include "components/browser_apis/tab_strip/types/node_id.h"
#include "components/content_settings/core/browser/content_settings_info.h"
#include "components/content_settings/core/browser/content_settings_registry.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/favicon/content/content_favicon_driver.h"
#include "components/find_in_page/find_tab_helper.h"
#include "components/find_in_page/find_types.h"
#include "components/history/core/browser/history_service.h"
#include "components/history/core/browser/history_database.h"
#include "components/history/core/browser/history_db_task.h"
#include "components/user_data_importer/common/imported_bookmark_entry.h"
#include "base/environment.h"
#include "components/autofill/core/browser/webdata/autocomplete/autocomplete_entry.h"
#include "components/autofill/core/common/autofill_prefs.h"
#include "components/history/core/common/pref_names.h"
#include "components/omnibox/browser/autocomplete_controller_config.h"
#include "components/omnibox/browser/autocomplete_provider.h"
#include "components/performance_manager/public/freezing/freezing.h"
#include "components/performance_manager/public/performance_manager.h"
#include "components/password_manager/core/browser/import/csv_password.h"
#include "components/password_manager/core/browser/import/csv_password_sequence.h"
#include "components/password_manager/core/browser/import/password_importer.h"
#include "components/password_manager/core/browser/ui/credential_ui_entry.h"
#include "components/os_crypt/async/browser/os_crypt_async.h"
#include "components/os_crypt/async/common/encryptor.h"
#include "components/user_data_importer/utility/bookmark_parser.h"
#include "components/sessions/content/session_tab_helper.h"
#include "components/sessions/core/session_command.h"
#include "components/sessions/core/session_service_commands.h"
#include "components/sessions/core/session_types.h"
#include "base/files/file_util.h"
#include "base/files/file_enumerator.h"
#include "base/files/scoped_temp_dir.h"
#include "base/base64url.h"
#include "base/rand_util.h"
#include "base/files/file.h"
#include "base/numerics/byte_conversions.h"
#include "base/containers/span_reader.h"
#include "content/public/browser/download_item_utils.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "components/reading_list/core/reading_list_entry.h"
#include "components/reading_list/core/reading_list_model.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_service.h"
#include "components/tabs/public/tab_interface.h"
#include "components/url_formatter/url_fixer.h"
#include "components/zoom/zoom_controller.h"
#include "content/public/browser/navigation_controller.h"
#include "base/memory/raw_ptr.h"
#include "base/supports_user_data.h"
#include "content/public/browser/browsing_data_filter_builder.h"
#include "components/viz/common/frame_sinks/copy_output_result.h"
#include "chrome/browser/ui/webui_browser/aruni_browser_cleanup.h"
#include "chrome/browser/ui/webui_browser/aruni_vision_context.h"
#include "content/public/browser/render_widget_host_view.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_ui.h"
#include "content/public/common/referrer.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/api/extension_action/action_info.h"
#include "extensions/common/extension.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "net/base/is_potentially_trustworthy.h"
#include "net/base/url_util.h"
#include "crypto/sha2.h"
#include "sql/database.h"
#include "sql/statement.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/cpp/simple_url_loader_stream_consumer.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/base/page_transition_types.h"
#include "ui/base/models/image_model.h"
#include "ui/base/resource/resource_bundle.h"
#include "ui/gfx/codec/png_codec.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/image/image.h"
#include "ui/shell_dialogs/selected_file_info.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "url/third_party/mozilla/url_parse.h"

#if BUILDFLAG(IS_WIN)
#include "base/base_paths_win.h"
#include "base/win/default_apps_util.h"
#include "chrome/browser/ui/webui_browser/aruni_video_network.h"
#include "chrome/browser/net/aruni_adblock_win.h"
#include "base/win/default_apps_util.h"
#include "base/win/registry.h"
#include "base/win/message_window.h"
#include "chrome/browser/ui/webui_browser/aruni_menu_win.h"
#include "chrome/browser/ui/webui_browser/aruni_vpn_controls_win.h"
#include "chrome/browser/ui/webui_browser/aruni_vpn_host_win.h"
#include "ui/base/clipboard/clipboard.h"
#include "ui/base/clipboard/scoped_clipboard_writer.h"
#include "ui/native_theme/native_theme.h"
#include "ui/views/win/hwnd_util.h"
#endif

class AruniTranslationDownload : public network::SimpleURLLoaderStreamConsumer {
 public:
  using Reply = base::OnceCallback<void(AruniTranslationDownload*, bool, std::string)>;
  AruniTranslationDownload(std::unique_ptr<network::SimpleURLLoader> loader, Reply reply)
      : loader_(std::move(loader)), reply_(std::move(reply)) {}

  void Start(network::mojom::URLLoaderFactory* factory) {
    loader_->DownloadAsStream(factory, this);
  }

 private:
  void OnDataReceived(std::string_view chunk, base::OnceClosure resume) override {
    constexpr size_t kMaxModelBytes = 48 * 1024 * 1024;
    if (chunk.size() > kMaxModelBytes - bytes_.size()) {
      OnComplete(false);
      return;
    }
    bytes_.append(chunk);
    std::move(resume).Run();
  }

  void OnComplete(bool success) override {
    const bool downloaded = success && !bytes_.empty();
    auto callback = std::move(reply_);
    std::move(callback).Run(this, downloaded, std::move(bytes_));
  }

  void OnRetry(base::OnceClosure retry) override {
    bytes_.clear();
    std::move(retry).Run();
  }

  std::unique_ptr<network::SimpleURLLoader> loader_;
  Reply reply_;
  std::string bytes_;
};

class AruniTabsHtmlParser {
 public:
  void Parse(const base::FilePath& path,
             user_data_importer::BookmarkParser::BookmarkParsingCallback callback) {
    using Error = user_data_importer::BookmarkParser::BookmarkParsingError;
    const auto size = base::GetFileSize(path);
    if (!size || *size > 32 * 1024 * 1024) {
      std::move(callback).Run(base::unexpected(size ? Error::kTooBig : Error::kFailedToReadFile));
      return;
    }
    parser_ = user_data_importer::MakeBookmarkParser();
    parser_->Parse(path, std::move(callback));
  }

 private:
  std::unique_ptr<user_data_importer::BookmarkParser> parser_;
};

struct AruniMessageHandler::VideoDocument {
#if BUILDFLAG(IS_WIN)
  content::WeakDocumentPtr document;
  int generation = 0;
  bool polling = false;
  std::string watcher;
  std::map<std::string, std::unique_ptr<aruni::VideoRequest>> requests;
#endif
};

namespace {
#if BUILDFLAG(IS_WIN)
class AruniUpdateSession {
 public:
  static bool HasUpdater() {
    return base::PathExists(UpdatePath());
  }

  base::DictValue Perform(std::string_view operation) {
    if (operation == "check" && (state_ == 0 || state_ == 2 || state_ == 7)) {
      if (!window_.hwnd() &&
          !window_.Create(base::BindRepeating(&AruniUpdateSession::OnMessage,
                                              base::Unretained(this)))) {
        return Error("Could not create update message window");
      }
      state_ = 1;
      value_ = 0;
      install_requested_ = false;
      base::CommandLine command(UpdatePath());
      command.AppendArg(base::NumberToString(base::GetCurrentProcId()));
      command.AppendArg(base::NumberToString(
          reinterpret_cast<uintptr_t>(window_.hwnd())));
      command.AppendArg("-");
      base::LaunchOptions options;
      options.environment[L"ARUNI_UPDATE_USER_DATA_DIR"] =
          base::PathService::CheckedGet(chrome::DIR_USER_DATA).value();
      if (!base::LaunchProcess(command, options).IsValid()) {
        state_ = 7;
        return Error("Could not launch Update Core");
      }
    } else if (operation == "download" || operation == "install") {
      const bool installing = operation == "install";
      if (installing ? (state_ != 5 && state_ != 9 && state_ != 10) : state_ != 3) {
        return Error("The requested update action is unavailable");
      }
      const auto name = base::UTF8ToWide(
          "Local\\SanderStripa.UpdateAction.Aruni." +
          base::NumberToString(base::GetCurrentProcId()));
      HANDLE event = ::OpenEventW(EVENT_MODIFY_STATE, FALSE, name.c_str());
      if (!event) return Error("Could not open update event");
      const bool signaled = ::SetEvent(event);
      ::CloseHandle(event);
      if (!signaled) return Error("Could not confirm update action");
      install_requested_ = installing;
      state_ = installing ? 6 : 4;
      if (!installing) value_ = 0;
    }
    base::DictValue response;
    response.Set("coreState", state_);
    if (state_ == 4) {
      response.Set("percent", static_cast<int>(value_));
    } else if (state_ == 3 || state_ == 5 || state_ == 10) {
      response.Set("version", base::StrCat({
          base::NumberToString((value_ >> 32) & 0xffff), ".",
          base::NumberToString((value_ >> 16) & 0xffff), ".",
          base::NumberToString(value_ & 0xffff)}));
    }
    return response;
  }

 private:
  static base::FilePath UpdatePath() {
    return base::PathService::CheckedGet(base::DIR_EXE)
        .AppendASCII("UpdateCore.exe");
  }

  static base::DictValue Error(std::string_view message) {
    base::DictValue response;
    response.Set("error", message);
    return response;
  }

  bool OnMessage(UINT message, WPARAM state, LPARAM value, LRESULT* result) {
    if (message == WM_APP + 0x5d) {
      if (state >= 1 && state <= 10) {
        state_ = static_cast<int>(state);
        value_ = static_cast<uint64_t>(value);
        if (state_ == 4) value_ = std::min(value_, uint64_t{100});
      }
      *result = 0;
      return true;
    }
    if (message == WM_APP + 0x5c) {
      *result = install_requested_ ? 1 : 0;
      if (install_requested_) {
        install_requested_ = false;
        base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
            FROM_HERE, base::BindOnce([] { chrome::AttemptExit(); }));
      }
      return true;
    }
    return false;
  }

  base::win::MessageWindow window_;
  int state_ = 0;
  uint64_t value_ = 0;
  bool install_requested_ = false;
};
#endif


#if BUILDFLAG(IS_WIN)
constexpr char kAruniVideoPref[] = "aruni.video.settings";
constexpr char kVideoOAuthClient[] = "1666fbe22f3749c581002a4f97b2592d";
constexpr char kVideoOAuthRedirect[] = "https%3A%2F%2Foauth.yandex.ru%2Fverification_code";

bool IsVideoAuthPage(const GURL& url) {
  return url.SchemeIs("https") && !url.has_port() && !url.has_username() &&
         !url.has_password() && url.host() == "oauth.yandex.ru" &&
         url.path() == "/verification_code";
}

std::optional<base::DictValue> ParseVideoAuthResponse(const base::DictValue& response) {
  const auto* body = response.FindString("body");
  if (!response.FindBool("ok").value_or(false) || response.FindInt("status") != 200 ||
      !body || body->size() > 1024 * 1024) return std::nullopt;
  std::string json;
  if (!base::Base64Decode(*body, &json)) return std::nullopt;
  return base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
}

bool IsVideoPage(const GURL& url) {
  if (!url.SchemeIs("https") || url.has_port() || url.has_username() ||
      url.has_password()) return false;
  constexpr std::string_view hosts[] = {"youtube.com", "www.youtube.com", "m.youtube.com",
                                          "music.youtube.com", "www.youtube-nocookie.com"};
  return std::ranges::find(hosts, url.host()) != std::ranges::end(hosts);
}

std::optional<base::DictValue> BundledVideoResponse(const base::DictValue& request) {
  const auto* address = request.FindString("url");
  const auto* method = request.FindString("method");
  const GURL url(address ? *address : "");
  if (!method || *method != "GET" || !url.SchemeIs("https") ||
      url.host() != "raw.githubusercontent.com" || url.has_port() ||
      url.has_username() || url.has_password()) return std::nullopt;
  constexpr std::string_view kRepository = "/ilyhalight/voice-over-translation/";
  auto path = std::string_view(url.path());
  if (!path.starts_with(kRepository)) return std::nullopt;
  path.remove_prefix(kRepository.size());
  const auto separator = path.find('/');
  if (separator == std::string_view::npos) return std::nullopt;
  const auto revision = path.substr(0, separator);
  if (revision != "master" && revision != "1.12.11" &&
      revision != "0e708e8b4e6777041f97542516d23a35c5d291fe") return std::nullopt;
  path.remove_prefix(separator);
  int resource = 0;
  if (path == "/src/localization/hashes.json") resource = IDR_WEBUI_BROWSER_ARUNI_THIRD_PARTY_VOT_HASHES_JSON;
  if (path == "/src/localization/locales/en.json") resource = IDR_WEBUI_BROWSER_ARUNI_THIRD_PARTY_VOT_LOCALES_EN_JSON;
  if (path == "/src/localization/locales/ru.json") resource = IDR_WEBUI_BROWSER_ARUNI_THIRD_PARTY_VOT_LOCALES_RU_JSON;
  if (!resource) return std::nullopt;
  const auto data = ui::ResourceBundle::GetSharedInstance().LoadDataResourceString(resource);
  if (data.empty()) return std::nullopt;
  base::DictValue result;
  result.Set("ok", true);
  result.Set("status", 200);
  result.Set("statusText", "OK");
  result.Set("url", url.spec());
  result.Set("body", base::Base64Encode(data));
  result.Set("contentType", "application/json");
  result.Set("headers", "Content-Type: application/json; charset=utf-8\r\n");
  return result;
}
#endif
constexpr char kSettingsPref[] = "aruni.settings";
#if BUILDFLAG(IS_WIN)
std::optional<std::set<GURL>> URLsToClean(
    history::URLDatabase* db, const std::set<std::string>& keep,
    base::Time begin) {
  history::URLDatabase::URLEnumerator rows;
  if (!db || !db->InitURLEnumeratorForEverything(&rows)) return std::nullopt;
  std::set<GURL> result;
  history::URLRow row;
  while (rows.GetNextURL(&row)) {
    if ((!begin.is_null() && row.last_visit() < begin) ||
        std::ranges::any_of(keep, [&](const auto& domain) {
          return row.url().DomainIs(domain);
        })) {
      continue;
    }
    result.insert(row.url());
  }
  return result;
}

class AruniHistoryCleanup final : public base::SupportsUserData::Data,
                                  public content::BrowsingDataRemover::Observer {
 public:
  static AruniHistoryCleanup& For(Profile* profile) {
    static const char key = 0;
    auto* existing = static_cast<AruniHistoryCleanup*>(profile->GetUserData(&key));
    if (existing) return *existing;
    auto instance = std::make_unique<AruniHistoryCleanup>(profile);
    auto& service = *instance;
    profile->SetUserData(&key, std::move(instance));
    return service;
  }

  explicit AruniHistoryCleanup(Profile* profile) : profile_(profile) {}
  ~AruniHistoryCleanup() override = default;

  base::DictValue Read() const {
    const auto* stored = profile_->GetPrefs()->GetDict(kSettingsPref)
                             .FindDict("historyCleanup");
    if (stored) return stored->Clone();
    base::DictValue result;
    result.Set("scheduled", false);
    result.Set("onExit", false);
    result.Set("interval", 24);
    result.Set("unit", "hours");
    result.Set("range", "day");
    result.Set("history", true);
    for (const auto* key : {"downloads", "cache", "cookies", "storage"}) {
      result.Set(key, false);
    }
    result.Set("exceptions", "");
    return result;
  }

  bool Save(const base::DictValue& input) {
    auto options = Read();
    for (const auto* key : {"scheduled", "onExit", "history", "downloads", "cache",
                            "cookies", "storage"}) {
      const auto value = input.FindBool(key);
      if (!value) return false;
      options.Set(key, *value);
    }
    const auto interval = input.FindInt("interval");
    const auto* unit = input.FindString("unit");
    const auto* range = input.FindString("range");
    const auto* exceptions = input.FindString("exceptions");
    if (!interval || *interval < 1 || *interval > 365 ||
        !unit || (*unit != "minutes" && *unit != "hours" && *unit != "days") ||
        !range || (*range != "hour" && *range != "day" && *range != "week" &&
                   *range != "month" && *range != "all") ||
        !exceptions || exceptions->size() > 8192 || !Domains(*exceptions)) {
      return false;
    }
    options.Set("interval", *interval);
    options.Set("unit", *unit);
    options.Set("range", *range);
    options.Set("exceptions", *exceptions);
    {
      ScopedDictPrefUpdate update(profile_->GetPrefs(), kSettingsPref);
      update->Set("historyCleanup", std::move(options));
    }
    Configure();
    return true;
  }

  void Configure() {
    const auto options = Read();
    base::TimeDelta interval;
    if (options.FindBool("scheduled").value_or(false)) {
      const int count = options.FindInt("interval").value_or(24);
      const auto* unit = options.FindString("unit");
      interval = unit && *unit == "minutes" ? base::Minutes(count)
                 : unit && *unit == "days" ? base::Days(count)
                 : base::Hours(count);
    }
    if (schedule_initialized_ && interval == interval_) return;
    const bool restoring_schedule = !schedule_initialized_;
    schedule_initialized_ = true;
    interval_ = interval;
    timer_.Stop();
    if (!interval_.is_positive()) return;

    const auto now = base::Time::Now();
    base::Time due = now + interval_;
    if (restoring_schedule) {
      const auto* stored_due = options.FindString("nextRun");
      int64_t micros = 0;
      if (stored_due && base::StringToInt64(*stored_due, &micros) && micros > 0) {
        due = std::min(due, base::Time::FromDeltaSinceWindowsEpoch(
                                base::Microseconds(micros)));
      }
    }
    Schedule(due);
  }

  bool DeferClose(base::WeakPtr<views::Widget> widget, base::OnceClosure resume) {
    if (!Read().FindBool("onExit").value_or(false)) return false;
    if (exit_widget_.get() == widget.get()) return exit_pending_;
    exit_widget_ = std::move(widget);
    exit_pending_ = true;
    auto complete = base::BindOnce(
        [](base::WeakPtr<AruniHistoryCleanup> self, base::OnceClosure resume, bool) {
          if (!self) return;
          self->exit_pending_ = false;
          base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
              FROM_HERE, std::move(resume));
        }, weak_.GetWeakPtr(), std::move(resume));
    if (done_) {
      exit_done_ = std::move(complete);
    } else {
      Run(std::move(complete));
    }
    return true;
  }

  void Run(base::OnceCallback<void(bool)> done) {
    if (done_) {
      std::move(done).Run(false);
      return;
    }
    const auto options = Read();
    const auto* exceptions = options.FindString("exceptions");
    auto domains = Domains(exceptions ? *exceptions : "");
    const bool clear_history = options.FindBool("history").value_or(false);
    const bool clear_downloads = options.FindBool("downloads").value_or(false);
    if (!domains || ((clear_history || clear_downloads) &&
        !profile_->GetPrefs()->GetBoolean(prefs::kAllowDeletingBrowserHistory))) {
      std::move(done).Run(false);
      return;
    }
    domains_ = std::move(*domains);
    end_ = base::Time::Now();
    const auto* range = options.FindString("range");
    const auto value = range ? std::string_view(*range) : "day";
    begin_ = value == "hour" ? end_ - base::Hours(1)
             : value == "day" ? end_ - base::Days(1)
             : value == "week" ? end_ - base::Days(7)
             : value == "month" ? end_ - base::Days(28)
             : base::Time();
    using Remover = content::BrowsingDataRemover;
    mask_ = 0;
    if (clear_downloads) mask_ |= Remover::DATA_TYPE_DOWNLOADS;
    if (options.FindBool("cache").value_or(false)) mask_ |= Remover::DATA_TYPE_CACHE;
    if (options.FindBool("cookies").value_or(false)) mask_ |= Remover::DATA_TYPE_COOKIES;
    if (options.FindBool("storage").value_or(false)) mask_ |= Remover::DATA_TYPE_DOM_STORAGE;
    done_ = std::move(done);
    if (!clear_history) {
      RemoveOtherData();
      return;
    }
    auto* service = HistoryServiceFactory::GetForProfile(
        profile_, ServiceAccessType::EXPLICIT_ACCESS);
    if (!service) {
      Finish(false);
    } else if (domains_.empty()) {
      ExpireVisits(*service, {});
    } else {
      service->ScheduleDBTaskForUI(base::BindOnce(
          [](std::set<std::string> keep, base::Time begin,
             base::OnceCallback<void(std::optional<std::set<GURL>>)> reply,
             history::HistoryBackend*, history::URLDatabase* db) {
            std::move(reply).Run(URLsToClean(db, keep, begin));
          }, domains_, begin_,
          base::BindPostTaskToCurrentDefault(base::BindOnce(
              &AruniHistoryCleanup::OnVisits, weak_.GetWeakPtr()))));
    }
  }

 private:
  static std::optional<std::set<std::string>> Domains(std::string_view text) {
    std::set<std::string> result;
    for (auto line : base::SplitStringPiece(text, "\n", base::TRIM_WHITESPACE,
                                            base::SPLIT_WANT_NONEMPTY)) {
      GURL url(base::StrCat({"https://", line}));
      if (!url.is_valid() || !url.has_host() || url.has_username() ||
          url.has_password() || url.has_port() || url.path() != "/" ||
          url.has_query() || url.has_ref()) return std::nullopt;
      auto site = net::registry_controlled_domains::GetDomainAndRegistry(
          url, net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
      result.emplace(site.empty() ? url.host() : std::string_view(site));
    }
    return result;
  }

  void Schedule(base::Time due) {
    {
      ScopedDictPrefUpdate update(profile_->GetPrefs(), kSettingsPref);
      update->EnsureDict("historyCleanup")->Set("nextRun", base::NumberToString(
          due.ToDeltaSinceWindowsEpoch().InMicroseconds()));
    }
    timer_.Start(FROM_HERE, std::max(base::TimeDelta(), due - base::Time::Now()),
                 this, &AruniHistoryCleanup::RunScheduled);
  }

  void RunScheduled() {
    Schedule(base::Time::Now() + interval_);
    Run(base::BindOnce([](bool) {}));
  }

  void OnVisits(std::optional<std::set<GURL>> urls) {
    auto* service = HistoryServiceFactory::GetForProfile(
        profile_, ServiceAccessType::EXPLICIT_ACCESS);
    if (!service || !urls) {
      Finish(false);
    } else if (urls->empty()) {
      RemoveOtherData();
    } else {
      ExpireVisits(*service, *urls);
    }
  }

  void ExpireVisits(history::HistoryService& service, const std::set<GURL>& urls) {
    service.ExpireHistoryBetween(
        urls, std::nullopt, begin_, end_, /*user_initiated=*/true,
        base::BindOnce(&AruniHistoryCleanup::RemoveOtherData, weak_.GetWeakPtr()),
        &tracker_);
  }

  void RemoveOtherData() {
    if (!mask_) {
      Finish(true);
      return;
    }
    using Filter = content::BrowsingDataFilterBuilder;
    using Remover = content::BrowsingDataRemover;
    auto filter = Filter::Create(Filter::Mode::kPreserve,
                                 Filter::OriginMatchingMode::kOriginInAllContexts);
    for (const auto& domain : domains_) filter->AddRegisterableDomain(domain);
    auto* remover = profile_->GetBrowsingDataRemover();
    removal_.Observe(remover);
    // Chromium timestamps uncommitted local storage when it enumerates usage.
    remover->RemoveWithFilterAndReply(begin_, base::Time::Max(), mask_,
        Remover::ORIGIN_TYPE_UNPROTECTED_WEB, std::move(filter), this);
  }

  void OnBrowsingDataRemoverDone(uint64_t failed_data_types) override {
    removal_.Reset();
    Finish(failed_data_types == 0);
  }

  void Finish(bool ok) {
    auto done = std::move(done_);
    auto exit = std::move(exit_done_);
    auto self = weak_.GetWeakPtr();
    std::move(done).Run(ok);
    if (self && exit) self->Run(std::move(exit));
  }

  const raw_ptr<Profile> profile_;
  base::TimeDelta interval_;
  bool schedule_initialized_ = false;
  base::OneShotTimer timer_;
  base::CancelableTaskTracker tracker_;
  base::ScopedObservation<content::BrowsingDataRemover,
                          content::BrowsingDataRemover::Observer> removal_{this};
  base::OnceCallback<void(bool)> done_;
  base::OnceCallback<void(bool)> exit_done_;
  base::WeakPtr<views::Widget> exit_widget_;
  bool exit_pending_ = false;
  std::set<std::string> domains_;
  base::Time begin_;
  base::Time end_;
  uint64_t mask_ = 0;
  base::WeakPtrFactory<AruniHistoryCleanup> weak_{this};
};
#endif

GURL TranslationModelUrl(std::string_view sha256) {
  if (sha256.size() != 64) return {};
  const auto json = base::JSONReader::ReadDict(
      ui::ResourceBundle::GetSharedInstance().LoadDataResourceString(
          IDR_WEBUI_BROWSER_ARUNI_TRANSLATION_MODELS_JSON), base::JSON_PARSE_RFC);
  const auto* pairs = json ? json->FindList("pairs") : nullptr;
  if (!pairs) return {};
  for (const auto& pair : *pairs) {
    const auto* files = pair.is_dict() ? pair.GetDict().FindDict("files") : nullptr;
    if (!files) continue;
    for (const auto item : *files) {
      const auto* file = item.second.GetIfDict();
      const auto* hash = file ? file->FindString("sha256") : nullptr;
      const auto* address = file ? file->FindString("url") : nullptr;
      if (!hash || *hash != sha256 || !address) continue;
      const GURL url(*address);
      if (url.SchemeIs("https") && url.host() == "storage.googleapis.com" &&
          url.path().starts_with("/moz-fx-translations-data--303e-prod-translations-data/models/") &&
          !url.has_username() && !url.has_password() && !url.has_query() && !url.has_ref()) {
        return url;
      }
    }
  }
  return {};
}

constexpr auto kAruniWeatherCitiesTraffic = net::DefineNetworkTrafficAnnotation(
    "aruni_weather_cities", R"(
      semantics {
        sender: "Aruni weather settings"
        description: "Suggests city names while the user types a city for the weather widget."
        trigger: "The user types in the weather city setting."
        data: "The typed city name and interface language."
        destination: WEBSITE
      }
      policy {
        cookies_allowed: NO
        setting: "Used only while editing the weather city in settings."
        policy_exception_justification: "Same public geocoding service as the weather widget."
      })");

constexpr auto kAruniTranslationModelTraffic = net::DefineNetworkTrafficAnnotation(
    "aruni_translation_model", R"(
      semantics {
        sender: "Aruni on-device translation"
        description: "Downloads a language model for local page translation."
        trigger: "A translation using a model absent from the local cache is requested."
        data: "The address of a published language model. No page content is sent."
        destination: WEBSITE
      }
      policy {
        cookies_allowed: NO
        setting: "Avoided by leaving local translation unused."
        policy_exception_justification: "Downloads exclusively public model files."
      })");

bool IsAruniHome(const GURL& url) {
  return url.SchemeIs("chrome") &&
         (url.host() == "newtab" || url.host() == "new-tab-page");
}

bool IsCustomPageAddress(const GURL& url) {
  return url.is_valid() && url.SchemeIsHTTPOrHTTPS() && !url.has_username() &&
         !url.has_password();
}

int NavigationGeneration(content::WebContents* contents) {
  const auto* entry = contents->GetController().GetLastCommittedEntry();
  return entry ? entry->GetUniqueID() : 0;
}

base::DictValue ReaderSettings(PrefService* prefs) {
  base::DictValue settings;
  settings.Set("theme", "light");
  settings.Set("font", "serif");
  settings.Set("size", 20);
  settings.Set("width", 1);
  settings.Set("spacing", 1);
  settings.Set("images", true);
  const auto& stored_settings = prefs->GetDict(kSettingsPref).empty()
      ? prefs->GetDict("soulu.settings") : prefs->GetDict(kSettingsPref);
  if (const auto* saved = stored_settings.FindDict("reader")) {
    settings.Merge(saved->Clone());
  }
  return settings;
}

constexpr std::pair<std::string_view, std::string_view> kReaderFonts[] = {
    {"serif", "Georgia"}, {"sans", "Arial"}, {"system", "Segoe UI"},
    {"cambria", "Cambria"}, {"calibri", "Calibri"}, {"times", "Times New Roman"},
    {"palatino", "Palatino Linotype"}, {"verdana", "Verdana"},
    {"trebuchet", "Trebuchet MS"}};

base::ListValue ReaderFonts() {
  base::ListValue result;
  for (const auto& [id, label] : kReaderFonts) {
    base::DictValue font;
    font.Set("id", id);
    font.Set("label", label);
    result.Append(std::move(font));
  }
  return result;
}

bool SaveReaderSettings(PrefService* prefs, const base::DictValue* changes) {
  if (!changes) return false;
  constexpr std::string_view kThemes[] = {"light", "sepia", "gray", "dark"};
  for (const auto [key, value] : *changes) {
    if (key == "theme" && value.is_string() &&
        std::ranges::find(kThemes, value.GetString()) != std::ranges::end(kThemes)) continue;
    if (key == "font" && value.is_string() &&
        std::ranges::any_of(kReaderFonts, [&](const auto& font) { return font.first == value.GetString(); })) continue;
    if (key == "images" && value.is_bool()) continue;
    if (key == "size" && value.is_int() && value.GetInt() >= 14 && value.GetInt() <= 32) continue;
    if ((key == "width" || key == "spacing") && value.is_int() &&
        value.GetInt() >= 0 && value.GetInt() <= 2) continue;
    return false;
  }
  ScopedDictPrefUpdate settings(prefs, kSettingsPref);
  settings->EnsureDict("reader")->Merge(changes->Clone());
  return true;
}

GURL PreferredPage(const base::DictValue& settings, std::string_view mode_key,
                   std::string_view url_key, bool incognito) {
  if (!incognito) {
    const auto* mode = settings.FindString(mode_key);
    if (mode && *mode == "blank") return GURL("about:blank");
    const auto* address = settings.FindString(url_key);
    if (mode && *mode == "custom" && address) {
      const GURL url(*address);
      if (IsCustomPageAddress(url)) return url;
    }
  }
  return GURL("chrome://newtab/");
}

struct SitePermission {
  std::string_view key;
  ContentSettingsType type;
};

constexpr uint16_t kImportOpenTabs = 1 << 8;
constexpr std::pair<std::string_view, uint16_t> kImportCategories[] = {
    {"bookmarks", user_data_importer::FAVORITES},
    {"history", user_data_importer::HISTORY},
    {"passwords", user_data_importer::PASSWORDS},
    {"autofill", user_data_importer::AUTOFILL_FORM_DATA},
    {"preferences", user_data_importer::SEARCH_ENGINES},
    {"tabs", kImportOpenTabs},
};

// Integration tests point discovery and file selection at synthetic data with
// ARUNI_IMPORT_TEST_ROOT; real browsers are then neither listed nor read.
std::optional<base::FilePath> ImportTestRoot() {
  const auto value = base::Environment::Create()->GetVar("ARUNI_IMPORT_TEST_ROOT");
  if (!value || value->empty()) return std::nullopt;
  return base::FilePath::FromUTF8Unsafe(*value);
}

base::FilePath LatestChromiumSession(const base::FilePath& profile) {
  base::FilePath latest;
  base::FileEnumerator files(profile.AppendASCII("Sessions"), false, base::FileEnumerator::FILES,
                             FILE_PATH_LITERAL("Session_*"));
  int scanned = 0;
  for (auto path = files.Next(); !path.empty() && scanned++ < 512; path = files.Next()) {
    if (path.BaseName() > latest.BaseName()) latest = std::move(path);
  }
  if (!latest.empty()) return latest;
  for (const auto* name : {"Current Session", "Last Session"}) {
    auto path = profile.AppendASCII(name);
    if (base::PathExists(path)) return path;
  }
  return {};
}

bool IsSupportedChromiumSessionHeader(base::span<const uint8_t> header) {
  if (header.size() < 8 || base::as_string_view(header.first(4u)) != "SNSS") return false;
  const auto version = base::U32FromLittleEndian(header.subspan<4, 4>());
  return version == 1 || version == 3;
}

using ChromiumSessionCommands = std::vector<std::unique_ptr<sessions::SessionCommand>>;

// Aruni: file reading and command parsing may run on a worker; the session replay below
// allocates SessionIDs, which must happen on the UI sequence (DCHECK crash on import).
std::optional<ChromiumSessionCommands> ReadChromiumSessionCommands(const base::FilePath& path) {
  const auto session = LatestChromiumSession(path);
  std::string bytes;
  if (session.empty() || !base::ReadFileToStringWithMaxSize(session, &bytes, 32 * 1024 * 1024))
    return std::nullopt;
  auto data = base::as_byte_span(bytes);
  if (!IsSupportedChromiumSessionHeader(data)) return std::nullopt;
  const auto version = base::U32FromLittleEndian(data.subspan<4, 4>());
  data = data.subspan(8u);
  bool marker = version == 1;
  std::vector<std::unique_ptr<sessions::SessionCommand>> commands;
  while (!data.empty()) {
    const auto size = sessions::SessionCommand::GetSerializedSize(data, /*encrypted=*/false);
    if (!size || !*size || *size > data.size() || commands.size() >= 100000) return std::nullopt;
    auto command = sessions::SessionCommand::Deserialize(data.first(*size), nullptr);
    if (!command) return std::nullopt;
    if (command->id() == 255) marker = true;
    else commands.push_back(std::move(command));
    data = data.subspan(*size);
  }
  if (!marker) return std::nullopt;
  return commands;
}

std::optional<std::vector<GURL>> ChromiumSessionTabsFromCommands(
    const ChromiumSessionCommands& commands) {
  std::vector<std::unique_ptr<sessions::SessionWindow>> windows;
  auto active = SessionID::InvalidValue();
  std::string platform_session_id;
  std::set<SessionID> discarded_windows;
  const auto replay = sessions::RestoreSessionFromCommands(
      commands, &windows, &active, &platform_session_id, &discarded_windows);
  if (replay == sessions::SessionReplayResult::kCorruptedCommand) return std::nullopt;
  std::vector<GURL> urls;
  std::set<GURL> seen;
  for (const auto& window : windows) {
    if (window->type == sessions::SessionWindow::TYPE_DEVTOOLS) continue;
    for (const auto& tab : window->tabs) {
      if (tab->navigations.empty()) continue;
      const auto& url = tab->navigations[tab->normalized_navigation_index()].virtual_url();
      if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS() || url.has_username() ||
          url.has_password() || url.spec().size() > 65536 || !seen.insert(url).second) continue;
      if (urls.size() >= 500) return std::nullopt;
      urls.push_back(url);
    }
  }
  return urls;
}

base::FilePath LatestFirefoxSession(const base::FilePath& profile) {
  for (const auto* name : {"sessionstore.jsonlz4", "sessionstore-backups/recovery.jsonlz4",
                           "sessionstore-backups/recovery.baklz4",
                           "sessionstore-backups/previous.jsonlz4"}) {
    auto file = profile.AppendASCII(name);
    if (base::GetFileSize(file).value_or(0) > 12) return file;
  }
  return {};
}

std::optional<std::string> DecodeFirefoxSession(std::string_view compressed) {
  base::SpanReader reader(base::as_byte_span(compressed));
  const auto magic = reader.Read<8>();
  const auto expected = reader.ReadU32LittleEndian();
  constexpr size_t kSessionSizeLimit = 32 * 1024 * 1024;
  if (!magic || base::as_string_view(*magic) != std::string_view("mozLz40\0", 8) ||
      !expected || *expected > kSessionSizeLimit) return std::nullopt;
  auto read_length = [&](size_t initial) -> std::optional<size_t> {
    if (initial < 15) return initial;
    for (size_t length = initial; length <= kSessionSizeLimit;) {
      const auto next = reader.ReadU8LittleEndian();
      if (!next) return std::nullopt;
      length += *next;
      if (*next != 255) return length;
    }
    return std::nullopt;
  };
  std::string output;
  output.reserve(*expected);
  while (reader.remaining()) {
    const auto token = reader.ReadU8LittleEndian();
    const auto literals = read_length(*token >> 4);
    if (!literals || *literals > *expected - output.size()) return std::nullopt;
    const auto data = reader.Read(*literals);
    if (!data) return std::nullopt;
    output.append(base::as_string_view(*data));
    if (!reader.remaining()) break;
    const auto offset = reader.ReadU16LittleEndian();
    const auto match = read_length(*token & 15);
    if (!offset || !*offset || *offset > output.size() || !match ||
        *match + 4 > *expected - output.size()) return std::nullopt;
    for (size_t i = 0; i < *match + 4; ++i) output.push_back(output[output.size() - *offset]);
  }
  if (output.size() != *expected) return std::nullopt;
  return output;
}

std::optional<std::vector<GURL>> ReadFirefoxSessionTabs(const base::FilePath& path) {
  const auto session = LatestFirefoxSession(path);
  std::string bytes;
  if (session.empty() || !base::ReadFileToStringWithMaxSize(session, &bytes, 32 * 1024 * 1024))
    return std::nullopt;
  const auto decoded = DecodeFirefoxSession(bytes);
  const auto session_data = decoded ? base::JSONReader::Read(*decoded, base::JSON_PARSE_RFC)
                                    : std::nullopt;
  const auto* windows = session_data && session_data->is_dict()
      ? session_data->GetDict().FindList("windows") : nullptr;
  if (!windows || windows->size() > 100) return std::nullopt;
  std::vector<GURL> urls;
  std::set<GURL> seen;
  for (const auto& item : *windows) {
    const auto* window = item.GetIfDict();
    if (!window || window->FindBool("isPrivate").value_or(false)) continue;
    const auto* tabs = window->FindList("tabs");
    if (!tabs) continue;
    for (const auto& entry : *tabs) {
      const auto* tab = entry.GetIfDict();
      if (!tab || tab->FindBool("isPrivate").value_or(false)) continue;
      const auto* navigations = tab->FindList("entries");
      const auto index = tab->FindInt("index");
      if (!index || *index <= 0 || !navigations ||
          static_cast<size_t>(*index) > navigations->size()) continue;
      const auto* navigation = (*navigations)[*index - 1].GetIfDict();
      const auto* address = navigation ? navigation->FindString("url") : nullptr;
      const GURL url(address ? *address : "");
      if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS() || url.has_username() ||
          url.has_password() || url.spec().size() > 65536 || !seen.insert(url).second) continue;
      if (urls.size() >= 500) return std::nullopt;
      urls.push_back(url);
    }
  }
  return urls;
}

uint16_t ChromiumImportFlags(const base::FilePath& path) {
  uint16_t flags = 0;
  if (base::GetFileSize(path.AppendASCII("Bookmarks")).value_or(0) > 0 ||
      base::GetFileSize(path.AppendASCII("AccountBookmarks")).value_or(0) > 0)
    flags |= user_data_importer::FAVORITES;
  if (base::GetFileSize(path.AppendASCII("History")).value_or(0) > 0)
    flags |= user_data_importer::HISTORY;
  if (base::GetFileSize(path.AppendASCII("Web Data")).value_or(0) > 0)
    flags |= user_data_importer::AUTOFILL_FORM_DATA;
  if (const auto session = LatestChromiumSession(path); !session.empty()) {
    base::File file(session, base::File::FLAG_OPEN | base::File::FLAG_READ);
    std::array<uint8_t, 8> header;
    if (file.IsValid() && file.ReadAtCurrentPos(header).value_or(0) == header.size() &&
        IsSupportedChromiumSessionHeader(header)) flags |= kImportOpenTabs;
  }
  return flags;
}

std::vector<user_data_importer::SourceProfile> DiscoverPortableProfiles(
    const base::FilePath& root,
    const base::FilePath& firefox_application) {
  std::set<base::FilePath> candidates{root};
  for (const auto& parent : {root, root.AppendASCII("Profiles"), root.AppendASCII("User Data")}) {
    base::FileEnumerator directories(parent, false, base::FileEnumerator::DIRECTORIES);
    for (auto path = directories.Next(); !path.empty() && candidates.size() < 128;
         path = directories.Next()) candidates.insert(std::move(path));
  }
  std::vector<user_data_importer::SourceProfile> profiles;
  for (const auto& path : candidates) {
    const auto name = path.BaseName().AsUTF8Unsafe();
    if (name == "Guest Profile" || name == "System Profile") continue;
    user_data_importer::SourceProfile source;
    source.source_path = path;
    source.profile = base::UTF8ToUTF16(name);
    if (const auto flags = ChromiumImportFlags(path)) {
      source.importer_type = user_data_importer::TYPE_UNKNOWN;
      source.importer_name = u"Chromium";
      source.services_supported = flags;
    } else {
      source.importer_type = user_data_importer::TYPE_FIREFOX;
      source.app_path = firefox_application;
      source.importer_name = u"Firefox";
      if (base::GetFileSize(path.AppendASCII("places.sqlite")).value_or(0) > 0)
        source.services_supported |= user_data_importer::HISTORY | user_data_importer::FAVORITES;
      if (base::GetFileSize(path.AppendASCII("formhistory.sqlite")).value_or(0) > 0)
        source.services_supported |= user_data_importer::AUTOFILL_FORM_DATA;
      if (!LatestFirefoxSession(path).empty()) source.services_supported |= kImportOpenTabs;
      if (!source.app_path.empty() &&
          base::GetFileSize(path.AppendASCII("logins.json")).value_or(0) > 0 &&
          base::GetFileSize(path.AppendASCII("key4.db")).value_or(0) > 0)
        source.services_supported |= user_data_importer::PASSWORDS;
    }
    if (source.services_supported) profiles.push_back(std::move(source));
  }
  return profiles;
}

std::vector<user_data_importer::SourceProfile> DiscoverChromiumProfiles() {
  std::vector<user_data_importer::SourceProfile> profiles;
#if BUILDFLAG(IS_WIN)
  static constexpr struct {
    std::u16string_view name;
    const wchar_t* relative;
    bool roaming;
  } browsers[] = {
      {u"Chrome", L"Google/Chrome/User Data", false},
      {u"Edge", L"Microsoft/Edge/User Data", false},
      {u"Brave", L"BraveSoftware/Brave-Browser/User Data", false},
      {u"Opera", L"Opera Software/Opera Stable", true},
      {u"Opera Air", L"Opera Software/Opera Air Stable", true},
      {u"Opera GX", L"Opera Software/Opera GX Stable", true},
      {u"Vivaldi", L"Vivaldi/User Data", false},
      {u"Yandex", L"Yandex/YandexBrowser/User Data", false},
      {u"Chromium", L"Chromium/User Data", false},
      {u"Chrome Beta", L"Google/Chrome Beta/User Data", false},
      {u"Chrome Dev", L"Google/Chrome Dev/User Data", false},
      {u"Chrome Canary", L"Google/Chrome SxS/User Data", false},
      {u"Edge Beta", L"Microsoft/Edge Beta/User Data", false},
      {u"Edge Dev", L"Microsoft/Edge Dev/User Data", false},
      {u"Edge Canary", L"Microsoft/Edge SxS/User Data", false},
      {u"Brave Beta", L"BraveSoftware/Brave-Browser-Beta/User Data", false},
      {u"Brave Nightly", L"BraveSoftware/Brave-Browser-Nightly/User Data", false},
      {u"Opera Beta", L"Opera Software/Opera Next", true},
      {u"Opera Developer", L"Opera Software/Opera Developer", true},
      {u"Vivaldi Snapshot", L"Vivaldi Snapshot/User Data", false},
      {u"Yandex Beta", L"Yandex/YandexBrowser Beta/User Data", false},
  };
  for (const auto& browser : browsers) {
    base::FilePath user_data;
    if (const auto test_root = ImportTestRoot()) {
      user_data = *test_root;
    } else if (!base::PathService::Get(browser.roaming ? base::DIR_ROAMING_APP_DATA
                                                      : base::DIR_LOCAL_APP_DATA, &user_data)) {
      continue;
    }
    const auto root = user_data.Append(browser.relative);
    std::set<base::FilePath> candidates{root};
    base::FileEnumerator directories(root, false, base::FileEnumerator::DIRECTORIES);
    for (auto path = directories.Next(); !path.empty() && candidates.size() < 128;
         path = directories.Next()) candidates.insert(std::move(path));
    std::string state_bytes;
    const auto state = base::ReadFileToStringWithMaxSize(root.AppendASCII("Local State"), &state_bytes,
                                                        4 * 1024 * 1024)
        ? base::JSONReader::Read(state_bytes, base::JSON_PARSE_RFC) : std::nullopt;
    const auto* info = state && state->is_dict()
        ? state->GetDict().FindDictByDottedPath("profile.info_cache") : nullptr;
    for (const auto& path : candidates) {
      const auto directory = path.BaseName().AsUTF8Unsafe();
      if (directory == "Guest Profile" || directory == "System Profile") continue;
      const auto flags = ChromiumImportFlags(path);
      if (!flags) continue;
      const auto* metadata = info ? info->FindDict(directory) : nullptr;
      const auto* name = metadata ? metadata->FindString("name") : nullptr;
      user_data_importer::SourceProfile profile;
      profile.importer_name = browser.name;
      profile.importer_type = user_data_importer::TYPE_UNKNOWN;
      profile.profile = base::UTF8ToUTF16(name && !name->empty() ? *name : directory);
      profile.source_path = path;
      profile.services_supported = flags;
      profiles.push_back(std::move(profile));
      if (profiles.size() == 256) return profiles;
    }
  }
#endif
  return profiles;
}

constexpr SitePermission kSitePermissions[] = {
    {"geolocation", ContentSettingsType::GEOLOCATION},
    {"camera", ContentSettingsType::MEDIASTREAM_CAMERA},
    {"microphone", ContentSettingsType::MEDIASTREAM_MIC},
    {"notifications", ContentSettingsType::NOTIFICATIONS},
    {"sound", ContentSettingsType::SOUND},
    {"popups", ContentSettingsType::POPUPS},
    {"downloads", ContentSettingsType::AUTOMATIC_DOWNLOADS},
};

bool IsSitePermissionValid(ContentSettingsType type, const GURL& origin,
                           ContentSetting setting) {
  const auto* info = content_settings::ContentSettingsRegistry::GetInstance()->Get(type);
  if (!info) return false;
  if (setting == CONTENT_SETTING_DEFAULT) return true;
  return info->IsSettingValid(setting) &&
      (info->permission_settings_info()->origin_restriction() !=
           content_settings::PermissionSettingsInfo::EXCEPTIONS_ON_SECURE_ORIGINS_ONLY ||
       net::IsUrlPotentiallyTrustworthy(origin));
}

base::DictValue ReadPermissionDefaults(const HostContentSettingsMap& map) {
  base::DictValue defaults;
  for (const auto& permission : kSitePermissions) {
    switch (map.GetDefaultContentSetting(permission.type)) {
      case CONTENT_SETTING_ALLOW:
        defaults.Set(permission.key, 0);
        break;
      case CONTENT_SETTING_ASK:
        defaults.Set(permission.key, 1);
        break;
      case CONTENT_SETTING_BLOCK:
        defaults.Set(permission.key, 2);
        break;
      default:
        break;
    }
  }
  return defaults;
}

base::DictValue ReadAdblockSettings(PrefService* prefs) {
  const auto& stored_settings = prefs->GetDict(kSettingsPref).empty()
      ? prefs->GetDict("soulu.settings") : prefs->GetDict(kSettingsPref);
  const auto* saved = stored_settings.FindDict("adblock");
  auto settings = saved ? saved->Clone() : base::DictValue();
  if (!settings.FindBool("enabled").has_value()) settings.Set("enabled", false);
  settings.EnsureDict("sites");
  return settings;
}

base::DictValue FirstRunState(Profile& profile) {
  const auto& stored_settings = profile.GetPrefs()->GetDict(kSettingsPref).empty()
      ? profile.GetPrefs()->GetDict("soulu.settings")
      : profile.GetPrefs()->GetDict(kSettingsPref);
  const auto* saved = stored_settings.FindDict("onboarding");
  if (saved) return saved->Clone();
  base::DictValue flow;
  flow.Set("step", 1);
  flow.Set("status", profile.IsNewProfile() ? "not_started" : "skipped");
  return flow;
}

bool IsFirstRunPending(Profile& profile) {
  if (profile.IsOffTheRecord()) return false;
  auto flow = FirstRunState(profile);
  const auto* status = flow.FindString("status");
  return status && *status == "not_started";
}

base::DictValue ReadSiteExceptions(const HostContentSettingsMap& map) {
  base::DictValue sites;
  for (const auto& permission : kSitePermissions) {
    for (const auto& exception : map.GetSettingsForOneType(permission.type)) {
      if (exception.source != HostContentSettingsMap::ProviderType::kPrefProvider ||
          exception.incognito || exception.IsExpired() ||
          exception.secondary_pattern != ContentSettingsPattern::Wildcard()) {
        continue;
      }
      const GURL origin(exception.primary_pattern.ToString());
      if (!origin.SchemeIsHTTPOrHTTPS() || !origin.is_valid() ||
          ContentSettingsPattern::FromURLNoWildcard(origin) != exception.primary_pattern) {
        continue;
      }
      const auto setting = exception.GetContentSetting();
      const int selection = setting == CONTENT_SETTING_ALLOW ? 0 :
                            setting == CONTENT_SETTING_ASK ? 1 :
                            setting == CONTENT_SETTING_BLOCK ? 2 : -1;
      if (selection >= 0) {
        sites.EnsureDict(url::Origin::Create(origin).Serialize())->Set(permission.key, selection);
      }
    }
  }
  return sites;
}

base::DictValue ReadCurrentSiteExceptions(const HostContentSettingsMap& map,
                                         const GURL& url) {
  base::DictValue settings;
  const auto primary = ContentSettingsPattern::FromURLNoWildcard(url);
  for (const auto& permission : kSitePermissions) {
    content_settings::SettingInfo info;
    const auto value = map.GetContentSetting(url, url, permission.type, &info);
    if (info.source != content_settings::SettingSource::kUser ||
        info.primary_pattern != primary ||
        info.secondary_pattern != ContentSettingsPattern::Wildcard()) continue;
    const int choice = value == CONTENT_SETTING_ALLOW ? 0 :
                       value == CONTENT_SETTING_ASK ? 1 :
                       value == CONTENT_SETTING_BLOCK ? 2 : -1;
    if (choice >= 0) settings.Set(permission.key, choice);
  }
  return settings;
}

constexpr std::string_view kToolbarVisibilitySettings[] = {
    "showSidebar", "showBack", "showHome", "showFavorites", "showNewTab",
    "showDownloads", "vpnToolbarVisible"};

bool IsToolbarVisibilitySetting(std::string_view key) {
  return std::ranges::find(kToolbarVisibilitySettings, key) !=
         std::ranges::end(kToolbarVisibilitySettings);
}

bool LooksLikeWebAddress(std::string_view text, const GURL& fixed) {
  if (!fixed.is_valid() || !fixed.SchemeIsHTTPOrHTTPS() ||
      text.find_first_of(" \t\r\n") != std::string_view::npos) {
    return false;
  }
  return GURL(text).SchemeIsHTTPOrHTTPS() || fixed.has_port() ||
         fixed.HostIsIPAddress() || fixed.DomainIs("localhost") ||
         fixed.host().find('.') != std::string_view::npos;
}

std::string FaviconDataUrl(const gfx::Image& image) {
  const auto png = image.As1xPNGBytes();
  if (!png || png->size() == 0) return {};
  return base::StrCat(
      {"data:image/png;base64,", base::Base64Encode(base::span(*png))});
}

std::string TabFavicon(content::WebContents* contents) {
  auto* driver = favicon::ContentFaviconDriver::FromWebContents(contents);
  // Aruni: show no favicon for the home page; avoid Chromium's NTP logo.
  if (!driver || !driver->FaviconIsValid() || IsAruniHome(contents->GetVisibleURL())) {
    return {};
  }
  return FaviconDataUrl(driver->GetFavicon());
}

std::vector<ProfileAttributesEntry*> VisibleProfiles() {
  auto* manager = g_browser_process->profile_manager();
  if (!manager) {
    return {};
  }
  return manager->GetProfileAttributesStorage()
      .GetAllProfilesAttributesSortedForDisplay();
}
std::string Id(tabs::TabInterface* tab) {
  return std::string(tabs_api::NodeId::FromTabHandle(tab->GetHandle()).Id());
}

std::string_view SearchPrefix(std::string_view engine) {
  if (engine == "google") return "https://www.google.com/search?q=";
  if (engine == "yandex") return "https://yandex.ru/search/?text=";
  if (engine == "bing") return "https://www.bing.com/search?q=";
  if (engine == "duckduckgo") return "https://duckduckgo.com/?q=";
  if (engine == "perplexity") return "https://www.perplexity.ai/search?s=o&q=";
  return {};
}

std::optional<SearchEngineType> NativeSearchEngine(std::string_view engine) {
  if (engine == "google") return SEARCH_ENGINE_GOOGLE;
  if (engine == "yandex") return SEARCH_ENGINE_YANDEX;
  if (engine == "bing") return SEARCH_ENGINE_BING;
  if (engine == "duckduckgo") return SEARCH_ENGINE_DUCKDUCKGO;
  return std::nullopt;
}

#if BUILDFLAG(IS_WIN)
bool IsAruniDefaultBrowser() {
  constexpr const wchar_t* kChoices[] = {
      L"Software\\Microsoft\\Windows\\Shell\\Associations\\UrlAssociations\\http\\UserChoice",
      L"Software\\Microsoft\\Windows\\Shell\\Associations\\UrlAssociations\\https\\UserChoice"};
  for (const auto* key : kChoices) {
    std::wstring program;
    base::win::RegKey choice(HKEY_CURRENT_USER, key, KEY_QUERY_VALUE);
    if (choice.ReadValue(L"ProgId", &program) != ERROR_SUCCESS ||
        !base::EqualsCaseInsensitiveASCII(base::WideToUTF16(program), "AruniChromium.Url")) {
      return false;
    }
  }
  return true;
}

bool ParseAruniMenu(const base::ListValue& items,
                     int depth,
                     size_t& count,
                     aruni::MenuModel& output) {
  if (depth > 4) {
    return false;
  }
  for (const auto& value : items) {
    const auto* item = value.GetIfDict();
    if (++count > 100 || !item) {
      return false;
    }
    const auto* type = item->FindString("type");
    if (type && *type == "separator") {
      output.push_back(aruni::MenuItem::Separator());
      continue;
    }
    const auto* label = item->FindString("label");
    const auto* accelerator = item->FindString("accelerator");
    if (!label || label->empty() || label->size() > 512 ||
        (accelerator && accelerator->size() > 100)) {
      return false;
    }
    aruni::MenuItem row;
    row.command = item->FindInt("command").value_or(0);
    row.label = base::UTF8ToWide(*label);
    if (accelerator) {
      row.accelerator = base::UTF8ToWide(*accelerator);
    }
    row.enabled = item->FindBool("enabled").value_or(true);
    row.checked = item->FindBool("checked").value_or(false);
    if (type && *type == "radio") {
      row.type = aruni::MenuItemType::Radio;
    } else if ((type && *type == "check") || row.checked) {
      row.type = aruni::MenuItemType::Check;
    } else if (type && *type != "action" && *type != "submenu") {
      return false;
    }
    if (const auto* children = item->FindList("children")) {
      row.type = aruni::MenuItemType::Submenu;
      if (children->empty() || !ParseAruniMenu(*children, depth + 1, count, row.children)) {
        return false;
      }
    } else if (row.command <= 0 || (type && *type == "submenu")) {
      return false;
    }
    output.push_back(std::move(row));
  }
  return true;
}
#endif

bookmarks::BookmarkModel* BookmarkModelFor(Profile* profile) {
  if (profile->IsOffTheRecord()) {
    return nullptr;
  }
  auto* model = BookmarkModelFactory::GetForBrowserContext(profile);
  return model && model->loaded() ? model : nullptr;
}

void AppendBookmarks(bookmarks::BookmarkModel& model,
                     const bookmarks::BookmarkNode& folder,
                     int parent_id,
                     base::ListValue& rows) {
  int order = 0;
  for (const auto& child : folder.children()) {
    if (!base::IsValueInRangeForNumericType<int>(child->id())) {
      continue;
    }
    const int id = static_cast<int>(child->id());
    base::DictValue row;
    row.Set("id", id);
    row.Set("parentId", parent_id);
    row.Set("order", order++);
    row.Set("type", child->is_folder() ? "folder" : "url");
    row.Set("title", base::UTF16ToUTF8(child->GetTitle()));
    row.Set("url", child->url().spec());
    row.Set("createdAt", child->date_added().InMillisecondsFSinceUnixEpoch());
    if (child->is_url()) {
      auto favicon = FaviconDataUrl(model.GetFavicon(child.get()));
      if (!favicon.empty()) row.Set("favicon", std::move(favicon));
    }
    rows.Append(std::move(row));
    if (child->is_folder()) {
      AppendBookmarks(model, *child, id, rows);
    }
  }
}

base::ListValue ReadBookmarks(bookmarks::BookmarkModel* model) {
  base::ListValue rows;
  if (model) {
    AppendBookmarks(*model, *model->bookmark_bar_node(), 0, rows);
  }
  return rows;
}

const bookmarks::BookmarkNode* FindBookmark(bookmarks::BookmarkModel& model,
                                           int id) {
  const auto* node = bookmarks::GetBookmarkNodeByID(&model, id);
  const auto* bar = model.bookmark_bar_node();
  return node && node != bar && node->HasAncestor(bar) ? node : nullptr;
}

struct BookmarkImportStats {
  int added = 0;
  int folders = 0;
  int skipped = 0;
};

// Merges rows into the bookmarks bar. Folders with the same title are reused and
// a URL with the same title in the same folder is a duplicate, so repeated
// imports add nothing.
bool ImportBookmarks(bookmarks::BookmarkModel& model, const base::ListValue& entries,
                     BookmarkImportStats* stats = nullptr) {
  if (entries.size() > 20000) return false;
  struct Entry { int id; int parent; bool folder; std::u16string title; GURL url; };
  std::vector<Entry> ready;
  std::set<int> ids;
  std::set<int> folders;
  for (const auto& value : entries) {
    const auto* row = value.GetIfDict();
    const auto id = row ? row->FindInt("id") : std::nullopt;
    const auto parent = row ? row->FindInt("parentId") : std::nullopt;
    const auto* type = row ? row->FindString("type") : nullptr;
    const auto* title = row ? row->FindString("title") : nullptr;
    const auto* address = row ? row->FindString("url") : nullptr;
    const GURL url(address ? *address : "");
    if (!id || *id <= 0 || !parent || *parent < 0 || !type ||
        (*type != "folder" && *type != "url") || !title || title->size() > 16384 ||
        (*type == "url" && !IsCustomPageAddress(url)) ||
        !ids.insert(*id).second || *parent == *id) return false;
    if (*parent && !folders.contains(*parent)) {
      const auto* existing = FindBookmark(model, *parent);
      if (ids.contains(*parent) || !existing || !existing->is_folder()) return false;
    }
    const bool folder = *type == "folder";
    if (folder) folders.insert(*id);
    ready.push_back({*id, *parent, folder, base::UTF8ToUTF16(*title), url});
  }
  model.BeginExtensiveChanges();
  std::map<int, const bookmarks::BookmarkNode*> imported;
  for (const auto& entry : ready) {
    const auto matched_parent = imported.find(entry.parent);
    const auto* parent = entry.parent == 0 ? model.bookmark_bar_node() :
        matched_parent != imported.end() ? matched_parent->second : FindBookmark(model, entry.parent);
    auto match = std::ranges::find_if(parent->children(), [&](const auto& child) {
      return child->is_folder() == entry.folder && child->GetTitle() == entry.title &&
             (entry.folder || child->url() == entry.url);
    });
    if (match != parent->children().end()) {
      if (entry.folder) imported.emplace(entry.id, match->get());
      else if (stats) ++stats->skipped;
      continue;
    }
    if (entry.folder) {
      imported.emplace(entry.id, model.AddFolder(parent, parent->children().size(), entry.title));
      if (stats) ++stats->folders;
    } else {
      model.AddURL(parent, parent->children().size(), entry.title, entry.url);
      if (stats) ++stats->added;
    }
  }
  model.EndExtensiveChanges();
  return true;
}

bool ReadChromiumBookmarkRows(const base::ListValue& nodes,
                              int parent_id,
                              int depth,
                              base::ListValue& rows) {
  if (depth > 64) return false;
  for (const auto& value : nodes) {
    const auto* node = value.GetIfDict();
    const auto* type = node ? node->FindString("type") : nullptr;
    const auto* name = node ? node->FindString("name") : nullptr;
    if (!type || !name || name->size() > 16384) return false;
    const bool folder = *type == "folder";
    const auto* children = folder ? node->FindList("children") : nullptr;
    const auto* address = folder ? nullptr : node->FindString("url");
    if ((!folder && *type != "url") || (folder && !children)) return false;
    if (!folder && (!address || !IsCustomPageAddress(GURL(*address)))) continue;
    if (rows.size() >= 20000) return false;
    const int id = static_cast<int>(rows.size()) + 1;
    base::DictValue row;
    row.Set("id", id);
    row.Set("parentId", parent_id);
    row.Set("type", *type);
    row.Set("title", *name);
    if (address) row.Set("url", *address);
    rows.Append(std::move(row));
    if (children && !ReadChromiumBookmarkRows(*children, id, depth + 1, rows)) return false;
  }
  return true;
}

std::optional<base::ListValue> ReadChromiumBookmarks(const base::FilePath& directory) {
  base::ListValue rows;
  bool found = false;
  for (const auto* name : {"Bookmarks", "AccountBookmarks"}) {
    const auto path = directory.AppendASCII(name);
    if (!base::PathExists(path)) continue;
    found = true;
    std::string bytes;
    if (!base::ReadFileToStringWithMaxSize(path, &bytes, 32 * 1024 * 1024)) return std::nullopt;
    const auto parsed = base::JSONReader::Read(bytes, base::JSON_PARSE_RFC);
    const auto* roots = parsed && parsed->is_dict() ? parsed->GetDict().FindDict("roots") : nullptr;
    if (!roots) return std::nullopt;
    for (const auto* key : {"bookmark_bar", "other", "synced"}) {
      const auto* root = roots->FindDict(key);
      if (!root) continue;
      const auto* children = root->FindList("children");
      if (!children) return std::nullopt;
      if (children->empty()) continue;
      int parent = 0;
      if (std::string_view(key) != "bookmark_bar") {
        const auto* folder_name = root->FindString("name");
        if (!folder_name || folder_name->size() > 16384 || rows.size() >= 20000) return std::nullopt;
        parent = static_cast<int>(rows.size()) + 1;
        base::DictValue row;
        row.Set("id", parent);
        row.Set("parentId", 0);
        row.Set("type", "folder");
        row.Set("title", *folder_name);
        rows.Append(std::move(row));
      }
      if (!ReadChromiumBookmarkRows(*children, parent, 0, rows)) return std::nullopt;
    }
  }
  if (!found) return std::nullopt;
  return rows;
}

// A running Chrome/Edge holds History and Web Data with exclusive SQLite
// locking, so reading them in place fails. Read a private copy instead.
base::FilePath CopyDatabaseForImport(const base::FilePath& path, base::ScopedTempDir& temp) {
  if (!temp.CreateUniqueTempDir()) return path;
  const auto copy = temp.GetPath().Append(path.BaseName());
  return base::CopyFile(path, copy) ? copy : path;
}

std::optional<history::URLRows> ReadChromiumHistory(const base::FilePath& directory) {
  base::ScopedTempDir temp;  // Outlives `database`.
  const auto path = CopyDatabaseForImport(directory.AppendASCII("History"), temp);
  sql::Database database(sql::DatabaseOptions().set_read_only(true).set_exclusive_locking(false),
                         sql::Database::Tag("History"));
  if (!database.Open(path)) return std::nullopt;
  sql::Statement query(database.GetUniqueStatement(
      "SELECT url, title, visit_count, typed_count, last_visit_time, hidden "
      "FROM urls WHERE last_visit_time > 0 ORDER BY last_visit_time DESC LIMIT 100001"));
  if (!query.is_valid()) return std::nullopt;
  history::URLRows rows;
  size_t scanned = 0;
  while (query.Step()) {
    if (++scanned > 100000) return std::nullopt;
    const GURL url(query.ColumnStringView(0));
    const auto visit = base::Time::FromDeltaSinceWindowsEpoch(base::Microseconds(query.ColumnInt64(4)));
    if (!IsCustomPageAddress(url) || visit > base::Time::Now()) continue;
    history::URLRow row(url);
    row.set_title(query.ColumnString16(1));
    row.set_visit_count(std::max(0, query.ColumnInt(2)));
    row.set_typed_count(std::clamp(query.ColumnInt(3), 0, row.visit_count()));
    row.set_last_visit(visit);
    row.set_hidden(query.ColumnBool(5));
    rows.push_back(std::move(row));
  }
  if (!query.Succeeded()) return std::nullopt;
  return rows;
}

std::optional<std::vector<autofill::AutocompleteEntry>> ReadChromiumFormValues(
    const base::FilePath& directory) {
  base::ScopedTempDir temp;  // Outlives `database`.
  const auto path = CopyDatabaseForImport(directory.AppendASCII("Web Data"), temp);
  sql::Database database(sql::DatabaseOptions().set_read_only(true).set_exclusive_locking(false),
                         sql::Database::Tag("Web"));
  if (!database.Open(path)) return std::nullopt;
  sql::Statement query(database.GetUniqueStatement(
      "SELECT name, value, date_created, date_last_used FROM autofill LIMIT 50001"));
  if (!query.is_valid()) return std::nullopt;
  std::vector<autofill::AutocompleteEntry> rows;
  size_t scanned = 0;
  const auto now = base::Time::Now();
  while (query.Step()) {
    if (++scanned > 50000) return std::nullopt;
    auto name = query.ColumnString16(0);
    auto value = query.ColumnString16(1);
    if (name.empty() || value.empty() || name.size() > 1024 || value.size() > 4096 ||
        name.contains(u'\0') || value.contains(u'\0')) continue;
    const auto created = base::Time::FromTimeT(query.ColumnInt64(2));
    const auto last_used = base::Time::FromTimeT(query.ColumnInt64(3));
    if (created.is_null() || last_used < created || last_used > now) continue;
    rows.emplace_back(autofill::AutocompleteKey(name, value), created, last_used);
  }
  if (!query.Succeeded()) return std::nullopt;
  return rows;
}

// Converts importer entries (Firefox, bookmarks HTML) to the rows that
// ImportBookmarks merges. Toolbar entries carry the toolbar folder as path[0].
base::ListValue BookmarkRowsFromEntries(
    const std::vector<user_data_importer::ImportedBookmarkEntry>& entries) {
  base::ListValue rows;
  std::map<std::vector<std::u16string>, int> folders;
  auto folder = [&](const std::vector<std::u16string>& path) {
    int parent = 0;
    std::vector<std::u16string> prefix;
    for (const auto& name : path) {
      prefix.push_back(name);
      auto found = folders.find(prefix);
      if (found == folders.end()) {
        const int id = static_cast<int>(rows.size()) + 1;
        base::DictValue row;
        row.Set("id", id);
        row.Set("parentId", parent);
        row.Set("type", "folder");
        row.Set("title", base::UTF16ToUTF8(name.substr(0, 16384)));
        rows.Append(std::move(row));
        found = folders.emplace(prefix, id).first;
      }
      parent = found->second;
    }
    return parent;
  };
  for (const auto& entry : entries) {
    if (rows.size() >= 19000) break;
    std::vector<std::u16string> path = entry.path;
    if (entry.in_toolbar && !path.empty()) path.erase(path.begin());
    if (entry.is_folder) {
      if (!entry.title.empty()) path.push_back(entry.title);
      folder(path);
      continue;
    }
    if (!IsCustomPageAddress(entry.url)) continue;
    const int parent = folder(path);
    base::DictValue row;
    row.Set("id", static_cast<int>(rows.size()) + 1);
    row.Set("parentId", parent);
    row.Set("type", "url");
    const std::u16string title =
        entry.title.empty() ? base::UTF8ToUTF16(entry.url.spec()) : entry.title;
    row.Set("title", base::UTF16ToUTF8(title.substr(0, 16384)));
    row.Set("url", entry.url.spec());
    rows.Append(std::move(row));
  }
  return rows;
}

int CountBookmarkUrls(const base::ListValue& rows) {
  int count = 0;
  for (const auto& row : rows) {
    const auto* type = row.GetDict().FindString("type");
    if (type && *type == "url") ++count;
  }
  return count;
}

// sql::Database needs compile-time tags and statements, hence the flag.
std::optional<int> CountImportRows(const base::FilePath& file, bool history) {
  base::ScopedTempDir temp;  // Outlives 'database'.
  const auto path = CopyDatabaseForImport(file, temp);
  sql::Database database(sql::DatabaseOptions().set_read_only(true).set_exclusive_locking(false),
                         history ? sql::Database::Tag("History") : sql::Database::Tag("Web"));
  if (!database.Open(path)) return std::nullopt;
  sql::Statement query(history
      ? database.GetUniqueStatement("SELECT COUNT(*) FROM urls WHERE last_visit_time > 0")
      : database.GetUniqueStatement("SELECT COUNT(*) FROM autofill"));
  if (!query.is_valid() || !query.Step()) return std::nullopt;
  return query.ColumnInt(0);
}

// What a Chromium-family profile offers, with counts and short reasons.
struct ChromiumCapabilityData {
  base::DictValue capabilities;
  std::optional<ChromiumSessionCommands> session;
};

ChromiumCapabilityData ChromiumCapabilities(const base::FilePath& path) {
  ChromiumCapabilityData data;
  auto& caps = data.capabilities;
  auto set = [&](std::string_view key, std::string_view status, std::optional<int> count,
                 std::string_view reason = {}) {
    base::DictValue entry;
    entry.Set("status", status);
    if (count) entry.Set("count", *count);
    if (!reason.empty()) entry.Set("reason", reason);
    caps.Set(key, std::move(entry));
  };
  if (!base::PathExists(path.AppendASCII("Bookmarks")) &&
      !base::PathExists(path.AppendASCII("AccountBookmarks"))) {
    set("bookmarks", "not_found", std::nullopt);
  } else if (const auto rows = ReadChromiumBookmarks(path)) {
    const int count = CountBookmarkUrls(*rows);
    set("bookmarks", count ? "available" : "not_found", count);
  } else {
    set("bookmarks", "blocked", std::nullopt, "unreadable");
  }
  const struct {
    const char* key;
    const char* file;
    bool history;
  } tables[] = {
      {"history", "History", true},
      {"autofill", "Web Data", false},
  };
  for (const auto& table : tables) {
    const auto file = path.AppendASCII(table.file);
    if (base::GetFileSize(file).value_or(0) <= 0) {
      set(table.key, "not_found", std::nullopt);
    } else if (const auto count = CountImportRows(file, table.history)) {
      set(table.key, *count ? "available" : "not_found", *count);
    } else {
      set(table.key, "blocked", std::nullopt, "unreadable");
    }
  }
  const auto session = LatestChromiumSession(path);
  if (session.empty()) {
    set("tabs", "not_found", std::nullopt);
  } else {
    base::File file(session, base::File::FLAG_OPEN | base::File::FLAG_READ);
    std::array<uint8_t, 8> header;
    const bool supported = file.IsValid() &&
        file.ReadAtCurrentPos(header).value_or(0) == header.size() &&
        IsSupportedChromiumSessionHeader(header);
    file.Close();
    if (!supported) {
      set("tabs", "blocked", std::nullopt, "Encrypted session");
    } else {
      data.session = ReadChromiumSessionCommands(path);
      if (!data.session) set("tabs", "blocked", std::nullopt, "unreadable");
    }
  }
  set("passwords", "csv", std::nullopt);
  set("preferences", "unsupported", std::nullopt);
  // Chromium keeps <User Data>\lockfile open (delete-on-close) while it runs.
  caps.Set("running", base::PathExists(path.DirName().AppendASCII("lockfile")) ||
                      base::PathExists(path.AppendASCII("lockfile")));
  return data;
}

// Drops rows whose URL the destination history already has at the same or a
// later time, so importing the same source twice adds no visits.
class AruniHistoryFilterTask : public history::HistoryDBTask {
 public:
  AruniHistoryFilterTask(history::URLRows rows,
                          base::OnceCallback<void(history::URLRows, int)> done)
      : rows_(std::move(rows)), done_(std::move(done)) {}
  bool RunOnDBThread(history::HistoryBackend*, history::HistoryDatabase* db) override {
    for (auto& row : rows_) {
      history::URLRow existing;
      if (db && db->GetRowForURL(row.url(), &existing) &&
          existing.last_visit() >= row.last_visit()) {
        ++skipped_;
        continue;
      }
      kept_.push_back(std::move(row));
    }
    return true;
  }
  void DoneRunOnMainThread() override { std::move(done_).Run(std::move(kept_), skipped_); }

 private:
  history::URLRows rows_;
  history::URLRows kept_;
  int skipped_ = 0;
  base::OnceCallback<void(history::URLRows, int)> done_;
};

base::Value ChangeBookmark(bookmarks::BookmarkModel& model,
                           const base::DictValue& change) {
  const auto* kind = change.FindString("kind");
  if (!kind) {
    return {};
  }
  const auto id = change.FindInt("id");
  if (change.contains("id") && !id) {
    return {};
  }
  const auto* node = id ? FindBookmark(model, *id) : nullptr;
  if (id && !node) {
    return {};
  }
  constexpr auto source = bookmarks::metrics::BookmarkEditSource::kUser;
  int result_id = id.value_or(0);
  if (*kind == "remove" && node) {
    model.Remove(node, source, FROM_HERE);
  } else {
    const auto parent_id = change.FindInt("parentId");
    if (!parent_id) {
      return {};
    }
    const auto* parent = *parent_id ? FindBookmark(model, *parent_id)
                                    : model.bookmark_bar_node();
    if (!parent || !parent->is_folder() ||
        (node && (node == parent || parent->HasAncestor(node)))) {
      return {};
    }
    size_t index = parent->children().size();
    if (*kind == "move" && node) {
      const auto before = change.FindInt("beforeId");
      const auto after = change.FindInt("afterId");
      if (before || after) {
        const auto* anchor = FindBookmark(model, before ? *before : *after);
        if (!anchor || anchor == node || anchor->parent() != parent) {
          return {};
        }
        index = parent->GetIndexOf(anchor).value() + (before ? 0 : 1);
      }
      model.Move(node, parent, index);
    } else if (*kind == "save") {
      const auto* title = change.FindString("title");
      const bool folder = change.FindBool("folder").value_or(false);
      const auto* address = change.FindString("url");
      const GURL url(address ? *address : "");
      if (!title || title->empty() || (node && node->is_folder() != folder) ||
          (!folder && (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS() ||
                       url.has_username() || url.has_password()))) {
        return {};
      }
      const auto name = base::UTF8ToUTF16(*title);
      if (node) {
        model.SetTitle(node, name, source);
        if (!folder) {
          model.SetURL(node, url, source);
        }
        if (node->parent() != parent) {
          model.Move(node, parent, index);
        }
      } else {
        node = folder ? model.AddFolder(parent, index, name)
                      : model.AddNewURL(parent, index, name, url);
      }
      if (!node || !base::IsValueInRangeForNumericType<int>(node->id())) {
        return {};
      }
      result_id = static_cast<int>(node->id());
    } else {
      return {};
    }
  }
  base::DictValue result;
  result.Set("id", result_id);
  result.Set("rows", ReadBookmarks(&model));
  return base::Value(std::move(result));
}

base::ListValue ReadDownloads(content::DownloadManager* manager) {
  base::ListValue rows;
  if (!manager) {
    return rows;
  }
  content::DownloadManager::DownloadVector items;
  manager->GetAllDownloads(&items);
  std::ranges::sort(items, [](const auto& a, const auto& b) {
    return a->GetStartTime() > b->GetStartTime();
  });
  for (const auto& item : items) {
    const char* state = "interrupted";
    switch (item->GetState()) {
      case download::DownloadItem::IN_PROGRESS:
        state = "progressing";
        break;
      case download::DownloadItem::COMPLETE:
        state = "completed";
        break;
      case download::DownloadItem::CANCELLED:
        state = "cancelled";
        break;
      default:
        break;
    }
    base::DictValue row;
    row.Set("filename", item->GetFileNameToReportUser().AsUTF8Unsafe());
    row.Set("id", item->GetGuid());
    row.Set("paused", item->IsPaused());
    row.Set("canResume", item->CanResume() &&
                         !item->IsDangerous() && !item->IsInsecure());
    row.Set("canOpen", item->GetState() == download::DownloadItem::COMPLETE &&
                       !item->GetFileExternallyRemoved() &&
                       !item->IsDangerous() && !item->IsInsecure() &&
                       item->CanOpenDownload());
    row.Set("needsReview", item->IsDangerous() || item->IsInsecure());

    row.Set("state", state);
    row.Set("receivedBytes", static_cast<double>(item->GetReceivedBytes()));
    row.Set("totalBytes", static_cast<double>(item->GetTotalBytes()));
    rows.Append(std::move(row));
  }
  return rows;
}
}  // namespace

#if BUILDFLAG(IS_WIN)
aruni::VisionContext::VisionContext(bool english, Action action)
    : english(english), action(std::move(action)) {}
aruni::VisionContext::~VisionContext() = default;

bool aruni::DeferCloseForHistoryCleanup(BrowserWindowInterface* browser,
                                        base::OnceClosure resume) {
  auto* profile = browser->GetProfile();
  auto* window = WebUIBrowserWindow::FromBrowser(browser);
  if (!window || !window->widget() || profile->IsOffTheRecord() ||
      profile->ShutdownStarted()) {
    return false;
  }
  bool another_window = false;
  ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* candidate) {
        another_window = candidate != browser && candidate->GetProfile() == profile &&
                         candidate->GetType() == BrowserWindowInterface::TYPE_NORMAL &&
                         candidate->GetTabStripModel() &&
                         !candidate->GetTabStripModel()->empty();
        return !another_window;
      });
  if (another_window) return false;
  return AruniHistoryCleanup::For(profile).DeferClose(
      window->widget()->GetWeakPtr(), std::move(resume));
}
#endif



// Counts what Chromium's importers write and routes bookmarks and history
// through the same duplicate-skipping merge as the Chromium-profile reader.
class AruniProfileWriter : public ProfileWriter {
 public:
  AruniProfileWriter(Profile* profile, base::WeakPtr<AruniMessageHandler> handler)
      : ProfileWriter(profile), profile_(profile->GetWeakPtr()), handler_(std::move(handler)) {}

  void AddPasswordForm(const password_manager::PasswordForm& form) override {
    ProfileWriter::AddPasswordForm(form);
    if (handler_) handler_->ImportRecord("passwords", 1, 0, 0);
  }
  void AddHistoryPage(const history::URLRows& page, history::VisitSource source) override {
    if (handler_) handler_->ImportHistoryRows(profile_, page, source);
  }
  void AddBookmarks(const std::vector<user_data_importer::ImportedBookmarkEntry>& bookmarks,
                    const std::u16string&) override {
    auto* model = profile_ ? BookmarkModelFor(profile_.get()) : nullptr;
    const auto rows = BookmarkRowsFromEntries(bookmarks);
    BookmarkImportStats stats;
    const bool added = model && ImportBookmarks(*model, rows, &stats);
    if (!handler_) return;
    if (added) {
      handler_->ImportRecord("bookmarks", stats.added, stats.skipped, 0);
    } else {
      handler_->ImportRecord("bookmarks", 0, 0, CountBookmarkUrls(rows), "error",
                             "The bookmarks could not be added");
    }
  }
  void AddKeywords(TemplateURLService::OwnedTemplateURLVector template_urls,
                   bool unique_on_host_and_path) override {
    const int count = static_cast<int>(template_urls.size());
    ProfileWriter::AddKeywords(std::move(template_urls), unique_on_host_and_path);
    if (handler_) handler_->ImportRecord("preferences", count, 0, 0);
  }
  void AddAutocompleteFormDataEntries(
      const std::vector<autofill::AutocompleteEntry>& entries) override {
    ProfileWriter::AddAutocompleteFormDataEntries(entries);
    if (handler_) handler_->ImportRecord("autofill", static_cast<int>(entries.size()), 0, 0);
  }

 private:
  ~AruniProfileWriter() override = default;
  base::WeakPtr<Profile> profile_;
  base::WeakPtr<AruniMessageHandler> handler_;
};

AruniMessageHandler::AruniMessageHandler(BrowserWindowInterface* browser)
    : browser_(browser) {
  CHECK(browser_);
  aruni::EnsureMcpHostStarted();
  aruni::RegisterAiWindow(browser_);
  browser_->GetTabStripModel()->AddObserver(this);
  if (!browser_->GetProfile()->IsOffTheRecord()) {
    auto* bookmarks = BookmarkModelFactory::GetForBrowserContext(browser_->GetProfile());
    if (bookmarks) bookmarks_observer_.Observe(bookmarks);
    auto* reading = ReadingListModelFactory::GetForBrowserContext(browser_->GetProfile());
    if (reading) reading_observer_.Observe(reading);
  }
  settings_observer_.Init(browser_->GetProfile()->GetPrefs());
  settings_observer_.Add(kSettingsPref, base::BindRepeating(
      &AruniMessageHandler::ScheduleState, base::Unretained(this)));
  for (const char* key : {prefs::kPromptForDownload, prefs::kDownloadDefaultDirectory,
                          prefs::kSavingBrowserHistoryDisabled, prefs::kRestoreOnStartup,
                          prefs::kURLsToRestoreOnStartup}) {
    settings_observer_.Add(key, base::BindRepeating(
        &AruniMessageHandler::ScheduleState, base::Unretained(this)));
  }
  downloads_ = std::make_unique<download::AllDownloadItemNotifier>(
      browser_->GetProfile()->GetDownloadManager(),
      static_cast<download::AllDownloadItemNotifier::Observer*>(this));
  permission_prompts_changed_ = aruni::OnPermissionPromptsChanged(base::BindRepeating(
      &AruniMessageHandler::ScheduleState, base::Unretained(this)));
  aruni::AddMcpStateObserver(base::BindRepeating(
      &AruniMessageHandler::ScheduleState, base::Unretained(this)));
}
AruniMessageHandler::~AruniMessageHandler() {
  aruni::UnregisterAiWindow(browser_);
  CancelImportForShutdown();
  if (search_suggestions_) search_suggestions_->RemoveObserver(this);
  if (file_dialog_) file_dialog_->ListenerDestroyed();
}

void AruniMessageHandler::RegisterMessages() {
  web_ui()->RegisterMessageCallback(
      "aruni.request", base::BindRepeating(&AruniMessageHandler::Request,
                                           base::Unretained(this)));
}
void AruniMessageHandler::OnJavascriptDisallowed() {
  last_sent_state_.reset();
#if BUILDFLAG(IS_WIN)
  video_auth_request_.reset();
  video_auth_state_.clear();
  video_auth_verifier_.clear();
#endif
  video_poll_.Stop();
  video_documents_.clear();
  video_encryptor_pending_ = false;
  CancelImportForShutdown();
  import_request_ = base::Value();
  import_sources_.reset();
  import_catalog_loading_ = false;
  picking_import_file_kind_.clear();
  import_files_.clear();
  import_portable_profiles_.clear();
  import_chromium_profiles_.clear();
  import_firefox_sessions_.clear();
  background_tabs_timer_.Stop();
  background_tabs_.clear();
  cosmetic_timer_.Stop();
  weak_factory_.InvalidateWeakPtrs();
  translation_loaders_.clear();
  city_loaders_.clear();
  file_dialog_request_ = base::Value();
  site_removal_request_ = base::Value();
  history_queries_.TryCancelAll();
  search_timeout_.Stop();
  search_engine_loaded_ = {};
  if (search_suggestions_) {
    search_suggestions_->RemoveObserver(this);
    search_suggestions_.reset();
  }
  search_request_id_ = base::Value();
  search_matches_ = base::ListValue();
  overview_visible_ = false;
  overview_thumbnails_.clear();
  tab_preview_ = OverviewThumbnail();
  tab_preview_id_.clear();
  tab_state_pending_ = false;
  state_pending_ = false;
  downloads_pending_ = false;
  reading_list_pending_ = false;
}

base::DictValue AruniMessageHandler::Settings() const {
  auto* profile_prefs = browser_->GetProfile()->GetPrefs();
  auto settings = profile_prefs->GetDict(kSettingsPref).Clone();
  if (settings.empty()) settings = profile_prefs->GetDict("soulu.settings").Clone();
  settings.Set("askDownloadLocation", profile_prefs->GetBoolean(prefs::kPromptForDownload));
  settings.Set("downloadPath", profile_prefs->GetFilePath(prefs::kDownloadDefaultDirectory).AsUTF8Unsafe());
  settings.Set("saveHistory", !browser_->GetProfile()->IsOffTheRecord() &&
                                  !profile_prefs->GetBoolean(prefs::kSavingBrowserHistoryDisabled));
  if (!settings.FindBool("historyGroupDays").has_value()) settings.Set("historyGroupDays", true);
  settings.Remove("featuresSettingsRequest");
  if (!settings.FindString("historyDefaultFilter")) settings.Set("historyDefaultFilter", "all");
  if (!settings.FindString("layout")) settings.Set("layout", "compact");  // default compact layout
  if (!settings.FindString("theme")) settings.Set("theme", "system");
  if (!settings.FindString("language")) settings.Set("language", "ru");
  if (!settings.FindBool("automaticCookieConsent").has_value())
    settings.Set("automaticCookieConsent", true);
  if (!settings.FindString("cookieConsentExceptions"))
    settings.Set("cookieConsentExceptions", "");
  if (!settings.FindBool("videoTranslationEnabled").has_value())
    settings.Set("videoTranslationEnabled", true);
  if (!settings.FindString("performanceMode")) settings.Set("performanceMode", "balanced");
  if (!settings.FindString("backgroundTabTimeout")) settings.Set("backgroundTabTimeout", "300");
  if (!settings.FindString("performanceExclusions")) settings.Set("performanceExclusions", "");
  if (!settings.FindBool("freezeBackgroundTabs").has_value()) settings.Set("freezeBackgroundTabs", false);
  settings.Set("addressPosition", "center");
  for (const auto* key : {"showSidebar", "showBack", "showNewTab", "showDownloads"})
    settings.Set(key, true);
  if (!settings.FindString("extensionsPosition")) settings.Set("extensionsPosition", "left");
  if (!settings.FindString("downloadsMode")) settings.Set("downloadsMode", "dynamic");
  if (!settings.FindString("addressOpenMode")) settings.Set("addressOpenMode", "current");
  if (!settings.FindString("searchEngine")) settings.Set("searchEngine", "google");
  // Aruni first-launch defaults: bookmarks bar hidden.
  if (!settings.FindString("bookmarksBarMode")) settings.Set("bookmarksBarMode", "never");
  if (!settings.FindString("bookmarksBarPosition")) settings.Set("bookmarksBarPosition", "above");
  if (!settings.FindBool("mattePanel")) settings.Set("mattePanel", false);
  for (const auto key : kToolbarVisibilitySettings) {
    // Aruni first-launch defaults: no Home and no VPN toolbar buttons.
    if (!settings.FindBool(key).has_value())
      settings.Set(key, key != "showHome" && key != "vpnToolbarVisible");
  }
  if (!settings.FindBool("bookmarksIconsOnly").has_value()) {
    settings.Set("bookmarksIconsOnly", false);
  }
  // Home favorites and the Home logo were removed; drop their legacy keys.
  settings.Remove("homeFavoriteIds");
  settings.Remove("homeShowLogo");
  settings.Remove("homeShowShortcuts");
  if (!settings.FindString("homeWeatherMode")) settings.Set("homeWeatherMode", "automatic");
  if (!settings.FindString("homeWeatherCity")) settings.Set("homeWeatherCity", "");
  if (!settings.FindString("homeWeatherUnits")) settings.Set("homeWeatherUnits", "celsius");
  if (!settings.FindString("homeMode")) settings.Set("homeMode", "aruni");
  if (!settings.FindString("homeUrl")) settings.Set("homeUrl", "");
  if (!settings.FindString("newTabMode")) settings.Set("newTabMode", "aruni");
  if (!settings.FindString("newTabUrl")) settings.Set("newTabUrl", "");
  if (!settings.FindString("translationTarget")) settings.Set("translationTarget", "ru");
  const auto startup = SessionStartupPref::GetStartupPref(browser_->GetProfile());
  if (!settings.FindString("startupUrl")) settings.Set("startupUrl", "");
  if (startup.ShouldRestoreLastSession()) {
    settings.Set("startupMode", "continue");
  } else if (startup.ShouldOpenUrls() && !startup.urls.empty()) {
    const auto& start = startup.urls.front();
    settings.Set("startupMode", start.spec() == "about:blank" ? "blank" : "custom");
    if (IsCustomPageAddress(start)) settings.Set("startupUrl", start.spec());
  } else {
    settings.Set("startupMode", "aruni");
  }
  return settings;
}

base::DictValue AruniMessageHandler::Snapshot() const {
  auto* model = browser_->GetTabStripModel();
  base::DictValue state;
  base::ListValue tabs;
  for (int i = 0; i < model->count(); ++i) {
    auto* contents = model->GetWebContentsAt(i);
    const auto id = Id(model->GetTabAtIndex(i));
    int numeric_id = 0;
    CHECK(base::StringToInt(id, &numeric_id));
    base::DictValue tab;
    // The original renderer keys its DOM by numeric tab IDs.
    tab.Set("id", numeric_id);
    // This is the NodeIdConverter wire format used by Chromium's tab service.
    tab.Set("guestTabId", id + ":2");
    tab.Set("title", base::UTF16ToUTF8(contents->GetTitle()));
    tab.Set("url", contents->GetVisibleURL().spec());
    tab.Set("aruniHome", IsAruniHome(contents->GetVisibleURL()));
    tab.Set("generation", NavigationGeneration(contents));
    tab.Set("label", contents->GetVisibleURL().spec());
    tab.Set("favicon", TabFavicon(contents));
    const auto thumbnail = overview_thumbnails_.find(id);
    tab.Set("thumbnail", thumbnail == overview_thumbnails_.end()
                             ? std::string() : thumbnail->second.url);
    tab.Set("active", i == model->active_index());
    tab.Set("loading", contents->IsLoading());
    tab.Set("canGoBack", contents->GetController().CanGoBack());
    tab.Set("audible", contents->IsCurrentlyAudible());
    tab.Set("muted", contents->IsAudioMuted());
    tab.Set("pinned", model->IsTabPinned(i));
    tab.Set("incognito", browser_->GetProfile()->IsOffTheRecord());
    if (i == model->active_index()) {
      state.Set("activeTabId", numeric_id);
      state.Set("page", tab.Clone());
      const auto reader = reader_sessions_.find(numeric_id);
      state.Set("readerActive", reader != reader_sessions_.end() &&
                                    reader->second.active &&
                                    reader->second.generation == NavigationGeneration(contents));
      if (auto prompt = aruni::DescribePermissionPrompt(contents)) {
        state.Set("permissionPrompt", std::move(*prompt));
      }
    }
    tabs.Append(std::move(tab));
  }
  state.Set("tabs", std::move(tabs));
  auto settings = Settings();
  const auto& mode = *settings.FindString("bookmarksBarMode");
  bool bookmarks_bar_visible = mode == "always" ||
                               (mode == "auto" && bookmarks_auto_visible_);
  if ((mode == "newTab" || mode == "home") && model->GetActiveWebContents()) {
    const auto& current = model->GetActiveWebContents()->GetVisibleURL();
    const bool new_tab_mode = mode == "newTab";
    const auto expected = PreferredPage(settings, new_tab_mode ? "newTabMode" : "homeMode",
                                        new_tab_mode ? "newTabUrl" : "homeUrl",
                                        browser_->GetProfile()->IsOffTheRecord());
    bookmarks_bar_visible = current == expected ||
                            (IsAruniHome(current) && IsAruniHome(expected)) ||
                            (new_tab_mode && current.is_empty());
  }
  state.Set("bookmarksBarVisible", bookmarks_bar_visible &&
                                      *settings.FindString("bookmarksBarPosition") != "hidden");
  state.Set("settings", std::move(settings));
  // A capabilities tab can request the actual Aruni settings overlay. Scope
  // the one-shot handoff to the requesting tab, not all profile windows.
  if (auto* active = model->GetActiveWebContents()) {
    const auto& url = active->GetLastCommittedURL();
    const auto* request = browser_->GetProfile()->GetPrefs()->GetDict(kSettingsPref)
                              .FindDict("featuresSettingsRequest");
    if (request && url.SchemeIs("chrome") && url.host() == "new-tab-page" &&
        url.path() == "/aruni/features.html" &&
        request->FindInt("tab").value_or(-1) == sessions::SessionTabHelper::IdForTab(active).id()) {
      state.Set("featuresSettingsRequest", request->Clone());
    }
  }
  base::DictValue version;
  version.Set("aruni", kAruniVersion);
  version.Set("chromium", version_info::GetVersionNumber());
  state.Set("update", std::move(version));
  state.Set("sidebarVisible", sidebar_visible_);
  state.Set("overviewVisible", overview_visible_);
  state.Set("bookmarksSidebarVisible", bookmarks_sidebar_visible_);
  if (auto* window = WebUIBrowserWindow::FromBrowser(browser_)) {
    state.Set("maximized", window->IsMaximized());
    state.Set("fullscreen", window->IsFullscreen());
  }
  auto* bookmark_model = BookmarkModelFor(browser_->GetProfile());
  state.Set("bookmarks", ReadBookmarks(bookmark_model));
  const auto* profile = browser_->GetProfile();
  const auto active_path = profile->GetPath();
  base::ListValue profiles;
  if (!profile->IsOffTheRecord()) {
    for (const auto* entry : VisibleProfiles()) {
      if (entry->IsOmitted()) {
        continue;
      }
      const auto path = entry->GetPath();
      const bool ai_profile =
          (g_browser_process->local_state() &&
           path.AsUTF8Unsafe() ==
               g_browser_process->local_state()->GetString("aruni.mcp.ai_profile_path")) ||
          aruni::IsAiProfile(g_browser_process->profile_manager()->GetProfileByPath(path));
      base::DictValue row;
      row.Set("id", path.BaseName().AsUTF8Unsafe());
      row.Set("name", ai_profile ? "AI-профиль" : base::UTF16ToUTF8(entry->GetName()));
      row.Set("aiProfile", ai_profile);
      row.Set("active", path == active_path);
      profiles.Append(std::move(row));
    }
  }
  state.Set("profiles", std::move(profiles));
  state.Set("activeProfileId", active_path.BaseName().AsUTF8Unsafe());
  state.Set("onboardingActive", IsFirstRunPending(*browser_->GetProfile()));
  state.Set("incognito", browser_->GetProfile()->IsOffTheRecord());
  state.Set("aiProfile", aruni::IsAiProfile(browser_->GetProfile()));
  state.Set("mcpLoginRequired", aruni::IsAiProfile(browser_->GetProfile()) &&
                                   aruni::LoginRequiredBanner());
  state.Set("mcpLoginUrl", aruni::LoginRequiredUrl());
  if (aruni::IsAiProfile(browser_->GetProfile())) {
    if (auto prompt = aruni::PendingMcpConfirmPrompt()) {
      base::DictValue confirm;
      confirm.Set("id", prompt->id);
      confirm.Set("site", prompt->site);
      confirm.Set("action", prompt->action);
      confirm.Set("element", prompt->element);
      confirm.Set("client", prompt->client);
      confirm.Set("tool", prompt->tool);
      confirm.Set("kind", prompt->kind);
      state.Set("mcpConfirmPrompt", std::move(confirm));
    }
  }
  // These missing integrations are deliberately explicit in the native state.
  base::DictValue capabilities;
  capabilities.Set("vpn", BUILDFLAG(IS_WIN));
  capabilities.Set("adblock", BUILDFLAG(IS_WIN));
  capabilities.Set("bookmarks", bookmark_model != nullptr);
  capabilities.Set("aruniSettingsPage", false);
  state.Set("chromiumPortCapabilities", std::move(capabilities));
  return state;
}

int AruniMessageHandler::IndexForId(const base::Value& id) const {
  if (!id.is_string() && !id.is_int()) return -1;
  const std::string key = id.is_int() ? base::NumberToString(id.GetInt()) : id.GetString();
  auto* model = browser_->GetTabStripModel();
  for (int i = 0; i < model->count(); ++i)
    if (Id(model->GetTabAtIndex(i)) == key) return i;
  return -1;
}
void AruniMessageHandler::Reply(const base::Value& id, bool success,
                                 base::Value result) {
  if (IsJavascriptAllowed())
    web_ui()->CallJavascriptFunctionUnsafe("aruniChromiumReply", id,
                                           base::Value(success), result);
}

void AruniMessageHandler::ReplyWithAddressSuggestions(
    const base::Value& id, const std::string& query) {
  const unsigned revision = ++search_revision_;
  FinishSearchSuggestions();
  constexpr size_t kMaxMatches = 8;
  base::ListValue matches;
  const auto text = base::TrimWhitespaceASCII(query, base::TRIM_ALL);
  if (text.empty() || text.size() > 4096) {
    Reply(id, true, base::Value(std::move(matches)));
    return;
  }
  const auto needle = base::i18n::ToLower(base::UTF8ToUTF16(text));
  const auto matches_text = [&](std::u16string_view title, const GURL& url) {
    return url.SchemeIsHTTPOrHTTPS() &&
           (base::i18n::ToLower(title).find(needle) != std::u16string::npos ||
            base::i18n::ToLower(base::UTF8ToUTF16(url.spec())).find(needle) !=
                std::u16string::npos);
  };
  auto* model = browser_->GetTabStripModel();
  for (int i = 0; i < model->count() && matches.size() < kMaxMatches; ++i) {
    auto* contents = model->GetWebContentsAt(i);
    const auto& url = contents->GetVisibleURL();
    if (matches_text(contents->GetTitle(), url)) {
      base::DictValue row;
      row.Set("source", "tab");
      const auto tab_id = Id(model->GetTabAtIndex(i));
      int numeric_id = 0;
      CHECK(base::StringToInt(tab_id, &numeric_id));
      row.Set("tabId", numeric_id);
      row.Set("title", base::UTF16ToUTF8(contents->GetTitle()));
      row.Set("url", url.spec());
      row.Set("favicon", TabFavicon(contents));
      matches.Append(std::move(row));
    }
  }
  auto* profile = browser_->GetProfile();
  const auto bookmarks = ReadBookmarks(BookmarkModelFor(profile));
  for (const auto& value : bookmarks) {
    if (matches.size() == kMaxMatches) break;
    const auto& bookmark = value.GetDict();
    const auto* url = bookmark.FindString("url");
    const auto* title = bookmark.FindString("title");
    if (url && title && matches_text(base::UTF8ToUTF16(*title), GURL(*url))) {
      auto row = bookmark.Clone();
      row.Set("source", "bookmark");
      matches.Append(std::move(row));
    }
  }
  const GURL fixed = url_formatter::FixupURL(std::string(text));
  if (matches.size() < kMaxMatches && LooksLikeWebAddress(text, fixed)) {
    base::DictValue row;
    row.Set("source", "website");
    row.Set("title", text);
    row.Set("url", fixed.spec());
    matches.Append(std::move(row));
  }
  auto* history_service = profile->IsOffTheRecord() ? nullptr :
      HistoryServiceFactory::GetForProfile(profile, ServiceAccessType::IMPLICIT_ACCESS);
  if (!history_service || matches.size() == kMaxMatches) {
    AddSearchSuggestions(id.Clone(), base::UTF8ToUTF16(text), std::move(matches), revision);
    return;
  }
  history::QueryOptions options;
  options.max_count = static_cast<int>(kMaxMatches - matches.size());
  history_service->QueryHistory(base::UTF8ToUTF16(text), options,
      base::BindOnce([](base::WeakPtr<AruniMessageHandler> self, base::Value id,
                        std::u16string query, unsigned revision,
                        base::ListValue matches, history::QueryResults results) {
        if (!self) return;
        for (const auto& item : results) {
          if (!item.url().SchemeIsHTTPOrHTTPS()) continue;
          base::DictValue row;
          row.Set("source", "history");
          row.Set("title", base::UTF16ToUTF8(item.title()));
          row.Set("url", item.url().spec());
          matches.Append(std::move(row));
        }
        self->AddSearchSuggestions(std::move(id), std::move(query),
                                   std::move(matches), revision);
      }, weak_factory_.GetWeakPtr(), id.Clone(), base::UTF8ToUTF16(text),
          revision, std::move(matches)), &history_queries_);
}

void AruniMessageHandler::AddSearchSuggestions(
    base::Value id, std::u16string query, base::ListValue matches, unsigned revision) {
  auto* profile = browser_->GetProfile();
  if (revision != search_revision_ || profile->IsOffTheRecord() ||
      query.size() < 2 || query.size() > 200) {
    Reply(id, true, base::Value(std::move(matches)));
    return;
  }
  const auto settings = Settings();
  const auto selected = NativeSearchEngine(*settings.FindString("searchEngine"));
  auto* service = TemplateURLServiceFactory::GetForProfile(profile);
  const auto* provider = service ? service->GetDefaultSearchProvider() : nullptr;
  if (!selected || !provider ||
      provider->GetEngineType(service->search_terms_data()) != *selected) {
    Reply(id, true, base::Value(std::move(matches)));
    return;
  }
  if (!search_suggestions_) {
    AutocompleteControllerConfig config;
    config.provider_types = static_cast<int>(AutocompleteProvider::Type::kSearch);
    search_suggestions_ = std::make_unique<AutocompleteController>(
        std::make_unique<ChromeAutocompleteProviderClient>(profile), config);
    search_suggestions_->AddObserver(this);
  }
  search_matches_ = std::move(matches);
  search_request_id_ = std::move(id);
  search_timeout_.Start(FROM_HERE, base::Milliseconds(1100), this,
                        &AruniMessageHandler::FinishSearchSuggestions);
  const ChromeAutocompleteSchemeClassifier classifier(profile);
  search_suggestions_->Start(AutocompleteInput(
      query, metrics::OmniboxEventProto::OTHER, classifier));
}

void AruniMessageHandler::OnResultChanged(AutocompleteController* controller, bool) {
  if (search_request_id_.is_none() || !controller->done()) return;
  size_t added = 0;
  for (const auto& match : controller->result()) {
    if (match.type != omnibox::AutocompleteMatchType::kSearchSuggest || match.contents.empty()) {
      continue;
    }
    const auto text = base::UTF16ToUTF8(match.contents);
    base::DictValue row;
    row.Set("source", "search");
    row.Set("title", text);
    row.Set("query", text);
    search_matches_.Append(std::move(row));
    if (++added == 5) break;
  }
  FinishSearchSuggestions();
}

void AruniMessageHandler::FinishSearchSuggestions() {
  search_timeout_.Stop();
  if (search_request_id_.is_none()) return;
  auto id = std::move(search_request_id_);
  search_request_id_ = base::Value();
  Reply(id, true, base::Value(std::move(search_matches_)));
}

void AruniMessageHandler::SyncSelectedSearchEngine() {
  auto* profile = browser_->GetProfile();
  if (profile->IsOffTheRecord()) return;
  auto* service = TemplateURLServiceFactory::GetForProfile(profile);
  if (!service || service->is_default_search_managed()) return;
  if (!service->loaded()) {
    search_engine_loaded_ = service->RegisterOnLoadedCallback(base::BindOnce(
        &AruniMessageHandler::SyncSelectedSearchEngine, weak_factory_.GetWeakPtr()));
    service->Load();
    return;
  }
  const auto settings = Settings();
  const auto selection = NativeSearchEngine(*settings.FindString("searchEngine"));
  if (!selection) return;
  const auto* current = service->GetDefaultSearchProvider();
  if (current && current->GetEngineType(service->search_terms_data()) == *selection) {
    return;
  }
  for (const auto& engine : service->GetTemplateURLs()) {
    if (engine->prepopulate_id() > 0 && service->CanMakeDefault(engine) &&
        engine->GetEngineType(service->search_terms_data()) == *selection) {
      service->SetUserSelectedDefaultSearchProvider(engine.get());
      return;
    }
  }
}

void AruniMessageHandler::Request(const base::ListValue& args) {
  // The existing Webium WebUIConfig restricts this controller to the shell.
  // Recheck the actual owning WebContents before accepting privileged commands.
  if (WebUIBrowserWindow::FromWebShellWebContents(web_ui()->GetWebContents()) == nullptr)
    return;
  if (args.size() != 3 || !args[0].is_string() || !args[1].is_string()) return;
  AllowJavascript();
  const auto& id = args[0];
  const auto& action = args[1].GetString();
  const auto& payload = args[2];
  auto* model = browser_->GetTabStripModel();
  auto* active = model->GetActiveWebContents();
  auto ok = [&](base::Value result = base::Value()) {
    Reply(id, true, std::move(result));
    ScheduleState();
  };
  auto fail = [&](const char* message) { Reply(id, false, base::Value(message)); };
  if (action == "browser.state.get") {
    ok(base::Value(Snapshot()));
#if BUILDFLAG(IS_WIN)
    // A live browser shell has initialized and answered its first state query.
    wchar_t event_name[256] = {};
    const DWORD length = ::GetEnvironmentVariableW(
        L"SANDER_UPDATE_READY", event_name, std::size(event_name));
    if (length && length < std::size(event_name)) {
      ::SetEnvironmentVariableW(L"SANDER_UPDATE_READY", nullptr);
      if (std::wstring_view(event_name).starts_with(
              L"Local\\SanderStripa.UpdateReady.Aruni.")) {
        if (HANDLE ready = ::OpenEventW(EVENT_MODIFY_STATE, FALSE, event_name)) {
          ::SetEvent(ready);
          ::CloseHandle(ready);
        }
      }
    }
#endif
    return;
  }
  if (action == "browser.features.consumeSettings") {
    auto* profile = browser_->GetProfile();
    const auto* request = profile->GetPrefs()->GetDict(kSettingsPref).FindDict("featuresSettingsRequest");
    const auto* token = request ? request->FindString("token") : nullptr;
    const auto* section = request ? request->FindString("section") : nullptr;
    if (!active || !token || !section || !payload.is_string() || payload.GetString() != *token ||
        request->FindInt("tab").value_or(-1) != sessions::SessionTabHelper::IdForTab(active).id() ||
        !active->GetLastCommittedURL().SchemeIs("chrome") ||
        active->GetLastCommittedURL().host() != "new-tab-page" ||
        active->GetLastCommittedURL().path() != "/aruni/features.html") {
      fail("Invalid features settings request");
      return;
    }
    const std::string destination = *section;
    {
      ScopedDictPrefUpdate update(profile->GetPrefs(), kSettingsPref);
      update->Remove("featuresSettingsRequest");
    }
    ok(base::Value(destination));
    return;
  }
  if (action.starts_with("onboarding.")) {
    auto* profile = browser_->GetProfile();
    if (!IsFirstRunPending(*profile)) {
      fail("First-run setup is unavailable in this profile");
      return;
    }
    auto* prefs = profile->GetPrefs();
    auto flow = FirstRunState(*profile);
    auto save = [&] {
      ScopedDictPrefUpdate update(prefs, kSettingsPref);
      update->Set("onboarding", flow.Clone());
    };
    auto* permissions = HostContentSettingsMapFactory::GetForProfile(profile);
    if (!permissions) {
      fail("Site preferences could not be loaded");
      return;
    }
    const auto* request = payload.GetIfDict();
    if (action == "onboarding.get") {
      save();
      base::DictValue policy;
      policy.Set("defaults", ReadPermissionDefaults(*permissions));
      policy.EnsureDict("blocking")->Set("enabled",
          ReadAdblockSettings(prefs).FindBool("enabled").value_or(false));
      base::DictValue result;
      result.Set("flow", std::move(flow));
      result.Set("policy", std::move(policy));
      result.Set("sources", base::ListValue());
      result.Set("activeProfileId", profile->GetPath().BaseName().AsUTF8Unsafe());
      ok(base::Value(std::move(result)));
      return;
    }
    if (action == "onboarding.progress") {
      const auto step = request ? request->FindInt("step") : std::nullopt;
      if (!step || *step < 1 || *step > 6) {
        fail("Invalid step in first-run setup");
        return;
      }
      flow.Set("step", *step);
      if (const auto* source = request->FindString("source"); source && source->size() <= 128)
        flow.Set("source", *source);
      for (const auto* key : {"passwords", "adblock", "askPermissions"}) {
        if (const auto value = request->FindBool(key)) flow.Set(key, *value);
      }
    } else if (action == "onboarding.privacy") {
      const auto choice = flow.FindBool("askPermissions").value_or(true)
                              ? CONTENT_SETTING_ASK : CONTENT_SETTING_BLOCK;
      for (const auto type : {ContentSettingsType::MEDIASTREAM_CAMERA,
                              ContentSettingsType::MEDIASTREAM_MIC,
                              ContentSettingsType::GEOLOCATION,
                              ContentSettingsType::NOTIFICATIONS}) {
        auto provider = HostContentSettingsMap::ProviderType::kDefaultProvider;
        const auto previous = permissions->GetDefaultContentSetting(type, &provider);
        if (previous != choice && provider != HostContentSettingsMap::ProviderType::kPrefProvider &&
            provider != HostContentSettingsMap::ProviderType::kDefaultProvider) {
          fail("A site permission is managed by policy");
          return;
        }
      }
      for (const auto type : {ContentSettingsType::MEDIASTREAM_CAMERA,
                              ContentSettingsType::MEDIASTREAM_MIC,
                              ContentSettingsType::GEOLOCATION,
                              ContentSettingsType::NOTIFICATIONS}) {
        if (permissions->GetDefaultContentSetting(type) != choice)
          permissions->SetDefaultContentSetting(type, choice);
      }
      {
        ScopedDictPrefUpdate update(prefs, kSettingsPref);
        update->EnsureDict("adblock")->Set("enabled", flow.FindBool("adblock").value_or(false));
      }
      flow.Set("privacyApplied", true);
    } else if (action == "onboarding.vpn") {
#if BUILDFLAG(IS_WIN)
      base::OnceCallback<void(base::DictValue)> callback = base::BindOnce(
          [](base::WeakPtr<AruniMessageHandler> self, base::Value id, base::DictValue result) {
            if (!self) return;
            auto* profile = self->browser_->GetProfile();
            if (result.FindBool("ok").value_or(false) && IsFirstRunPending(*profile)) {
              auto flow = FirstRunState(*profile);
              flow.Set("vpnAdded", true);
              ScopedDictPrefUpdate update(profile->GetPrefs(), kSettingsPref);
              update->Set("onboarding", std::move(flow));
            }
            self->Reply(id, true, base::Value(std::move(result)));
          }, weak_factory_.GetWeakPtr(), id.Clone());
      aruni::HandleVpnRequest(profile, action, payload, callback);
      return;
#endif
    } else if (action == "onboarding.default") {
#if BUILDFLAG(IS_WIN)
      const bool opened = base::win::LaunchSettingsDefaultApps(L"AruniChromium", true) ||
                          base::win::LaunchDefaultAppsSettingsModernDialog(L"https");
      base::DictValue result;
      result.Set("ok", opened);
      if (opened) {
        result.Set("message",
            "Выберите Aruni Preview в стандартных приложениях Windows и назначьте его для HTTP и HTTPS.");
      }
      ok(base::Value(std::move(result)));
      return;
#endif
    } else if (action == "onboarding.finish") {
      flow.Set("status", request && request->FindBool("skip").value_or(false)
                             ? "skipped" : "completed");
    } else {
      fail("This first-run operation is unavailable");
      return;
    }
    const bool show_features = action == "onboarding.finish" && request &&
        !request->FindBool("skip").value_or(false) &&
        request->FindBool("showFeatures").value_or(false) &&
        flow.FindInt("step").value_or(0) == 6;
    save();
    ok(base::Value(std::move(flow)));
    if (show_features) {
      NavigateParams params(browser_, GURL("chrome://new-tab-page/aruni/features.html"),
                            ui::PAGE_TRANSITION_LINK);
      params.disposition = WindowOpenDisposition::kNewForegroundTab;
      Navigate(&params);
    }
    return;
  }
#if BUILDFLAG(IS_WIN)
  if (action == "browser.video.settings") {
    HandleVideoSettings(id.Clone(), payload.Clone());
    return;
  }
#endif
  if (action == "browser.import.progress") {
    int completed = 0;
    for (const auto& [key, flag] : kImportCategories) {
      if (import_completed_ & flag) ++completed;
    }
    base::DictValue progress;
    progress.Set("completedCategories", completed);
    progress.Set("running", import_running_);
    progress.Set("categories", import_report_.Clone());
    ok(base::Value(std::move(progress)));
    return;
  }
  if (action == "browser.import.file" || action == "browser.import.portable") {
    const auto* request = payload.GetIfDict();
    const auto* kind = request ? request->FindString("kind") : nullptr;
    const bool portable = action == "browser.import.portable";
    if ((!portable && (!kind || (*kind != "bookmarks" && *kind != "passwords" && *kind != "tabs"))) ||
        file_dialog_ ||
        browser_->GetProfile()->IsOffTheRecord()) {
      fail("This import file selection is unavailable");
      return;
    }
    if (const auto test_root = ImportTestRoot(); test_root && !portable) {
      if (const auto* path = request->FindString("path")) {
        const auto file = base::FilePath::FromUTF8Unsafe(*path);
        if (!test_root->IsParent(file) || !base::PathExists(file)) {
          fail("Test files must be inside ARUNI_IMPORT_TEST_ROOT");
          return;
        }
        ok(base::Value(RegisterImportFile(*kind, file)));
        return;
      }
    }
    auto* contents = web_ui()->GetWebContents();
    file_dialog_ = ui::SelectFileDialog::Create(
        this, std::make_unique<ChromeSelectFilePolicy>(contents));
    if (!file_dialog_) {
      fail("Could not open the import file dialog");
      return;
    }
    file_dialog_request_ = id.Clone();
    picking_import_file_kind_ = portable ? "portable" : *kind;
    const bool en = *Settings().FindString("language") == "en";
    if (portable) {
      file_dialog_->SelectFile(ui::SelectFileDialog::SELECT_FOLDER,
          en ? u"Select a browser profile folder" : u"Выберите папку профиля браузера",
          {}, nullptr, 0, {}, contents->GetTopLevelNativeWindow());
      return;
    }
    ui::SelectFileDialog::FileTypeInfo details;
    details.allowed_paths = ui::SelectFileDialog::FileTypeInfo::NATIVE_PATH;
    const bool passwords = *kind == "passwords";
    details.extensions = passwords ? password_manager::PasswordImporter::GetSupportedFileExtensions()
        : decltype(details.extensions){{FILE_PATH_LITERAL("html"), FILE_PATH_LITERAL("htm")}};
    file_dialog_->SelectFile(ui::SelectFileDialog::SELECT_OPEN_FILE,
        passwords ? (en ? u"Import passwords" : u"Импорт паролей")
                  : *kind == "tabs" ? (en ? u"Import open tabs" : u"Импорт вкладок")
                                    : (en ? u"Import bookmarks" : u"Импорт закладок"),
        {}, &details, 1, {},
        contents->GetTopLevelNativeWindow());
    return;
  }
  if (action == "browser.import.cancel") {
    if (!import_request_.is_none()) {
      import_cancelled_ = true;
      if (import_host_) import_host_->Cancel();
      else {
        import_tabs_parser_.Reset();
        password_importer_.reset();
        import_password_delegate_.reset();
        ImportEnded();
      }
    }
    ok();
    return;
  }
  if (action == "browser.import.createProfile") {
    const auto* request = payload.GetIfDict();
    const auto* input = request ? request->FindString("name") : nullptr;
    const auto name = input ? base::TrimWhitespaceASCII(*input, base::TRIM_ALL)
                            : std::string_view();
    auto* manager = g_browser_process->profile_manager();
    if (!manager || browser_->GetProfile()->IsOffTheRecord() ||
        !profiles::IsMultipleProfilesEnabled() || name.empty() || name.size() > 160) {
      fail("Enter a valid name for the import destination profile");
      return;
    }
    ProfileManager::CreateMultiProfileAsync(
        base::UTF8ToUTF16(name),
        manager->GetProfileAttributesStorage().ChooseAvatarIconIndexForNewProfile(),
        /*is_hidden=*/false,
        base::BindOnce([](base::WeakPtr<AruniMessageHandler> self, base::Value request_id,
                          std::string name, Profile* profile) {
          if (!self) return;
          if (!profile) {
            self->Reply(request_id, false, base::Value("Profile could not be created"));
            return;
          }
          base::DictValue result;
          result.Set("id", profile->GetPath().BaseName().AsUTF8Unsafe());
          result.Set("name", std::move(name));
          self->Reply(request_id, true, base::Value(std::move(result)));
        }, weak_factory_.GetWeakPtr(), id.Clone(), std::string(name)));
    return;
  }
  if (action == "browser.import.catalog" || action == "browser.import.capabilities" ||
      action == "browser.import.run") {
    if (browser_->GetProfile()->IsOffTheRecord()) {
      fail("Import browser data in a regular window");
      return;
    }
    if (action == "browser.import.catalog") {
      if (import_catalog_loading_) {
        fail("Browser profile discovery is already running");
        return;
      }
      import_catalog_loading_ = true;
      ++import_catalog_generation_;
      import_sources_ = std::make_unique<ImporterList>();
      import_sources_->DetectSourceProfiles(g_browser_process->GetApplicationLocale(),
          /*include_interactive_profiles=*/false,
          base::BindOnce([](base::WeakPtr<AruniMessageHandler> self, base::Value request_id) {
            if (!self) return;
            base::ListValue catalog;
            std::vector<base::FilePath> firefox_paths;
            for (size_t i = 0; i < self->import_sources_->count(); ++i) {
              const auto& source = self->import_sources_->GetSourceProfileAt(i);
              if (ImportTestRoot()) continue;
#if BUILDFLAG(IS_WIN)
              // Internet Explorer is a Chromium leftover this browser never listed.
              if (source.importer_type == user_data_importer::TYPE_IE) continue;
#endif
              if (source.importer_type == user_data_importer::TYPE_FIREFOX)
                firefox_paths.push_back(source.source_path);
              base::DictValue profile;
              profile.Set("id", base::StrCat({
                  base::NumberToString(self->import_catalog_generation_), ":",
                  base::NumberToString(i)}));
              profile.Set("name", source.profile.empty() ? source.importer_name : source.profile);
              base::ListValue profiles;
              profiles.Append(std::move(profile));
              base::DictValue browser;
              browser.Set("browser", source.importer_name);
              browser.Set("profiles", std::move(profiles));
              catalog.Append(std::move(browser));
            }
            using Discovery = std::pair<std::vector<user_data_importer::SourceProfile>,
                                        std::set<base::FilePath>>;
            base::ThreadPool::PostTaskAndReplyWithResult(
                FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
                base::BindOnce([](std::vector<base::FilePath> firefox_paths) {
                  Discovery result{DiscoverChromiumProfiles(), {}};
                  for (const auto& path : firefox_paths) {
                    if (!LatestFirefoxSession(path).empty()) result.second.insert(path);
                  }
                  return result;
                }, std::move(firefox_paths)),
                base::BindOnce([](base::WeakPtr<AruniMessageHandler> self, base::Value id,
                                  base::ListValue catalog, Discovery discovered) {
                  if (!self) return;
                  self->import_catalog_loading_ = false;
                  // Keep a profile's token across catalog refreshes, so a second
                  // page (onboarding and Settings) does not invalidate the first.
                  auto previous = std::move(self->import_chromium_profiles_);
                  self->import_chromium_profiles_.clear();
                  self->import_firefox_sessions_ = std::move(discovered.second);
                  // Aruni keeps Chromium's default data folder, so its own profiles
                  // are found under "Chromium"; show them under the Aruni name.
                  auto* profiles_manager = g_browser_process->profile_manager();
                  const base::FilePath own_root =
                      profiles_manager ? profiles_manager->user_data_dir() : base::FilePath();
                  for (auto& source : discovered.first) {
                    if (!own_root.empty() &&
                        (base::FilePath::CompareEqualIgnoreCase(source.source_path.value(),
                                                                own_root.value()) ||
                         base::FilePath::CompareEqualIgnoreCase(
                             source.source_path.DirName().value(), own_root.value()))) {
                      source.importer_name = u"Aruni";
                    }
                    const auto known = std::ranges::find_if(previous, [&](const auto& entry) {
                      return entry.second.source_path == source.source_path;
                    });
                    const std::string token = known != previous.end() ? known->first :
                        "chromium:" + base::NumberToString(self->import_catalog_generation_) +
                        ":" + base::NumberToString(self->import_chromium_profiles_.size());
                    base::DictValue profile;
                    profile.Set("id", token);
                    profile.Set("name", source.profile);
                    base::ListValue profiles;
                    profiles.Append(std::move(profile));
                    base::DictValue browser;
                    browser.Set("browser", source.importer_name);
                    browser.Set("profiles", std::move(profiles));
                    self->import_chromium_profiles_.emplace(token, std::move(source));
                    catalog.Append(std::move(browser));
                  }
                  self->Reply(id, true, base::Value(std::move(catalog)));
                }, self, std::move(request_id), std::move(catalog)));
          }, weak_factory_.GetWeakPtr(), id.Clone()));
      return;
    }
    const auto* request = payload.GetIfDict();
    const auto* source = request ? request->FindString("source") : nullptr;
    const std::string prefix = base::NumberToString(import_catalog_generation_) + ":";
    size_t index = 0;
    user_data_importer::SourceProfile source_profile;
    const auto selected_file = source ? import_files_.find(*source) : import_files_.end();
    const auto portable = source ? import_portable_profiles_.find(*source) : import_portable_profiles_.end();
    const auto chromium = source ? import_chromium_profiles_.find(*source) : import_chromium_profiles_.end();
    const bool csv_file = selected_file != import_files_.end() && source->starts_with("passwords:");
    const bool tabs_file = selected_file != import_files_.end() && source->starts_with("tabs:");
    if (!import_catalog_loading_ && chromium != import_chromium_profiles_.end()) {
      source_profile = chromium->second;
    } else if (portable != import_portable_profiles_.end()) {
      source_profile = portable->second;
    } else if (selected_file != import_files_.end()) {
      source_profile.importer_type = (csv_file || tabs_file) ? user_data_importer::TYPE_UNKNOWN
                                                            : user_data_importer::TYPE_BOOKMARKS_FILE;
      source_profile.services_supported = csv_file ? user_data_importer::PASSWORDS
          : tabs_file ? kImportOpenTabs : user_data_importer::FAVORITES;
      source_profile.source_path = selected_file->second;
    } else if (import_sources_ && !import_catalog_loading_ && source && source->starts_with(prefix) &&
               base::StringToSizeT(std::string_view(*source).substr(prefix.size()), &index) &&
               index < import_sources_->count()) {
      source_profile = import_sources_->GetSourceProfileAt(index);
#if BUILDFLAG(IS_WIN)
      if (source_profile.importer_type == user_data_importer::TYPE_IE) {
        fail("Select a browser profile from the current catalog");
        return;
      }
#endif
      if (import_firefox_sessions_.contains(source_profile.source_path))
        source_profile.services_supported |= kImportOpenTabs;
    } else {
      fail("Select a browser profile from the current catalog");
      return;
    }
    const auto flags = source_profile.services_supported;
    if (action == "browser.import.run") {
      const auto* target_id = request->FindString("target");
      base::FilePath target_path;
      if (target_id) {
        for (const auto* entry : VisibleProfiles()) {
          if (!entry->IsOmitted() && entry->GetPath().BaseName().AsUTF8Unsafe() == *target_id) {
            target_path = entry->GetPath();
            break;
          }
        }
      }
      auto* manager = g_browser_process->profile_manager();
      if (!import_request_.is_none() || target_path.empty() || !manager) {
        fail("Import is busy or the destination profile is unavailable");
        return;
      }
      uint16_t selected = 0;
      for (const auto& [name, flag] : kImportCategories) {
        if (request->FindBool(name).value_or(false)) selected |= flag;
      }
      // A password CSV can ride along with a source that cannot provide passwords.
      base::FilePath csv_attachment;
      if (const auto* attachment = request->FindString("passwordsFile")) {
        const auto file = import_files_.find(*attachment);
        if (file == import_files_.end() || !attachment->starts_with("passwords:") ||
            (flags & user_data_importer::PASSWORDS) || csv_file || tabs_file) {
          fail("The attached password file is unavailable");
          return;
        }
        csv_attachment = file->second;
      }
      if ((!selected && csv_attachment.empty()) || (selected & flags) != selected ||
          (((selected & user_data_importer::PASSWORDS) || !csv_attachment.empty()) &&
           !request->FindBool("consent").value_or(false))) {
        fail("Select supported data and confirm any password import");
        return;
      }
      if (!csv_attachment.empty()) selected |= user_data_importer::PASSWORDS;
      import_request_ = id.Clone();
      import_selected_ = selected;
      import_completed_ = 0;
      import_cancelled_ = false;
      import_report_.clear();
      import_running_.clear();
      import_pending_writes_ = 0;
      import_phase_done_ = false;
      import_csv_attachment_ = csv_attachment;
      import_target_.reset();
      manager->LoadProfileByPath(target_path, /*incognito=*/false,
          base::BindOnce([](base::WeakPtr<AruniMessageHandler> self, base::Value request_id,
                            user_data_importer::SourceProfile source, bool csv_file, bool tabs_file,
                            Profile* target) {
            if (!self || self->import_request_ != request_id) return;
            auto* window = WebUIBrowserWindow::FromBrowser(self->browser_);
            if (target && !target->IsOffTheRecord() && window) {
              self->import_target_keep_alive_ = ScopedProfileKeepAlive::TryAcquire(
                  target, ProfileKeepAliveOrigin::kWaitingForBookmarksImportOnFirstRun);
            }
            if (!self->import_target_keep_alive_) {
              self->import_request_ = base::Value();
              self->Reply(request_id, false, base::Value("Destination profile could not be loaded"));
              return;
            }
            self->import_target_ = target->GetWeakPtr();
            if (csv_file) {
              self->ImportPasswordFile(source.source_path, target);
              return;
            }
            if (tabs_file) {
              self->ImportTabsFile(source.source_path, target);
              return;
            }
            if (source.importer_type == user_data_importer::TYPE_UNKNOWN) {
              self->ImportChromiumProfile(source.source_path, target);
              return;
            }
            if (source.importer_type == user_data_importer::TYPE_FIREFOX &&
                (self->import_selected_ & kImportOpenTabs)) {
              self->pending_firefox_session_ = source.source_path;
              self->pending_firefox_target_ = target->GetWeakPtr();
            }
            const uint16_t native_items =
                self->import_selected_ & source.services_supported & ~kImportOpenTabs;
            if (!native_items) {
              self->ImportEnded();
              return;
            }
            self->import_host_ = new ExternalProcessImporterHost();
            self->import_host_->set_observer(self.get());
            self->import_host_->set_parent_window(window->GetNativeWindow());
            self->import_host_->StartImportSettings(source, target, native_items,
                new AruniProfileWriter(target, self));
          }, weak_factory_.GetWeakPtr(), id.Clone(), source_profile, csv_file, tabs_file));
      return;
    }
    if (source_profile.importer_type == user_data_importer::TYPE_UNKNOWN &&
        selected_file == import_files_.end()) {
      base::ThreadPool::PostTaskAndReplyWithResult(
          FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
          base::BindOnce(&ChromiumCapabilities, source_profile.source_path),
          base::BindOnce([](base::WeakPtr<AruniMessageHandler> self, base::Value request_id,
                            ChromiumCapabilityData data) {
            if (!self) return;
            if (data.session) {
              const auto tabs = ChromiumSessionTabsFromCommands(*data.session);
              base::DictValue entry;
              if (!tabs) {
                entry.Set("status", "blocked");
                entry.Set("reason", "unreadable");
              } else {
                entry.Set("status", tabs->empty() ? "not_found" : "available");
                entry.Set("count", static_cast<int>(tabs->size()));
              }
              data.capabilities.Set("tabs", std::move(entry));
            }
            self->Reply(request_id, true, base::Value(std::move(data.capabilities)));
          }, weak_factory_.GetWeakPtr(), id.Clone()));
      return;
    }
    base::DictValue capabilities;
    for (const auto& [key, item] : kImportCategories) {
      base::DictValue entry;
      entry.Set("status", (flags & item) ? "available" : "unsupported");
      capabilities.Set(key, std::move(entry));
    }
    ok(base::Value(std::move(capabilities)));
    return;
  }
  if (action == "browser.passwords.get" || action == "browser.passwords.reveal" ||
      action == "browser.passwords.copy" || action == "browser.passwords.add" ||
      action == "browser.passwords.remove") {
    auto* profile = browser_->GetProfile();
    if (profile->IsOffTheRecord()) {
      fail("Manage passwords in a regular browser window");
      return;
    }
    // The factory only keeps a weak reference: without an owner the delegate is
    // destroyed before its first credential load and the request never replies.
    if (!passwords_delegate_) {
      passwords_delegate_ = extensions::PasswordsPrivateDelegateFactory::GetForBrowserContext(
          profile, /*create=*/true);
    }
    auto delegate = passwords_delegate_;
    if (!delegate) {
      fail("Password manager unavailable");
      return;
    }
    if (action == "browser.passwords.get" || action == "browser.passwords.add" ||
        action == "browser.passwords.remove") {
      delegate->GetSavedPasswordsList(base::BindOnce(
          [](base::WeakPtr<AruniMessageHandler> self, base::Value request_id,
             std::string action, base::Value payload,
             const extensions::PasswordsPrivateDelegate::UiEntries& entries) {
            if (!self) return;
            auto password_origin = [](const auto& entry) {
              if (entry.is_passkey || entry.federation_text ||
                  entry.affiliated_domains.empty()) return std::string();
              const GURL url(entry.affiliated_domains.front().url);
              return url.is_valid() && url.SchemeIsHTTPOrHTTPS() ?
                  url::Origin::Create(url).Serialize() : std::string();
            };
            if (action == "browser.passwords.remove") {
              const auto id = payload.GetIfInt();
              const auto entry = id ? std::ranges::find(entries, *id,
                  &extensions::api::passwords_private::PasswordUiEntry::id) : entries.end();
              if (entry == entries.end() || password_origin(*entry).empty()) {
                self->Reply(request_id, false, base::Value("Password entry no longer exists"));
                return;
              }
              auto delegate = extensions::PasswordsPrivateDelegateFactory::GetForBrowserContext(
                  self->browser_->GetProfile(), /*create=*/false);
              const int removed_id = entry->id;
              const auto stores = entry->stored_in;
              delegate->RemoveCredential(removed_id, stores);
              self->Reply(request_id, true, base::Value());
              return;
            }
            if (action == "browser.passwords.add") {
              const auto* request = payload.GetIfDict();
              const auto* origin_string = request ? request->FindString("origin") : nullptr;
              const auto* username = request ? request->FindString("username") : nullptr;
              const auto* password = request ? request->FindString("password") : nullptr;
              const GURL origin(origin_string ? *origin_string : "");
              if (!origin.is_valid() || !origin.SchemeIsHTTPOrHTTPS() ||
                  url::Origin::Create(origin).Serialize() != *origin_string ||
                  !username || username->size() > 4096 ||
                  !password || password->empty() || password->size() > 16384) {
                self->Reply(request_id, false, base::Value("Invalid password entry"));
                return;
              }
              auto delegate = extensions::PasswordsPrivateDelegateFactory::GetForBrowserContext(
                  self->browser_->GetProfile(), /*create=*/false);
              const auto entry = std::ranges::find_if(entries, [&](const auto& row) {
                return row.username == *username && password_origin(row) == *origin_string;
              });
              const auto expected = request->FindInt("expectedId");
              if ((entry == entries.end() && expected) ||
                  (entry != entries.end() && expected != entry->id)) {
                self->Reply(request_id, false, base::Value("Password list changed. Reopen the manager."));
                return;
              }
              bool saved = false;
              if (entry == entries.end()) {
                saved = delegate->AddPassword(*origin_string, base::UTF8ToUTF16(*username),
                    base::UTF8ToUTF16(*password), {}, /*use_account_store=*/false);
              } else {
                extensions::api::passwords_private::PasswordUiEntry update;
                update.id = entry->id;
                update.username = *username;
                update.password = *password;
                saved = delegate->ChangeCredential(update);
              }
              self->Reply(request_id, saved, saved ? base::Value() :
                  base::Value("Password entry could not be saved"));
              return;
            }
            base::ListValue rows;
            for (const auto& entry : entries) {
              auto origin = password_origin(entry);
              if (origin.empty()) continue;
              base::DictValue row;
              row.Set("id", entry.id);
              row.Set("origin", std::move(origin));
              row.Set("username", entry.username);
              rows.Append(std::move(row));
            }
            self->Reply(request_id, true, base::Value(std::move(rows)));
          }, weak_factory_.GetWeakPtr(), id.Clone(), action, payload.Clone()));
      return;
    }
    const bool copy = action == "browser.passwords.copy";
    const auto* request = copy ? payload.GetIfDict() : nullptr;
    const auto* field = request ? request->FindString("field") : nullptr;
    const auto credential_id = request ? request->FindInt("id") : payload.GetIfInt();
    if (!credential_id || (copy && (!field || *field != "password"))) {
      fail("Invalid password request");
      return;
    }
    using Reason = extensions::api::passwords_private::PlaintextReason;
    delegate->RequestPlaintextPassword(*credential_id, copy ? Reason::kCopy : Reason::kView,
        base::BindOnce(
            [](base::WeakPtr<AruniMessageHandler> self, base::Value request_id,
               bool copy, std::optional<std::u16string> password) {
              if (!self) return;
              if (!password) {
                self->Reply(request_id, false, base::Value("Password access was declined or unavailable"));
                return;
              }
              if (copy) {
                constexpr auto buffer = ui::ClipboardBuffer::kCopyPaste;
                const auto token = ui::Clipboard::GetForCurrentThread()->GetSequenceNumber(buffer);
                base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
                    FROM_HERE, base::BindOnce([](ui::ClipboardSequenceNumberToken token) {
                      constexpr auto buffer = ui::ClipboardBuffer::kCopyPaste;
                      auto* clipboard = ui::Clipboard::GetForCurrentThread();
                      if (clipboard->GetSequenceNumber(buffer) == token) clipboard->Clear(buffer);
                    }, token), base::Seconds(30));
              }
              self->Reply(request_id, true, copy ? base::Value() :
                  base::Value(base::UTF16ToUTF8(*password)));
            }, weak_factory_.GetWeakPtr(), id.Clone(), copy));
    return;
  }
  if (action == "browser.update.check") {
    base::DictValue update;
    update.Set("aruni", kAruniVersion);
    update.Set("recommended", kAruniVersion);
    update.Set("chromium", version_info::GetVersionNumber());
    update.Set("available", false);
    update.Set("security", false);
    ok(base::Value(std::move(update)));
    return;
  }
  if (action == "browser.suggestions" && payload.is_string()) {
    ReplyWithAddressSuggestions(id, payload.GetString());
    return;
  }
  if (action == "browser.downloads.action") {
    const auto* request = payload.GetIfDict();
    const auto* guid = request ? request->FindString("id") : nullptr;
    const auto* operation = request ? request->FindString("operation") : nullptr;
    auto* manager = downloads_->GetManager();
    auto* item = manager && guid && guid->size() == 36
                     ? manager->GetDownloadByGuid(*guid)
                     : nullptr;
    if (!item || !operation) {
      fail("Download is unavailable");
      return;
    }
    const auto state = item->GetState();
    const bool safe = !item->IsDangerous() && !item->IsInsecure();
    if (*operation == "cancel" && state == download::DownloadItem::IN_PROGRESS) {
      item->Cancel(true);
    } else if (*operation == "pause" && state == download::DownloadItem::IN_PROGRESS &&
               !item->IsPaused() && safe) {
      item->Pause();
    } else if (*operation == "resume" && item->CanResume() && safe) {
      item->Resume(true);
    } else if ((*operation == "open" || *operation == "show") && safe &&
               state == download::DownloadItem::COMPLETE &&
               !item->GetFileExternallyRemoved() && item->CanOpenDownload()) {
      if (*operation == "open") {
        item->OpenDownload();
      } else {
        item->ShowDownloadInShell();
      }
    } else {
      fail("Download action is unavailable");
      return;
    }
    Reply(id, true, base::Value(ReadDownloads(manager)));
    return;
  }
  if (action == "browser.downloads.get") {
    Reply(id, true, base::Value(ReadDownloads(downloads_->GetManager())));
    return;
  }
#if BUILDFLAG(IS_WIN)
  if (action.starts_with("vpn.")) {
    auto callback = base::BindOnce(
        [](base::WeakPtr<AruniMessageHandler> self, base::Value id,
           std::string action, base::DictValue result) {
          if (!self || !self->IsJavascriptAllowed()) {
            return;
          }
          if (action.starts_with("vpn.settings.") &&
              result.FindBool("ok") == false) {
            const auto* error = result.FindString("error");
            self->Reply(id, false, base::Value(error ? *error : "VPN settings unavailable"));
            return;
          }
          if (result.FindString("state")) {
            self->web_ui()->CallJavascriptFunctionUnsafe(
                "__aruniEmit", base::Value("vpnState"), base::Value(result.Clone()));
          }
          self->Reply(id, true, base::Value(std::move(result)));
        }, weak_factory_.GetWeakPtr(), id.Clone(), action);
    if (aruni::HandleVpnRequest(browser_->GetProfile(), action, payload, callback)) {
      return;
    }
  }
  if (action == "window.beginDrag") {
    auto* window = WebUIBrowserWindow::FromBrowser(browser_);
    HWND owner = window ? views::HWNDForNativeWindow(window->GetNativeWindow()) : nullptr;
    POINT cursor{};
    if (!owner || !payload.is_int() || !::GetCursorPos(&cursor) ||
        (::GetAsyncKeyState(VK_LBUTTON) & 0x8000) == 0) {
      ok();
      return;
    }
    ::ReleaseCapture();
    // Aruni: a synthetic WM_NCLBUTTONDOWN is routed by views into the WebUI
    // contents (which consume it), so ask DefWindowProc directly for the
    // native move loop (SC_MOVE | HTCAPTION == SC_DRAGMOVE) or maximize toggle.
    const WPARAM command =
        payload.GetInt() == 2 ? (::IsZoomed(owner) ? SC_RESTORE : SC_MAXIMIZE)
                              : (SC_MOVE | HTCAPTION);
    if (!::PostMessage(owner, WM_SYSCOMMAND, command, MAKELPARAM(cursor.x, cursor.y))) {
      fail("Could not start window drag");
      return;
    }
    ok();
    return;
  }
  if (action == "browser.pageMenu" || action == "browser.shareMenu") {
    if (!active) {
      fail("No active page");
      return;
    }
    const GURL page = active->GetLastCommittedURL();
    int command = 1;
    auto* page_view = active->GetRenderWidgetHostView();
    const auto selection = page_view ? page_view->GetSelectedText() : std::u16string();
    const auto settings = Settings();
    auto* profile = browser_->GetProfile();
    const auto adblock = ReadAdblockSettings(profile->GetPrefs());
    const bool blocking = adblock.FindDict("sites")->FindBool(page.host())
        .value_or(adblock.FindBool("enabled").value_or(false));
    if (action == "browser.pageMenu") {
      auto* window = WebUIBrowserWindow::FromBrowser(browser_);
      HWND owner = window ? views::HWNDForNativeWindow(window->GetNativeWindow()) : nullptr;
      POINT point{};
      if (!owner || !::GetCursorPos(&point)) {
        fail("Browser menu window unavailable");
        return;
      }
      const bool en = *settings.FindString("language") == "en";
      aruni::MenuModel entries = {
          {1, en ? L"Copy address" : L"Копировать адрес"},
          {3, en ? L"Find in page" : L"Найти на странице", L"Ctrl+F"}};
      if (page.SchemeIsHTTPOrHTTPS()) {
        entries.push_back({5, en ? L"Create QR code" : L"Создать QR-код"});
        if (!selection.empty() && selection.size() <= 4096) {
          entries.push_back({6, en ? L"Create QR code from selection"
                                   : L"Создать QR-код из выделенного текста"});
        }
      }
      if (page.SchemeIsHTTPOrHTTPS() && !profile->IsOffTheRecord()) {
        entries.push_back({4, blocking
            ? (en ? L"Disable ad blocking on this site" : L"Отключить блокировку рекламы на этом сайте")
            : (en ? L"Enable ad blocking on this site" : L"Включить блокировку рекламы на этом сайте")});
      }
      const auto* theme = settings.FindString("theme");
      const bool system_dark =
          ui::NativeTheme::GetInstanceForNativeUi()->preferred_color_scheme() ==
          ui::NativeTheme::PreferredColorScheme::kDark;
      auto weak = weak_factory_.GetWeakPtr();
      command = aruni::ShowAruniMenu(owner, point, std::move(entries),
          {theme && (*theme == "dark" || (*theme == "system" && system_dark))});
      if (!weak) return;
    }
    if (command == 1) {
      ui::ScopedClipboardWriter(ui::ClipboardBuffer::kCopyPaste)
          .WriteText(base::UTF8ToUTF16(page.spec()));
    } else if (command == 3) {
      web_ui()->CallJavascriptFunctionUnsafe("__aruniEmit", base::Value("requestFind"));
    } else if (command == 5 || command == 6) {
      base::DictValue qr;
      qr.Set("text", command == 6 ? base::UTF16ToUTF8(selection) : page.spec());
      web_ui()->CallJavascriptFunctionUnsafe(
          "__aruniEmit", base::Value("qrRequest"), base::Value(std::move(qr)));
    } else if (command == 4) {
      auto* current = model->GetActiveWebContents();
      if (current == active && current->GetLastCommittedURL() == page) {
        {
          ScopedDictPrefUpdate update(profile->GetPrefs(), kSettingsPref);
          update->EnsureDict("adblock")->EnsureDict("sites")->Set(page.host(), !blocking);
        }
        current->GetController().Reload(content::ReloadType::NORMAL, true);
      }
    }
    ok();
    return;
  }
  if (action == "browser.menu.show") {
    auto* window = WebUIBrowserWindow::FromBrowser(browser_);
    const auto* menu = payload.GetIfDict();
    const auto* items = menu ? menu->FindList("items") : nullptr;
    size_t count = 0;
    aruni::MenuModel native_menu;
    if (!window || !items || !ParseAruniMenu(*items, 0, count, native_menu)) {
      fail("Invalid browser menu");
      return;
    }
    HWND owner = views::HWNDForNativeWindow(window->GetNativeWindow());
    const auto x = menu->FindInt("x");
    const auto y = menu->FindInt("y");
    if (!owner || !x || !y || *x < 0 || *x > 32767 || *y < 0 || *y > 32767) {
      fail("Invalid browser menu position");
      return;
    }
    const UINT dpi = ::GetDpiForWindow(owner);
    POINT anchor{::MulDiv(*x, dpi, 96), ::MulDiv(*y, dpi, 96)};
    if (!::ClientToScreen(owner, &anchor)) {
      fail("Browser menu window unavailable");
      return;
    }
    const auto settings = Settings();
    const auto* theme = settings.FindString("theme");
    const bool system_dark =
        ui::NativeTheme::GetInstanceForNativeUi()->preferred_color_scheme() ==
        ui::NativeTheme::PreferredColorScheme::kDark;
    const bool dark = theme && (*theme == "dark" || (*theme == "system" && system_dark));
    auto weak = weak_factory_.GetWeakPtr();
    auto menu_id = id.Clone();
    const int command = aruni::ShowAruniMenu(owner, anchor, std::move(native_menu), {dark});
    if (weak) {
      weak->Reply(menu_id, true, base::Value(command));
    }
    return;
  }
  if (action == "browser.components.manage") {
    const auto* options = payload.GetIfDict();
    const auto* component = options ? options->FindString("component") : nullptr;
    const auto* operation = options ? options->FindString("operation") : nullptr;
    const auto* version = options ? options->FindString("version") : nullptr;
    if (!component || (*component != "xray" && *component != "tsudoku") ||
        !operation || (*operation != "status" && *operation != "list" &&
                       *operation != "install" && *operation != "rollback") ||
        (version && version->size() > 80)) {
      fail("Invalid VPN component operation");
      return;
    }
    base::DictValue request;
    request.Set("action", "components");
    request.Set("component", *component);
    request.Set("name", *operation);
    request.Set("version", version ? *version : "");
    request.Set("check", options->FindBool("check").value_or(false));
    request.Set("proxy", options->FindBool("proxy").value_or(false));
    // ~VpnHost waits (up to 2s) for the helper to exit, which needs
    // WithBaseSyncPrimitives on ThreadPool (DCHECK crash otherwise).
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE,
        {base::MayBlock(), base::WithBaseSyncPrimitives(),
         base::TaskPriority::USER_VISIBLE},
        base::BindOnce([](base::DictValue request) {
          return aruni::VpnHost(/*component_mode=*/true).Exchange(request);
        }, std::move(request)),
        base::BindOnce([](base::WeakPtr<AruniMessageHandler> self,
                          base::Value id, base::DictValue result) {
          if (self) {
            self->Reply(id, true, base::Value(std::move(result)));
          }
        }, weak_factory_.GetWeakPtr(), id.Clone()));
    return;
  }
#endif
  if (action == "browser.settings.get") { ok(base::Value(Settings())); return; }
  if (action == "settings.mcp.get") {
    ok(base::Value(aruni::McpSettingsSnapshot()));
    return;
  }
  if (action == "settings.mcp.setEnabled") {
    if (!payload.is_bool()) { fail("MCP enabled must be a boolean"); return; }
    ok(base::Value(aruni::SetMcpEnabled(browser_->GetProfile(), payload.GetBool())));
    return;
  }
  if (action == "settings.mcp.issueKey") {
    ok(base::Value(aruni::IssueMcpKey(browser_->GetProfile())));
    return;
  }
  if (action == "settings.mcp.revokeKey") {
    ok(base::Value(aruni::RevokeMcpKey(browser_->GetProfile())));
    return;
  }
  if (action == "settings.mcp.openAiProfile") {
    ok(base::Value(aruni::OpenAiProfileWindow(browser_->GetProfile())));
    return;
  }
  if (action == "settings.mcp.setAllowlistEnabled") {
    if (!payload.is_bool()) { fail("Allowlist enabled must be a boolean"); return; }
    ok(base::Value(aruni::SetMcpAllowlistEnabled(browser_->GetProfile(), payload.GetBool())));
    return;
  }
  if (action == "settings.mcp.addAllowlistEntry") {
    if (!payload.is_dict()) { fail("Allowlist entry must be an object"); return; }
    ok(base::Value(aruni::AddMcpAllowlistEntry(browser_->GetProfile(), payload.GetDict())));
    return;
  }
  if (action == "settings.mcp.updateAllowlistEntry") {
    if (!payload.is_dict()) { fail("Allowlist entry must be an object"); return; }
    ok(base::Value(aruni::UpdateMcpAllowlistEntry(browser_->GetProfile(), payload.GetDict())));
    return;
  }
  if (action == "settings.mcp.removeAllowlistEntry") {
    if (!payload.is_dict()) { fail("Allowlist entry must be an object"); return; }
    ok(base::Value(aruni::RemoveMcpAllowlistEntry(browser_->GetProfile(), payload.GetDict())));
    return;
  }
  if (action == "settings.mcp.setToolEnabled") {
    if (!payload.is_dict()) { fail("Tool toggle must be an object"); return; }
    const auto* tool = payload.GetDict().FindString("tool");
    const auto enabled = payload.GetDict().FindBool("enabled");
    if (!tool || !enabled.has_value()) { fail("Tool toggle is incomplete"); return; }
    ok(base::Value(aruni::SetMcpToolEnabled(browser_->GetProfile(), *tool, *enabled)));
    return;
  }
  if (action == "settings.mcp.auditQuery") {
    const base::DictValue empty_audit_filter;
    ok(base::Value(aruni::QueryMcpAuditForOwner(
        browser_->GetProfile(), payload.is_dict() ? payload.GetDict() : empty_audit_filter)));
    return;
  }
  if (action == "settings.mcp.auditExport") {
    const base::DictValue empty_audit_filter;
    ok(base::Value(aruni::ExportMcpAuditForOwner(
        browser_->GetProfile(), payload.is_dict() ? payload.GetDict() : empty_audit_filter)));
    return;
  }
  if (action == "settings.mcp.auditClear") {
    ok(base::Value(aruni::ClearMcpAuditForOwner(browser_->GetProfile())));
    return;
  }
  if (action == "settings.mcp.openFilesFolder") {
    ok(base::Value(aruni::OpenMcpFilesFolder(browser_->GetProfile())));
    return;
  }
  if (action == "browser.mcp.stop") {
    aruni::StopMcpFromOwner(browser_->GetProfile());
    ok();
    return;
  }
  if (action == "browser.mcp.confirm") {
    const auto* options = payload.GetIfDict();
    const auto request = options ? options->FindInt("id") : std::nullopt;
    const auto* decision = options ? options->FindString("decision") : nullptr;
    if (!request || !decision ||
        !aruni::RespondMcpConfirmation(browser_->GetProfile(), *request, *decision)) {
      fail("The confirmation request is no longer pending");
      return;
    }
    ok();
    return;
  }
#if BUILDFLAG(IS_WIN)
  if (action == "browser.adblock.status") {
    Reply(id, true, base::Value(aruni::AdblockStatus()));
    return;
  }
  if (action == "browser.adblock.update") {
    if (!aruni::IsAdblockReady() || browser_->GetProfile()->IsOffTheRecord()) {
      fail("The filter updater is unavailable");
      return;
    }
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
        base::BindOnce(&aruni::RefreshAdblock),
        base::BindOnce([](base::WeakPtr<AruniMessageHandler> self, base::Value request,
                          base::DictValue status) {
          if (self) self->Reply(request, true, base::Value(std::move(status)));
        }, weak_factory_.GetWeakPtr(), id.Clone()));
    return;
  }
#endif
  if (action == "settings.adblock.get" || action == "settings.adblock.set") {
    auto* profile = browser_->GetProfile();
    auto* prefs = profile->GetPrefs();
    auto settings = ReadAdblockSettings(prefs);
    if (action.ends_with(".set")) {
      const auto* changes = payload.GetIfDict();
      if (!changes || profile->IsOffTheRecord()) {
        fail("Change ad blocking in a regular browser window");
        return;
      }
      if (changes->contains("enabled")) {
        const auto enabled = changes->FindBool("enabled");
        if (!enabled) { fail("Invalid ad blocking preference"); return; }
        settings.Set("enabled", *enabled);
      }
      if (const auto* changes_by_site = changes->FindDict("sites")) {
        auto* sites = settings.FindDict("sites");
        for (const auto [host, value] : *changes_by_site) {
          const GURL origin(base::StrCat({"https://", host, "/"}));
          if (!origin.is_valid() || origin.host() != host || !origin.SchemeIs("https") ||
              (!value.is_none() && !value.is_bool())) {
            fail("Invalid ad blocking exception");
            return;
          }
          if (value.is_none()) sites->Remove(host);
          else sites->Set(host, value.GetBool());
        }
      }
      ScopedDictPrefUpdate update(prefs, kSettingsPref);
      update->Set("adblock", settings.Clone());
#if BUILDFLAG(IS_WIN)
      base::FilePath user_data;
      if (settings.FindBool("enabled").value_or(false) &&
          base::PathService::Get(chrome::DIR_USER_DATA, &user_data)) aruni::StartAdblock(user_data);
#endif
    }
    Reply(id, true, base::Value(std::move(settings)));
    return;
  }
  if (action == "browser.bookmarks.export") {
    auto* profile = browser_->GetProfile();
    if (file_dialog_ || !BookmarkModelFor(profile)) {
      fail("Bookmark export is unavailable in this window");
      return;
    }
    auto* contents = web_ui()->GetWebContents();
    file_dialog_ = ui::SelectFileDialog::Create(
        this, std::make_unique<ChromeSelectFilePolicy>(contents));
    if (!file_dialog_) {
      fail("Could not open the bookmark export dialog");
      return;
    }
    file_dialog_request_ = id.Clone();
    exporting_bookmarks_ = true;
    ui::SelectFileDialog::FileTypeInfo details;
    details.allowed_paths = ui::SelectFileDialog::FileTypeInfo::NATIVE_PATH;
    details.extensions = {{FILE_PATH_LITERAL("html")}};
    const auto settings = Settings();
    const bool english = *settings.FindString("language") == "en";
    file_dialog_->SelectFile(ui::SelectFileDialog::SELECT_SAVEAS_FILE,
        english ? u"Export bookmarks" : u"Экспорт закладок",
        base::FilePath(FILE_PATH_LITERAL("Aruni-Bookmarks.html")), &details, 1,
        FILE_PATH_LITERAL("html"), contents->GetTopLevelNativeWindow());
    return;
  }
  if (action == "browser.bookmarks.import") {
    const auto* options = payload.GetIfDict();
    const auto* rows = options ? options->FindList("rows") : nullptr;
    const auto* profile_id = options ? options->FindString("profile") : nullptr;
    auto* profile = browser_->GetProfile();
    auto* bookmarks = BookmarkModelFor(profile);
    if (!rows || !bookmarks || !profile_id || *profile_id != profile->GetPath().BaseName().AsUTF8Unsafe() ||
        !ImportBookmarks(*bookmarks, *rows)) {
      fail("The bookmark import is invalid or the profile changed");
      return;
    }
    ok(base::Value(ReadBookmarks(bookmarks)));
    return;
  }
  if (action == "settings.reader.get" || action == "settings.reader.set") {
    auto* prefs = browser_->GetProfile()->GetPrefs();
    if (action.ends_with(".set") && !SaveReaderSettings(prefs, payload.GetIfDict())) {
      fail("Invalid reading-mode appearance");
      return;
    }
    base::DictValue result;
    result.Set("preferences", ReaderSettings(prefs));
    result.Set("fonts", ReaderFonts());
    Reply(id, true, base::Value(std::move(result)));
    return;
  }
  if (action == "browser.site.clear" || action == "browser.settings.clearSite" ||
      action == "browser.settings.siteSnapshot") {
    const auto* options = payload.GetIfDict();
    const auto tab_id = options ? options->FindInt("tabId") : std::nullopt;
    const int index = tab_id ? IndexForId(base::Value(*tab_id)) : -1;
    auto* target = index >= 0 ? model->GetWebContentsAt(index) : nullptr;
    auto* profile = browser_->GetProfile();
    if (!target || profile->IsOffTheRecord() ||
        !IsCustomPageAddress(target->GetLastCommittedURL()) ||
        target->GetVisibleURL() != target->GetLastCommittedURL()) {
      fail("The selected site is unavailable");
      return;
    }
    const auto url = target->GetLastCommittedURL();
    const auto generation = NavigationGeneration(target);
    if (action == "browser.settings.siteSnapshot") {
      base::DictValue site;
      site.Set("tabId", *tab_id);
      site.Set("url", url.spec());
      site.Set("generation", generation);
      Reply(id, true, base::Value(std::move(site)));
      return;
    }
    const auto* expected = options->FindString("url");
    if (!options->FindBool("confirmed").value_or(false) || !expected ||
        *expected != url.spec() || options->FindInt("generation") != generation ||
        (action == "browser.site.clear" && target != active) || site_removal_.IsObserving()) {
      fail("The site changed or another removal is in progress");
      return;
    }
    using Filter = content::BrowsingDataFilterBuilder;
    using Remover = content::BrowsingDataRemover;
    auto filter = Filter::Create(Filter::Mode::kDelete, Filter::OriginMatchingMode::kOriginInAllContexts);
    filter->AddOrigin(url::Origin::Create(url));
    auto* remover = profile->GetBrowsingDataRemover();
    site_removal_request_ = id.Clone();
    site_removal_.Observe(remover);
    remover->RemoveWithFilterAndReply(base::Time(), base::Time::Max(),
        Remover::DATA_TYPE_LOCAL_STORAGE | Remover::DATA_TYPE_INDEXED_DB |
            Remover::DATA_TYPE_CACHE_STORAGE | Remover::DATA_TYPE_SERVICE_WORKERS,
        Remover::ORIGIN_TYPE_UNPROTECTED_WEB, std::move(filter), this);
    return;
  }
  if (action == "settings.weatherCities") {
    // City autocomplete for the weather setting: the same Open-Meteo geocoding
    // service the home weather widget uses, queried from the browser process.
    const auto* options = payload.GetIfDict();
    const auto* query = options ? options->FindString("query") : nullptr;
    if (!query || query->size() < 2 || query->size() > 80 || city_loaders_.size() >= 4 ||
        browser_->GetProfile()->IsOffTheRecord()) {
      ok(base::Value(base::ListValue()));
      return;
    }
    const auto current_settings = Settings();
    const auto* language = current_settings.FindString("language");
    auto request = std::make_unique<network::ResourceRequest>();
    request->url = GURL(base::StrCat({
        "https://geocoding-api.open-meteo.com/v1/search?count=6&format=json&language=",
        language && *language == "en" ? "en" : "ru", "&name=",
        base::EscapeQueryParamValue(*query, true)}));
    request->credentials_mode = network::mojom::CredentialsMode::kOmit;
    request->redirect_mode = network::mojom::RedirectMode::kError;
    auto loader = network::SimpleURLLoader::Create(std::move(request), kAruniWeatherCitiesTraffic);
    loader->SetTimeoutDuration(base::Seconds(6));
    auto factory = browser_->GetProfile()->GetDefaultStoragePartition()->GetURLLoaderFactoryForBrowserProcess();
    auto* pending = loader.get();
    city_loaders_.push_back(std::move(loader));
    pending->DownloadToString(factory.get(), base::BindOnce(
        [](base::WeakPtr<AruniMessageHandler> self, base::Value id,
           network::SimpleURLLoader* pending, std::optional<std::string> body) {
          if (!self) return;
          std::erase_if(self->city_loaders_, [&](const auto& item) { return item.get() == pending; });
          base::ListValue cities;
          const auto parsed = body ? base::JSONReader::ReadDict(*body, base::JSON_PARSE_RFC) : std::nullopt;
          const auto* rows = parsed ? parsed->FindList("results") : nullptr;
          if (rows) {
            for (const auto& row : *rows) {
              const auto* item = row.GetIfDict();
              const auto* name = item ? item->FindString("name") : nullptr;
              if (!name || name->empty() || name->size() > 80) continue;
              std::string label = *name;
              for (const char* key : {"admin1", "country"}) {
                const auto* part = item->FindString(key);
                if (part && !part->empty() && part->size() <= 80 && *part != *name &&
                    label.find(*part) == std::string::npos) {
                  label += ", " + *part;
                }
              }
              base::DictValue city;
              city.Set("name", *name);
              city.Set("label", label);
              cities.Append(std::move(city));
            }
          }
          self->Reply(id, true, base::Value(std::move(cities)));
        }, weak_factory_.GetWeakPtr(), id.Clone(), pending), 64 * 1024);
    return;
  }
  if (action == "browser.translate.model") {
    const auto* options = payload.GetIfDict();
    const auto* key = options ? options->FindString("sha256") : nullptr;
    const auto url = key ? TranslationModelUrl(*key) : GURL();
    if (!url.is_valid() || translation_loaders_.size() >= 12) {
      fail("The language model is unavailable");
      return;
    }
    auto request = std::make_unique<network::ResourceRequest>();
    request->url = url;
    request->credentials_mode = network::mojom::CredentialsMode::kOmit;
    request->redirect_mode = network::mojom::RedirectMode::kError;
    auto loader = network::SimpleURLLoader::Create(std::move(request), kAruniTranslationModelTraffic);
    loader->SetTimeoutDuration(base::Minutes(2));
    auto factory = browser_->GetProfile()->GetDefaultStoragePartition()->GetURLLoaderFactoryForBrowserProcess();
    auto download = std::make_unique<AruniTranslationDownload>(std::move(loader), base::BindOnce(
        [](base::WeakPtr<AruniMessageHandler> self, base::Value id,
           AruniTranslationDownload* pending, bool success, std::string bytes) {
          if (!self) return;
          std::erase_if(self->translation_loaders_, [&](const auto& item) { return item.get() == pending; });
          if (!success) {
            self->Reply(id, false, base::Value("Language model download failed"));
            return;
          }
          self->Reply(id, true, base::Value(base::Base64Encode(bytes)));
        }, weak_factory_.GetWeakPtr(), id.Clone()));
    auto* pending = download.get();
    translation_loaders_.push_back(std::move(download));
    pending->Start(factory.get());
    return;
  }
  if (action == "browser.translate.probe" || action == "browser.translate.begin" ||
      action == "browser.translate.collect" || action == "browser.translate.apply" ||
      action == "browser.translate.restore" || action == "browser.translate.preferences") {
    const auto* options = payload.GetIfDict();
    const auto tab_id = options ? options->FindInt("tabId") : std::nullopt;
    const auto index = tab_id ? IndexForId(base::Value(*tab_id)) : -1;
    auto* contents = index >= 0 ? model->GetWebContentsAt(index) : nullptr;
    const auto* url = options ? options->FindString("url") : nullptr;
    if (!contents || !url || !IsCustomPageAddress(contents->GetLastCommittedURL()) ||
        contents->GetLastCommittedURL().spec() != *url || contents->IsLoading() ||
        options->FindInt("generation") != NavigationGeneration(contents)) {
      fail("The page changed or cannot be translated");
      return;
    }
    const int generation = NavigationGeneration(contents);
    if (action == "browser.translate.preferences") {
      const auto profile_settings = Settings();
      const bool incognito = browser_->GetProfile()->IsOffTheRecord();
      const base::DictValue* stored = profile_settings.FindDict("translation");
      if (incognito) {
        const auto private_settings = private_translation_settings_.find(*tab_id);
        stored = private_settings == private_translation_settings_.end() ? nullptr : &private_settings->second;
      }
      auto preferences = stored ? stored->Clone() : base::DictValue();
      if (!incognito || !preferences.FindString("target")) {
        preferences.Set("target", *profile_settings.FindString("translationTarget"));
      }
      bool changed = false;
      if (options->Find("target")) {
        const auto* target = options->FindString("target");
        if (!target || (*target != "ru" && *target != "en")) {
          fail("Unsupported translation language");
          return;
        }
        preferences.Set("target", *target);
        changed = true;
      }
      for (const auto* key : {"always", "never"}) {
        auto* list = preferences.EnsureList(key);
        if (!options->Find(key)) continue;
        const auto enabled = options->FindBool(key);
        const bool language_rule = std::string_view(key) == "always";
        const auto* language = options->FindString("source");
        if (!enabled || (language_rule && (!language ||
                         (*language != "ru" && *language != "en" && *language != "de")))) {
          fail("Invalid translation rule");
          return;
        }
        auto entry = base::Value(language_rule ? *language : url::Origin::Create(GURL(*url)).Serialize());
        list->EraseValue(entry);
        if (*enabled) {
          if (list->size() >= 500) {
            fail("Translation rule limit reached");
            return;
          }
          list->Append(std::move(entry));
        }
        changed = true;
      }
      if (changed) {
        if (incognito) {
          private_translation_settings_.insert_or_assign(*tab_id, preferences.Clone());
        } else {
          ScopedDictPrefUpdate settings(browser_->GetProfile()->GetPrefs(), kSettingsPref);
          settings->Set("translationTarget", *preferences.FindString("target"));
          settings->Set("translation", preferences.Clone());
        }
      }
      Reply(id, true, base::Value(std::move(preferences)));
      return;
    }
    if (action == "browser.translate.begin") {
      if (contents != active) {
        fail("The selected tab changed");
        return;
      }
      const int token = ++next_translation_token_;
      translation_sessions_.insert_or_assign(*tab_id, TranslationSession{generation, token});
      base::DictValue result;
      result.Set("token", token);
      Reply(id, true, base::Value(std::move(result)));
      return;
    }
    const bool probe = action == "browser.translate.probe";
    const bool restore = action == "browser.translate.restore";
    const auto session = translation_sessions_.find(*tab_id);
    if (!probe && (session == translation_sessions_.end() || session->second.restoring ||
                   session->second.generation != generation ||
                   options->FindInt("token") != session->second.token)) {
      fail("Translation cancelled");
      return;
    }
    const int token = probe ? 0 : session->second.token;
    std::string operation;
    if (probe) {
      operation = "probe()";
    } else if (restore) {
      operation = "restore()";
    } else if (action == "browser.translate.collect") {
      operation = "collect()";
    } else {
      const auto* rows = options->FindList("rows");
      if (!rows || rows->size() > 32) {
        fail("Invalid translation batch");
        return;
      }
      for (const auto& value : *rows) {
        const auto* row = value.GetIfDict();
        const auto* text = row ? row->FindString("text") : nullptr;
        if (!text || text->size() > 512000 || !row->FindInt("id")) {
          fail("Invalid translation result");
          return;
        }
      }
      const auto encoded = base::WriteJson(*rows);
      if (!encoded) {
        fail("Invalid translation result");
        return;
      }
      operation = base::StrCat({"apply(", *encoded, ")"});
    }
    const auto script = ui::ResourceBundle::GetSharedInstance().LoadDataResourceString(
        IDR_WEBUI_BROWSER_ARUNI_TRANSLATION_DOM_JS);
    if (script.empty()) {
      fail("Translation resources are unavailable");
      return;
    }
    if (restore) session->second.restoring = true;
    auto* frame = contents->GetPrimaryMainFrame();
    frame->ExecuteJavaScriptInIsolatedWorld(
        base::UTF8ToUTF16(base::StrCat({script, ";globalThis.__aruniTranslate.", operation})),
        base::BindOnce([](base::WeakPtr<AruniMessageHandler> self, base::Value id,
                          int tab_id, int generation, std::string url, int token, bool restore,
                          base::Value result) {
          if (!self) return;
          const int index = self->IndexForId(base::Value(tab_id));
          auto* model = self->browser_->GetTabStripModel();
          auto* current = index >= 0 ? model->GetWebContentsAt(index) : nullptr;
          const auto session = self->translation_sessions_.find(tab_id);
          const bool valid_session = token == 0 || (session != self->translation_sessions_.end() &&
              session->second.token == token && session->second.restoring == restore);
          if (restore && valid_session) self->translation_sessions_.erase(session);
          if (!current || NavigationGeneration(current) != generation ||
              current->GetLastCommittedURL().spec() != url || !valid_session || !result.is_dict()) {
            self->Reply(id, false, base::Value("The page changed or translation was cancelled"));
            return;
          }
          self->Reply(id, true, std::move(result));
        }, weak_factory_.GetWeakPtr(), id.Clone(), *tab_id, generation, *url, token, restore),
        ISOLATED_WORLD_ID_CHROME_INTERNAL);
    return;
  }
  if (action == "browser.permission.respond") {
    const auto* options = payload.GetIfDict();
    const auto request = options ? options->FindInt("id") : std::nullopt;
    const auto* decision = options ? options->FindString("decision") : nullptr;
    if (!active || !request || !decision ||
        !aruni::RespondToPermissionPrompt(active, *request, *decision)) {
      fail("The permission request is no longer pending");
      return;
    }
    ok();
    return;
  }
  if (action.starts_with("browser.site.") && active) {
    int tab_id = 0;
    CHECK(base::StringToInt(Id(model->GetActiveTab()), &tab_id));
    const auto& url = active->GetVisibleURL();
    const auto display_url = url.is_empty() ? "about:blank" : url.spec();
    const auto generation = NavigationGeneration(active);
    const bool web_page = IsCustomPageAddress(url);
    const auto site = [&] {
      base::DictValue result;
      result.Set("tabId", tab_id);
      result.Set("url", display_url);
      result.Set("generation", generation);
      result.Set("favicon", TabFavicon(active));
      result.Set("origin", web_page ? url::Origin::Create(url).Serialize() : "");
      result.Set("domain", web_page ? std::string(url.host()) : "");
      result.Set("mainLoading", active->IsLoading());
      if (const auto* zoom = zoom::ZoomController::FromWebContents(active)) {
        result.Set("zoom", zoom->GetZoomPercent());
      }
      if (web_page) {
        result.Set("secureConnection", chrome_security_state::GetSecurityLevel(active) == security_state::SECURE);
        if (auto* map = HostContentSettingsMapFactory::GetForProfile(browser_->GetProfile())) {
          base::DictValue rules;
          rules.Set("defaults", ReadPermissionDefaults(*map));
          base::DictValue sites;
          auto current = ReadCurrentSiteExceptions(*map, url);
          if (!current.empty()) sites.Set(url.host(), std::move(current));
          rules.Set("sites", std::move(sites));
          rules.Set("blocking", ReadAdblockSettings(browser_->GetProfile()->GetPrefs()));
#if BUILDFLAG(IS_WIN)
          result.Set("adblock", aruni::AdblockStatus());
#endif
          result.Set("rules", std::move(rules));
        }
      }
      const auto reader = reader_sessions_.find(tab_id);
      const bool available = reader != reader_sessions_.end() &&
          reader->second.generation == generation && !reader->second.article.empty();
      const bool reading = available && reader->second.active;
      result.Set("readerAvailable", available);
      result.Set("readerActive", reading);
      result.Set("preferences", ReaderSettings(browser_->GetProfile()->GetPrefs()));
      result.Set("readerFonts", ReaderFonts());
      if (reading) result.Set("article", reader->second.article.Clone());
      return result;
    };
    if (action == "browser.site.get") {
      Reply(id, true, base::Value(site()));
      return;
    }
    const auto* options = payload.GetIfDict();
    const auto* expected_url = options ? options->FindString("url") : nullptr;
    if (!expected_url || *expected_url != display_url ||
        options->FindInt("tabId") != tab_id || options->FindInt("generation") != generation) {
      fail("The active page changed");
      return;
    }
    if (action == "browser.site.reader.preferences") {
      if (!SaveReaderSettings(browser_->GetProfile()->GetPrefs(), options->FindDict("preferences"))) {
        fail("Invalid reading-mode appearance");
        return;
      }
      ok(base::Value(site()));
      return;
    }
    if (action == "browser.site.permission" || action == "browser.site.reset") {
      auto* profile = browser_->GetProfile();
      auto* map = HostContentSettingsMapFactory::GetForProfile(profile);
      if (!web_page || !map || profile->IsOffTheRecord() || url != active->GetLastCommittedURL()) {
        fail("Site permissions are unavailable for this page");
        return;
      }
      const auto primary = ContentSettingsPattern::FromURLNoWildcard(url);
      const auto secondary = ContentSettingsPattern::Wildcard();
      if (action.ends_with(".reset")) {
        ScopedDictPrefUpdate update(profile->GetPrefs(), kSettingsPref);
        if (auto* adblock = update->FindDict("adblock")) {
          if (auto* sites = adblock->FindDict("sites")) sites->Remove(url.host());
        }
        for (const auto& permission : kSitePermissions) {
          map->SetContentSettingCustomScope(primary, secondary, permission.type, CONTENT_SETTING_DEFAULT);
        }
      } else {
        const auto* key = options->FindString("permission");
        const auto value = options->FindInt("value");
        const auto* permission = key ?
            std::ranges::find(kSitePermissions, *key, &SitePermission::key) : std::ranges::end(kSitePermissions);
        if (permission == std::ranges::end(kSitePermissions) || !value || *value < -1 || *value > 2) {
          fail("Invalid site permission");
          return;
        }
        constexpr std::array kChoices = {CONTENT_SETTING_DEFAULT,
            CONTENT_SETTING_ALLOW, CONTENT_SETTING_ASK, CONTENT_SETTING_BLOCK};
        const auto choice = kChoices[*value + 1];
        if (!IsSitePermissionValid(permission->type, url, choice)) {
          fail("This permission value is unavailable");
          return;
        }
        map->SetContentSettingCustomScope(primary, secondary, permission->type, choice);
      }
      ok(base::Value(site()));
      return;
    }
    if (action == "browser.site.blocking") {
      const auto value = options->FindInt("value");
      auto* profile = browser_->GetProfile();
      if (!value || (*value != 0 && *value != 1) || !web_page ||
          url != active->GetLastCommittedURL() || profile->IsOffTheRecord()) {
        fail("Ad blocking is unavailable for this page");
        return;
      }
      {
        ScopedDictPrefUpdate update(profile->GetPrefs(), kSettingsPref);
        update->EnsureDict("adblock")->EnsureDict("sites")->Set(url.host(), *value == 1);
      }
      ok(base::Value(site()));
      active->GetController().Reload(content::ReloadType::NORMAL, true);
      return;
    }
    if (action == "browser.site.reader.image") {
      const auto* address = options->FindString("target");
      const GURL image_url(address ? *address : "");
      const auto reader = reader_sessions_.find(tab_id);
      if (!IsCustomPageAddress(image_url) || reader == reader_sessions_.end() ||
          !reader->second.active || reader->second.generation != generation) {
        fail("The reading-mode image is unavailable");
        return;
      }
      active->DownloadImage(image_url, /*is_favicon=*/false, gfx::Size(),
          /*max_bitmap_size=*/1600, /*bypass_cache=*/false,
          base::BindOnce([](base::WeakPtr<AruniMessageHandler> self, base::Value request,
                            int tab_id, int generation, int, int status, const GURL&,
                            const std::vector<SkBitmap>& bitmaps, const std::vector<gfx::Size>&) {
            if (!self) return;
            if ((status != 0 && (status < 200 || status >= 300)) || bitmaps.empty()) {
              self->Reply(request, false, base::Value("Could not load the article image"));
              return;
            }
            base::ThreadPool::PostTaskAndReplyWithResult(
                FROM_HERE, {base::TaskPriority::USER_VISIBLE},
                base::BindOnce([](SkBitmap bitmap) {
                  return gfx::PNGCodec::FastEncodeBGRASkBitmap(bitmap, false);
                }, bitmaps.front()),
                base::BindOnce([](base::WeakPtr<AruniMessageHandler> self, base::Value request,
                                  int tab_id, int generation, std::optional<std::vector<uint8_t>> png) {
                  if (!self) return;
                  const int index = self->IndexForId(base::Value(tab_id));
                  const auto reader = self->reader_sessions_.find(tab_id);
                  auto* model = self->browser_->GetTabStripModel();
                  if (index < 0 || reader == self->reader_sessions_.end() || !reader->second.active ||
                      reader->second.generation != generation ||
                      NavigationGeneration(model->GetWebContentsAt(index)) != generation ||
                      !png || png->empty() || png->size() > 12 * 1024 * 1024) {
                    self->Reply(request, false, base::Value("The article image is unavailable"));
                    return;
                  }
                  self->Reply(request, true, base::Value(base::StrCat(
                      {"data:image/png;base64,", base::Base64Encode(base::span(*png))})));
                }, self->weak_factory_.GetWeakPtr(), std::move(request), tab_id, generation));
          }, weak_factory_.GetWeakPtr(), id.Clone(), tab_id, generation));
      return;
    }
    if (action == "browser.site.reader.link") {
      const auto* address = options->FindString("target");
      const auto* mode = options->FindString("mode");
      const GURL target(address ? *address : "");
      const auto reader = reader_sessions_.find(tab_id);
      if (!mode || !IsCustomPageAddress(target) || reader == reader_sessions_.end() ||
          !reader->second.active || reader->second.generation != generation) {
        fail("Invalid reading-mode link");
        return;
      }
      WindowOpenDisposition disposition;
      if (*mode == "current") disposition = WindowOpenDisposition::kCurrentTab;
      else if (*mode == "new") disposition = WindowOpenDisposition::kNewForegroundTab;
      else if (*mode == "background") disposition = WindowOpenDisposition::kNewBackgroundTab;
      else if (*mode == "incognito" && chrome::IsCommandEnabled(browser_, IDC_NEW_INCOGNITO_WINDOW)) {
        disposition = WindowOpenDisposition::kOffTheRecord;
      } else {
        fail("This reading-mode link action is unavailable");
        return;
      }
      if (disposition == WindowOpenDisposition::kCurrentTab) reader->second.active = false;
      Reply(id, true, base::Value(site()));
      ScheduleState();
      NavigateParams params(browser_, target, ui::PAGE_TRANSITION_LINK);
      params.disposition = disposition;
      Navigate(&params);
      return;
    }
    if (action == "browser.site.reader.exit") {
      if (const auto reader = reader_sessions_.find(tab_id); reader != reader_sessions_.end()) {
        reader->second.active = false;
      }
      ok(base::Value(site()));
      return;
    }
    if (action == "browser.site.reader.probe" || action == "browser.site.reader.enter") {
      const bool enter = action.ends_with(".enter");
      if (!web_page || active->IsLoading() || url != active->GetLastCommittedURL()) {
        fail("The current page cannot be opened in reading mode");
        return;
      }
      const auto cached = reader_sessions_.find(tab_id);
      if (cached != reader_sessions_.end() && cached->second.generation == generation &&
          (!enter || !cached->second.article.empty())) {
        if (enter) cached->second.active = true;
        ok(base::Value(site()));
        return;
      }
      auto& resources = ui::ResourceBundle::GetSharedInstance();
      const auto script = base::StrCat({"(()=>{\n",
          resources.LoadDataResourceString(IDR_WEBUI_BROWSER_ARUNI_THIRD_PARTY_READABILITY_JS),
          // reader-extract.js starts with a // comment: a bare "return " would
          // return undefined (ASI), so the article was never detected.
          "\nreturn (", resources.LoadDataResourceString(IDR_WEBUI_BROWSER_ARUNI_READER_EXTRACT_JS),
          "\n);})()"});
      active->GetPrimaryMainFrame()->ExecuteJavaScriptInIsolatedWorld(
          base::UTF8ToUTF16(script),
          base::BindOnce([](base::WeakPtr<AruniMessageHandler> self, base::Value request,
                            int tab_id, int generation, std::string url, bool enter,
                            base::DictValue snapshot, base::Value article) {
            if (!self) return;
            auto* active_tab = self->browser_->GetTabStripModel()->GetActiveWebContents();
            auto* model = self->browser_->GetTabStripModel();
            const int index = self->IndexForId(base::Value(tab_id));
            if (!active_tab || index < 0 || model->GetWebContentsAt(index) != active_tab ||
                NavigationGeneration(active_tab) != generation || active_tab->GetLastCommittedURL().spec() != url) {
              self->Reply(request, false, base::Value("The active page changed"));
              return;
            }
            const auto* content = article.is_dict() ? article.GetDict().FindString("content") : nullptr;
            const bool available = content && !content->empty() && content->size() <= 4000000;
            auto data = available ? std::move(article).TakeDict() : base::DictValue();
            if (enter && !available) {
              self->Reply(request, false, base::Value("An article could not be detected"));
              return;
            }
            const auto existing = self->reader_sessions_.find(tab_id);
            if (!enter && existing != self->reader_sessions_.end() &&
                existing->second.generation == generation && existing->second.active) {
              snapshot.Set("readerAvailable", true);
              snapshot.Set("readerActive", true);
              snapshot.Set("article", existing->second.article.Clone());
              self->Reply(request, true, base::Value(std::move(snapshot)));
              return;
            }
            snapshot.Set("readerAvailable", available);
            snapshot.Set("readerActive", enter && available);
            if (enter && available) snapshot.Set("article", data.Clone());
            self->reader_sessions_.insert_or_assign(tab_id, ReaderSession{generation, std::move(data), enter && available});
            self->Reply(request, true, base::Value(std::move(snapshot)));
            self->ScheduleState();
          }, weak_factory_.GetWeakPtr(), id.Clone(), tab_id, generation, display_url, enter, site()),
          ISOLATED_WORLD_ID_CHROME_INTERNAL);
      return;
    }
    if (action == "browser.site.find") {
      Reply(id, true, base::Value(site()));
      web_ui()->CallJavascriptFunctionUnsafe("__aruniEmit", base::Value("requestFind"));
      return;
    }
    if (action == "browser.site.zoom" && web_page) {
      const auto* change = options->FindString("command");
      const int command = !change ? 0 : *change == "in" ? IDC_ZOOM_PLUS :
          *change == "out" ? IDC_ZOOM_MINUS : *change == "reset" ? IDC_ZOOM_NORMAL : 0;
      if (!command || !chrome::ExecuteCommand(browser_, command)) {
        fail("This zoom action is unavailable");
        return;
      }
      Reply(id, true, base::Value(site()));
      return;
    }
    fail("This page action is unavailable");
    return;
  }
  if (action == "browser.readingList") {
    auto* profile = browser_->GetProfile();
    const auto* options = payload.GetIfDict();
    const auto* kind = options ? options->FindString("kind") : nullptr;
    auto* list = profile->IsOffTheRecord() ? nullptr :
        ReadingListModelFactory::GetForBrowserContext(profile);
    if (kind && *kind == "get" && list && !list->loaded()) {
      Reply(id, true, base::Value(base::ListValue()));
      return;
    }
    if (!kind || !list || !list->loaded()) {
      fail("The reading list is unavailable");
      return;
    }
    if (*kind == "add") {
      if (!active || !IsCustomPageAddress(active->GetLastCommittedURL()) ||
          !list->IsUrlSupported(active->GetLastCommittedURL())) {
        fail("This page cannot be added to the reading list");
        return;
      }
      const auto& url = active->GetLastCommittedURL();
      if (!list->GetEntryByURL(url)) {
        list->AddOrReplaceEntry(url, base::UTF16ToUTF8(active->GetTitle()),
            reading_list::ADDED_VIA_CURRENT_APP, std::nullopt, std::nullopt);
      }
    } else if (*kind == "mark" || *kind == "remove") {
      const auto* address = options->FindString("url");
      const GURL url(address ? *address : "");
      if (!IsCustomPageAddress(url)) {
        fail("Invalid reading-list address");
        return;
      }
      if (*kind == "remove") list->RemoveEntryByURL(url, FROM_HERE);
      else if (const auto read = options->FindBool("read")) list->SetReadStatusIfExists(url, *read);
      else { fail("Invalid reading status"); return; }
    } else if (*kind != "get") {
      fail("Unknown reading-list action");
      return;
    }
    std::vector<scoped_refptr<const ReadingListEntry>> entries;
    for (const auto& key : list->GetKeys()) {
      if (auto entry = list->GetEntryByURL(key)) entries.push_back(std::move(entry));
    }
    std::ranges::sort(entries, [](const auto& a, const auto& b) {
      return a->CreationTime() > b->CreationTime();
    });
    base::ListValue rows;
    for (const auto& entry : entries) {
      base::DictValue row;
      row.Set("url", entry->URL().spec());
      row.Set("title", entry->Title());
      row.Set("read", entry->IsRead());
      rows.Append(std::move(row));
    }
    Reply(id, true, base::Value(std::move(rows)));
    return;
  }
  if (action.starts_with("browser.extensions.")) {
    auto* profile = browser_->GetProfile();
    const auto* options = payload.GetIfDict();
    const auto* requested_profile = options ? options->FindString("profile") : nullptr;
    const auto profile_id = profile->GetPath().BaseName().AsUTF8Unsafe();
    auto* actions = profile->IsOffTheRecord() ? nullptr : ToolbarActionsModel::Get(profile);
    if (!requested_profile || *requested_profile != profile_id || !actions) {
      fail("Extensions are unavailable in this profile");
      return;
    }
    auto* container = ExtensionsContainer::From(*browser_);
    if (action == "browser.extensions.list") {
      base::ListValue items;
      auto* registry = extensions::ExtensionRegistry::Get(profile);
      auto ordered_ids = actions->pinned_action_ids();
      for (const auto& extension_id : actions->action_ids()) {
        if (!actions->IsActionPinned(extension_id)) ordered_ids.push_back(extension_id);
      }
      for (const auto& extension_id : ordered_ids) {
        base::DictValue row;
        row.Set("id", extension_id);
        row.Set("name", base::UTF16ToUTF8(actions->GetExtensionName(extension_id)));
        row.Set("enabled", true);
        row.Set("pinned", actions->IsActionPinned(extension_id));
        row.Set("action", true);
        if (registry) {
          if (const auto* extension = registry->enabled_extensions().GetByID(extension_id)) {
            row.Set("version", extension->version().GetString());
          }
        }
        auto* view = container ? container->GetActionForId(extension_id) : nullptr;
        if (view && active) {
          const auto icon = view->GetIcon(active, gfx::Size(20, 20));
          if (!icon.IsEmpty()) {
            const auto bitmap = icon.Rasterize(&active->GetColorProvider());
            const auto png = gfx::Image(bitmap).As1xPNGBytes();
            if (png && png->size()) {
              row.Set("icon", base::StrCat({"data:image/png;base64,",
                                           base::Base64Encode(base::span(*png))}));
            }
          }
        }
        items.Append(std::move(row));
      }
      if (registry) {
        for (const auto& extension : registry->disabled_extensions()) {
          if (!extensions::ActionInfo::GetExtensionActionInfo(extension.get())) continue;
          base::DictValue row;
          row.Set("id", extension->id());
          row.Set("name", extension->name());
          row.Set("version", extension->version().GetString());
          row.Set("enabled", false);
          row.Set("pinned", false);
          row.Set("action", true);
          items.Append(std::move(row));
        }
      }
      base::DictValue result;
      result.Set("profile", profile_id);
      result.Set("items", std::move(items));
      Reply(id, true, base::Value(std::move(result)));
      return;
    }
    const auto* extension_id = options->FindString("id");
    if (!extension_id || !actions->HasAction(*extension_id)) {
      fail("Unknown extension action");
      return;
    }
    if (action == "browser.extensions.pin") {
      const auto pinned = options->FindBool("pinned");
      if (!pinned || actions->IsActionForcePinned(*extension_id)) {
        fail("The extension pin is controlled by policy");
        return;
      }
      actions->SetActionVisibility(*extension_id, *pinned);
      ok();
      return;
    }
    auto* view = container ? container->GetActionForId(*extension_id) : nullptr;
    if (action == "browser.extensions.open" && view && active &&
        actions->IsActionPinned(*extension_id)) {
      ok();
      view->ExecuteUserAction(ToolbarActionViewModel::InvocationSource::kToolbarButton);
      return;
    }
    fail("Extension action is unavailable");
    return;
  }
  if (action == "settings.siteExceptions.get" || action == "settings.siteExceptions.set") {
    auto* profile = browser_->GetProfile();
    auto* map = HostContentSettingsMapFactory::GetForProfile(profile);
    if (!map || profile->IsOffTheRecord()) {
      if (action.ends_with(".get")) ok(base::Value(base::DictValue()));
      else fail("Change site exceptions in a regular browser window");
      return;
    }
    if (action.ends_with(".set")) {
      const auto* changes = payload.GetIfList();
      if (!changes || changes->size() > 2000) {
        fail("Invalid site exceptions");
        return;
      }
      std::vector<std::tuple<ContentSettingsPattern, ContentSettingsType, ContentSetting>> validated;
      for (const auto& change : *changes) {
        const auto* entry = change.GetIfDict();
        const auto* origin_string = entry ? entry->FindString("origin") : nullptr;
        const auto* key = entry ? entry->FindString("key") : nullptr;
        const auto value = entry ? entry->FindInt("value") : std::nullopt;
        const GURL origin(origin_string ? *origin_string : "");
        const auto* permission = key ?
            std::ranges::find(kSitePermissions, *key, &SitePermission::key) : std::ranges::end(kSitePermissions);
        if (!origin.is_valid() || !origin.SchemeIsHTTPOrHTTPS() ||
            url::Origin::Create(origin).Serialize() != *origin_string ||
            permission == std::ranges::end(kSitePermissions) ||
            !value || *value < -1 || *value > 2) {
          fail("Invalid site permission exception");
          return;
        }
        constexpr std::array kChoices = {CONTENT_SETTING_DEFAULT,
            CONTENT_SETTING_ALLOW, CONTENT_SETTING_ASK, CONTENT_SETTING_BLOCK};
        const auto setting = kChoices[*value + 1];
        if (!IsSitePermissionValid(permission->type, origin, setting)) {
          fail("This permission value is unavailable");
          return;
        }
        validated.emplace_back(ContentSettingsPattern::FromURLNoWildcard(origin), permission->type, setting);
      }
      for (const auto& [pattern, type, setting] : validated) {
        map->SetContentSettingCustomScope(pattern, ContentSettingsPattern::Wildcard(), type, setting);
      }
    }
    ok(base::Value(ReadSiteExceptions(*map)));
    return;
  }
  if (action == "settings.permissionDefaults.get" || action == "settings.permissionDefaults.set") {
    auto* profile = browser_->GetProfile();
    auto* map = HostContentSettingsMapFactory::GetForProfile(profile);
    if (!map) {
      fail("Site permissions are unavailable");
      return;
    }
    if (action == "settings.permissionDefaults.set") {
      const auto* changes = payload.GetIfDict();
      if (!changes || profile->IsOffTheRecord()) {
        fail("Change permission defaults in a regular browser window");
        return;
      }
      std::vector<std::pair<ContentSettingsType, ContentSetting>> validated;
      for (const auto [key, value] : *changes) {
        const auto* permission = std::ranges::find(kSitePermissions, key, &SitePermission::key);
        if (permission == std::ranges::end(kSitePermissions) || !value.is_int() ||
            value.GetInt() < 0 || value.GetInt() > 2) {
          fail("Invalid site permission");
          return;
        }
        constexpr std::array kChoices = {
            CONTENT_SETTING_ALLOW, CONTENT_SETTING_ASK, CONTENT_SETTING_BLOCK};
        const auto setting = kChoices[value.GetInt()];
        const auto* info = content_settings::ContentSettingsRegistry::GetInstance()->Get(permission->type);
        auto provider = HostContentSettingsMap::ProviderType::kDefaultProvider;
        const auto previous = map->GetDefaultContentSetting(permission->type, &provider);
        if (previous == setting) continue;
        if (!info || !info->IsDefaultSettingValid(setting) ||
            (provider != HostContentSettingsMap::ProviderType::kPrefProvider &&
             provider != HostContentSettingsMap::ProviderType::kDefaultProvider)) {
          fail("This permission value is unavailable or managed by policy");
          return;
        }
        validated.emplace_back(permission->type, setting);
      }
      for (const auto& [type, setting] : validated) {
        map->SetDefaultContentSetting(type, setting);
      }
    }
    ok(base::Value(ReadPermissionDefaults(*map)));
    return;
  }
#if BUILDFLAG(IS_WIN)
  if (action == "settings.capabilities") {
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
        base::BindOnce(&IsAruniDefaultBrowser),
        base::BindOnce([](base::WeakPtr<AruniMessageHandler> self, base::Value id,
                          bool is_default) {
          if (!self) return;
          base::DictValue capabilities;
          capabilities.Set("defaultBrowser", is_default);
          // Matte needs DWM composition
          // (always on in Windows 10+), Windows transparency effects on, and
          // no high-contrast / forced-colors mode.
          const auto* theme = ui::NativeTheme::GetInstanceForNativeUi();
          capabilities.Set(
              "matteAvailable",
              !theme->prefers_reduced_transparency() &&
                  theme->forced_colors() == ui::ColorProviderKey::ForcedColors::kNone);
          self->Reply(id, true, base::Value(std::move(capabilities)));
        }, weak_factory_.GetWeakPtr(), id.Clone()));
    return;
  }
  if (action == "settings.defaultBrowser") {
    if (!base::win::LaunchDefaultAppsSettingsModernDialog(L"http")) {
      fail("Could not open Windows default apps");
      return;
    }
    ok();
    return;
  }
#endif
  if (action == "settings.chooseFolder" || action == "browser.downloads.chooseFolder") {
    auto* profile_prefs = browser_->GetProfile()->GetPrefs();
    if (file_dialog_ ||
        profile_prefs->IsManagedPreference(prefs::kDownloadDefaultDirectory)) {
      fail("The download folder picker is unavailable");
      return;
    }
    auto* contents = web_ui()->GetWebContents();
    file_dialog_ = ui::SelectFileDialog::Create(
        this, std::make_unique<ChromeSelectFilePolicy>(contents));
    if (!file_dialog_) {
      fail("Could not open the download folder picker");
      return;
    }
    file_dialog_request_ = id.Clone();
    ui::SelectFileDialog::FileTypeInfo details;
    details.allowed_paths = ui::SelectFileDialog::FileTypeInfo::NATIVE_PATH;
    const auto settings = Settings();
    const bool english = *settings.FindString("language") == "en";
    file_dialog_->SelectFile(
        ui::SelectFileDialog::SELECT_FOLDER, english ? u"Downloads folder" : u"Папка загрузок",
        profile_prefs->GetFilePath(prefs::kDownloadDefaultDirectory),
        &details, 0, {}, contents->GetTopLevelNativeWindow());
    return;
  }
  if (action == "settings.openFolder") {
    auto* profile = browser_->GetProfile();
    const auto path = profile->GetPrefs()->GetFilePath(prefs::kDownloadDefaultDirectory);
    platform_util::OpenItem(profile, path, platform_util::OPEN_FOLDER,
        base::BindOnce([](base::WeakPtr<AruniMessageHandler> self, base::Value id,
                          platform_util::OpenOperationResult result) {
          if (!self) return;
          const bool opened = result == platform_util::OPEN_SUCCEEDED;
          self->Reply(id, opened, opened ? base::Value() : base::Value("Could not open downloads folder"));
        }, weak_factory_.GetWeakPtr(), id.Clone()));
    return;
  }
  if (action == "browser.settings.set") {
    if (!payload.is_dict()) { fail("Settings must be a dictionary"); return; }
    auto* profile_prefs = browser_->GetProfile()->GetPrefs();
    std::optional<base::FilePath> download_path;
    std::optional<bool> prompt_for_download;
    std::optional<bool> save_history;
    std::optional<SessionStartupPref> startup;
    // Until full settings sessions are ported, accept only applied shell prefs.
    for (const auto item : payload.GetDict()) {
      const auto& key = item.first;
      const auto& value = item.second;
      if (key == "saveHistory" && value.is_bool()) {
        if (browser_->GetProfile()->IsOffTheRecord() ||
            profile_prefs->IsManagedPreference(prefs::kSavingBrowserHistoryDisabled)) {
          fail("History recording is unavailable or managed by policy");
          return;
        }
        save_history = value.GetBool();
        continue;
      }
      // Legacy Home favorites/logo keys from older settings pages are ignored.
      if (key == "homeFavoriteIds" || key == "homeShowLogo" || key == "homeShowShortcuts") {
        continue;
      }
      if (key == "askDownloadLocation" && value.is_bool()) {
        if (profile_prefs->IsManagedPreference(prefs::kPromptForDownload)) {
          fail("The download prompt is managed by policy");
          return;
        }
        prompt_for_download = value.GetBool();
        continue;
      }
      if (key == "downloadPath" && value.is_string()) {
        if (profile_prefs->IsManagedPreference(prefs::kDownloadDefaultDirectory)) {
          fail("The downloads folder is managed by policy");
          return;
        }
        const auto& path = value.GetString();
        download_path = base::FilePath::FromUTF8Unsafe(path);
        if (!path.empty() && (path.contains('\0') || !download_path->IsAbsolute() ||
                              download_path->ReferencesParent())) {
          fail("Enter an absolute downloads folder path");
          return;
        }
        continue;
      }
      if ((key == "theme" && value.is_string() &&
           (value.GetString() == "light" || value.GetString() == "dark" || value.GetString() == "system")) ||
          (key == "language" && value.is_string() &&
           (value.GetString() == "ru" || value.GetString() == "en")) ||
          (key == "layout" && value.is_string() &&
           (value.GetString() == "adaptive" || value.GetString() == "compact" ||
            value.GetString() == "classic")) ||
          ((IsToolbarVisibilitySetting(key) || key == "bookmarksIconsOnly" ||
            key == "historyGroupDays") &&
           value.is_bool()) ||
          (key == "homeWeatherCity" && value.is_string() && value.GetString().size() <= 160) ||
          (key == "homeWeatherMode" && value.is_string() &&
           (value.GetString() == "automatic" || value.GetString() == "configured")) ||
          (key == "homeWeatherUnits" && value.is_string() &&
           (value.GetString() == "celsius" || value.GetString() == "fahrenheit")) ||
          ((key == "homeMode" || key == "newTabMode" || key == "startupMode") && value.is_string() &&
           (value.GetString() == "aruni" || value.GetString() == "blank" ||
            value.GetString() == "custom" ||
            (key == "startupMode" && value.GetString() == "continue"))) ||
          ((key == "homeUrl" || key == "newTabUrl" || key == "startupUrl") && value.is_string() &&
           (value.GetString().empty() || IsCustomPageAddress(GURL(value.GetString())))) ||
          (key == "historyDefaultFilter" && value.is_string() &&
           (value.GetString() == "all" || value.GetString() == "today" ||
            value.GetString() == "yesterday" || value.GetString() == "week" ||
            value.GetString() == "older")) ||
          (key == "translationTarget" && value.is_string() &&
           (value.GetString() == "ru" || value.GetString() == "en")) ||
          (key == "addressPosition" && value.is_string() &&
           (value.GetString() == "left" || value.GetString() == "center")) ||
          (key == "downloadsMode" && value.is_string() &&
           (value.GetString() == "dynamic" || value.GetString() == "always")) ||
          (key == "bookmarksBarMode" && value.is_string() &&
           (value.GetString() == "always" || value.GetString() == "newTab" ||
            value.GetString() == "home" || value.GetString() == "auto" ||
            value.GetString() == "never")) ||
          (key == "bookmarksBarPosition" && value.is_string() &&
           (value.GetString() == "above" || value.GetString() == "below" ||
            value.GetString() == "hidden")) ||
          (key == "performanceMode" && value.is_string() &&
           (value.GetString() == "balanced" || value.GetString() == "performance" ||
            value.GetString() == "eco")) ||
          ((key == "freezeBackgroundTabs" || key == "videoTranslationEnabled" ||
            key == "automaticCookieConsent") && value.is_bool()) ||
          (key == "cookieConsentExceptions" && value.is_string() &&
           value.GetString().size() <= 16384) ||
          (key == "backgroundTabTimeout" && value.is_string() &&
           (value.GetString() == "60" || value.GetString() == "300" ||
            value.GetString() == "900" || value.GetString() == "1800")) ||
          (key == "performanceExclusions" && value.is_string() &&
           value.GetString().size() <= 16384) ||
          (key == "searchEngine" && value.is_string() && !SearchPrefix(value.GetString()).empty()) ||
          (key == "addressOpenMode" && value.is_string() &&
           (value.GetString() == "current" || value.GetString() == "newIfOccupied"))) continue;
      fail("This setting has not been ported"); return;
    }
    if (payload.GetDict().FindString("startupMode") || payload.GetDict().FindString("startupUrl")) {
      if (browser_->GetProfile()->IsOffTheRecord() || SessionStartupPref::TypeIsManaged(profile_prefs)) {
        fail("The startup behavior is unavailable or managed by policy");
        return;
      }
      auto effective = Settings();
      for (const auto key : {"startupMode", "startupUrl"}) {
        if (const auto* value = payload.GetDict().FindString(key)) effective.Set(key, *value);
      }
      startup.emplace(SessionStartupPref::GetStartupPref(profile_prefs));
      const auto& mode = *effective.FindString("startupMode");
      startup->type = mode == "continue" ? SessionStartupPref::LAST : SessionStartupPref::DEFAULT;
      if (mode == "custom" || mode == "blank") {
        const auto address = PreferredPage(effective, "startupMode", "startupUrl", false);
        if (IsAruniHome(address) || SessionStartupPref::URLsAreManaged(profile_prefs)) {
          fail("The startup address is invalid or managed by policy");
          return;
        }
        startup->type = SessionStartupPref::URLS;
        startup->urls = {address};
      }
    }
    {
      ScopedDictPrefUpdate update(profile_prefs, kSettingsPref);
      for (const auto item : payload.GetDict()) {
        if (item.first != "downloadPath" && item.first != "askDownloadLocation" &&
            item.first != "saveHistory" && item.first != "startupMode") {
          update->Set(item.first, item.second.Clone());
        }
      }
    }
    if ((payload.GetDict().FindString("homeMode") ||
         payload.GetDict().FindString("homeUrl")) &&
        !browser_->GetProfile()->IsOffTheRecord() &&
        !profile_prefs->IsManagedPreference(prefs::kHomePage) &&
        !profile_prefs->IsManagedPreference(prefs::kHomePageIsNewTabPage)) {
      const auto address = PreferredPage(Settings(), "homeMode", "homeUrl",
                                         false);
      profile_prefs->SetBoolean(prefs::kHomePageIsNewTabPage,
                                IsAruniHome(address));
      if (!IsAruniHome(address)) {
        profile_prefs->SetString(prefs::kHomePage, address.spec());
      }
    }
    if (download_path) {
      for (const char* key : {prefs::kDownloadDefaultDirectory, prefs::kSaveFileDefaultDirectory}) {
        if (profile_prefs->IsManagedPreference(key)) continue;
        if (download_path->empty()) profile_prefs->ClearPref(key);
        else profile_prefs->SetFilePath(key, *download_path);
      }
    }
    if (prompt_for_download) profile_prefs->SetBoolean(prefs::kPromptForDownload, *prompt_for_download);
    if (save_history) profile_prefs->SetBoolean(prefs::kSavingBrowserHistoryDisabled, !*save_history);
    if (startup) SessionStartupPref::SetStartupPref(profile_prefs, *startup);
    if (payload.GetDict().FindString("searchEngine")) SyncSelectedSearchEngine();
    ok(base::Value(Settings())); return;
  }
  if (action == "browser.vision.resource") {
    static constexpr auto kResources = base::MakeFixedFlatMap<std::string_view, int>({
        {"qr-engine", IDR_WEBUI_BROWSER_ARUNI_THIRD_PARTY_VISION_ZXING_READER_WASM},
        {"ocr-eng", IDR_WEBUI_BROWSER_ARUNI_THIRD_PARTY_VISION_LANG_ENG_TRAINEDDATA_GZ},
        {"ocr-rus", IDR_WEBUI_BROWSER_ARUNI_THIRD_PARTY_VISION_LANG_RUS_TRAINEDDATA_GZ},
    });
    const auto found = payload.is_string() ? kResources.find(payload.GetString())
                                          : kResources.end();
    if (found == kResources.end()) {
      fail("Unknown local vision resource");
      return;
    }
    const auto data =
        ui::ResourceBundle::GetSharedInstance().LoadDataResourceString(found->second);
    if (data.empty()) {
      fail("Local vision resource unavailable");
      return;
    }
    Reply(id, true, base::Value(base::Base64Encode(data)));
    return;
  }
  if (action == "browser.vision.capture") {
    if (!active) {
      fail("No visible page");
      return;
    }
    CaptureVisionRegion(active);
    ok();
    return;
  }
  if (action == "browser.newTab") {
    const auto url = PreferredPage(Settings(), "newTabMode", "newTabUrl",
                                   browser_->GetProfile()->IsOffTheRecord());
    if (IsAruniHome(url)) {
      chrome::ExecuteCommand(browser_, IDC_NEW_TAB);
    } else {
      NavigateParams params(browser_, url, ui::PAGE_TRANSITION_AUTO_TOPLEVEL);
      params.disposition = WindowOpenDisposition::kNewForegroundTab;
      Navigate(&params);
    }
    ok();
    return;
  }
  if (action == "browser.home" && active) {
    Reply(id, true, base::Value());
    chrome::ExecuteCommand(browser_, IDC_HOME);
    return;
  }
  if (action == "browser.newWindow") {
    if (!chrome::IsCommandEnabled(browser_, IDC_NEW_WINDOW)) {
      fail("A new window is unavailable");
      return;
    }
    ok();
    chrome::ExecuteCommand(browser_, IDC_NEW_WINDOW);
    return;
  }
  if (action == "browser.newIncognito") {
    chrome::NewIncognitoWindow(browser_->GetProfile()); ok(); return;
  }
  if (action == "browser.profile.create") {
    auto* manager = g_browser_process->profile_manager();
    if (!manager || browser_->GetProfile()->IsOffTheRecord() ||
        !profiles::IsProfileCreationAllowed()) {
      fail("Profile creation is unavailable in this window");
      return;
    }
    const auto name = payload.is_string()
                          ? base::TrimWhitespaceASCII(payload.GetString(), base::TRIM_ALL)
                          : std::string_view();
    if (name.empty()) {
      fail("Enter a profile name");
      return;
    }
    ProfileManager::CreateMultiProfileAsync(
        base::UTF8ToUTF16(name),
        manager->GetProfileAttributesStorage().ChooseAvatarIconIndexForNewProfile(),
        /*is_hidden=*/false,
        base::BindOnce([](base::WeakPtr<AruniMessageHandler> self,
                          base::Value request_id, Profile* profile) {
          if (!self) {
            return;
          }
          if (!profile) {
            self->Reply(request_id, false, base::Value("Profile could not be created"));
            return;
          }
          self->Reply(request_id, true,
                      base::Value(profile->GetPath().BaseName().AsUTF8Unsafe()));
          profiles::SwitchToProfile(profile->GetPath(), /*always_create=*/false);
        }, weak_factory_.GetWeakPtr(), id.Clone()));
    return;
  }
  if (action == "browser.profile.switch") {
    if (!payload.is_string() || browser_->GetProfile()->IsOffTheRecord()) {
      fail("Profile switching is unavailable in this window");
      return;
    }
    for (const auto* entry : VisibleProfiles()) {
      const auto path = entry->GetPath();
      if (!entry->IsOmitted() &&
          path.BaseName().AsUTF8Unsafe() == payload.GetString()) {
        profiles::SwitchToProfile(
            path, false,
            base::BindOnce([](base::WeakPtr<AruniMessageHandler> self,
                              base::Value request_id,
                              BrowserWindowInterface* window) {
              if (self) {
                self->Reply(request_id, window != nullptr,
                            window ? base::Value() : base::Value("Profile could not be opened"));
              }
            }, weak_factory_.GetWeakPtr(), id.Clone()));
        return;
      }
    }
    fail("Unknown Aruni profile");
    return;
  }
  if (action == "browser.profile.delete") {
    auto* manager = g_browser_process->profile_manager();
    auto* active_profile = browser_->GetProfile();
    if (!manager || !payload.is_string() || active_profile->IsOffTheRecord() ||
        !profiles::IsMultipleProfilesEnabled()) {
      fail("Profile removal is unavailable in this window");
      return;
    }
    const auto entries = VisibleProfiles();
    size_t visible_count = 0;
    base::FilePath target;
    for (const auto* entry : entries) {
      if (entry->IsOmitted()) {
        continue;
      }
      ++visible_count;
      const auto path = entry->GetPath();
      if (path.BaseName().AsUTF8Unsafe() == payload.GetString()) {
        target = path;
      }
    }
    if (target.empty() || target == active_profile->GetPath() ||
        visible_count < 2) {
      fail("Select an inactive profile and keep at least one profile");
      return;
    }
    // The settings dialog confirms removal before this request. Chromium
    // closes the target profile's windows and handles its directory cleanup.
    ok();
    manager->GetDeleteProfileHelper().MaybeScheduleProfileForDeletion(
        target, base::BindOnce([](Profile*) {}),
        ProfileMetrics::DELETE_PROFILE_SETTINGS);
    return;
  }
  if (action == "browser.settings.openWindow") {
    if (!payload.is_none() && !payload.is_string()) {
      fail("Invalid settings section");
      return;
    }
    const std::string_view section =
        payload.is_string() ? payload.GetString() : std::string_view();
    int command = IDC_OPTIONS;
    if (section == "bookmarks") {
      command = IDC_SHOW_BOOKMARK_MANAGER;
    } else if (section == "extensions") {
      command = IDC_MANAGE_EXTENSIONS;
    } else if (section == "downloads") {
      command = IDC_SHOW_DOWNLOADS;
    } else if (section == "passwords") {
      command = IDC_SHOW_PASSWORD_MANAGER;
    } else if (section == "import") {
      command = IDC_IMPORT_SETTINGS;
    } else if (section == "vpn") {
      fail("The Aruni VPN settings panel is unavailable");
      return;
    }
    if (!chrome::IsCommandEnabled(browser_, command)) {
      fail("Settings are unavailable in this window");
      return;
    }
    ok();
    chrome::ExecuteCommand(browser_, command);
    return;
  }
#if BUILDFLAG(IS_WIN)
  if (action.starts_with("settings.history.cleanup.")) {
    auto* profile = browser_->GetProfile();
    if (profile->IsOffTheRecord()) {
      fail("Browsing data cleanup is unavailable");
      return;
    }
    auto& cleanup = AruniHistoryCleanup::For(profile);
    if (action == "settings.history.cleanup.read") {
      ok(base::Value(cleanup.Read()));
    } else if (action == "settings.history.cleanup.save" && payload.is_dict() &&
               cleanup.Save(payload.GetDict())) {
      ok(base::Value(cleanup.Read()));
    } else if (action == "settings.history.cleanup.run" && payload.is_bool() &&
               payload.GetBool()) {
      cleanup.Run(base::BindOnce(
          [](base::WeakPtr<AruniMessageHandler> self, base::Value id, bool result) {
            if (self) self->Reply(id, result, result ? base::Value()
                : base::Value("Could not clear selected browsing data"));
          }, weak_factory_.GetWeakPtr(), id.Clone()));
    } else {
      fail("Invalid browsing data cleanup request");
    }
    return;
  }
  if (action == "settings.history.query" || action == "settings.history.remove" ||
      action == "settings.history.clear") {
    auto* profile = browser_->GetProfile();
    auto* history = profile->IsOffTheRecord() ? nullptr :
        HistoryServiceFactory::GetForProfile(profile, ServiceAccessType::EXPLICIT_ACCESS);
    if (!history || !payload.is_dict()) {
      fail("History is unavailable");
      return;
    }
    const auto& options = payload.GetDict();
    if (action == "settings.history.query") {
      const auto* search = options.FindString("search");
      history::QueryOptions query;
      query.max_count = 80;
      query.duplicate_policy = history::QueryOptions::KEEP_ALL_DUPLICATES;
      history->QueryHistory(
          search ? base::UTF8ToUTF16(search->substr(0, 2048)) : std::u16string(), query,
          base::BindOnce([](base::WeakPtr<AruniMessageHandler> self, base::Value id,
                            history::QueryResults results) {
            if (!self) return;
            base::ListValue rows;
            for (const auto& visit : results) {
              if (!visit.url().SchemeIsHTTPOrHTTPS() || visit.url().has_username() ||
                  visit.url().has_password()) continue;
              base::DictValue row;
              row.Set("url", visit.url().spec());
              row.Set("title", visit.title());
              row.Set("visited", visit.visit_time().InMillisecondsFSinceUnixEpochIgnoringNull());
              row.Set("stamp", base::NumberToString(
                  visit.visit_time().ToDeltaSinceWindowsEpoch().InMicroseconds()));
              rows.Append(std::move(row));
            }
            self->Reply(id, true, base::Value(std::move(rows)));
          }, weak_factory_.GetWeakPtr(), id.Clone()), &history_queries_);
      return;
    }
    if (!profile->GetPrefs()->GetBoolean(prefs::kAllowDeletingBrowserHistory)) {
      fail("Deleting browser history is disabled");
      return;
    }
    base::Time begin, end;
    std::set<GURL> urls;
    if (action == "settings.history.remove") {
      const auto* address = options.FindString("url");
      const auto* stamp = options.FindString("stamp");
      const GURL url(address ? *address : "");
      int64_t micros = 0;
      if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS() || !stamp ||
          !base::StringToInt64(*stamp, &micros) || micros <= 0 ||
          micros >= base::Time::Now().ToDeltaSinceWindowsEpoch().InMicroseconds()) {
        fail("Invalid history visit");
        return;
      }
      urls.insert(url);
      begin = base::Time::FromDeltaSinceWindowsEpoch(base::Microseconds(micros));
      end = begin + base::Microseconds(1);
    } else {
      const auto* range = options.FindString("range");
      end = base::Time::Now();
      if (range && *range == "hour") begin = end - base::Hours(1);
      else if (range && *range == "day") begin = end - base::Days(1);
      else if (range && *range == "week") begin = end - base::Days(7);
      else if (range && *range == "month") begin = end - base::Days(28);
      else if (!range || *range != "all") {
        fail("Invalid history time range");
        return;
      } else {
        end = base::Time();
      }
    }
    history->ExpireHistoryBetween(
        urls, std::nullopt, begin, end, /*user_initiated=*/true,
        base::BindOnce([](base::WeakPtr<AruniMessageHandler> self, base::Value id) {
          if (self) self->Reply(id, true, base::Value());
        }, weak_factory_.GetWeakPtr(), id.Clone()), &history_queries_);
    return;
  }
  if (action == "browser.history.open") {
    const GURL url(payload.is_bool() && payload.GetBool()
                       ? "chrome://history/aruni/history.html?clear"
                       : "chrome://history/aruni/history.html");
    NavigateParams params(browser_, url, ui::PAGE_TRANSITION_AUTO_TOPLEVEL);
    params.disposition = WindowOpenDisposition::kSingletonTab;
    Navigate(&params);
    ok();
    return;
  }
#endif
  if (action == "browser.openTab") {
    const auto* options = payload.GetIfDict();
    const auto* address = options ? options->FindString("url") : nullptr;
    const GURL url(address ? *address : "");
    if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS() || url.has_username() ||
        url.has_password()) {
      fail("Enter an HTTP or HTTPS address");
      return;
    }
    NavigateParams params(browser_, url, ui::PAGE_TRANSITION_LINK);
    params.disposition = options->FindBool("background").value_or(false)
                             ? WindowOpenDisposition::kNewBackgroundTab
                             : WindowOpenDisposition::kNewForegroundTab;
    Navigate(&params);
    ok();
    return;
  }
  if (action == "browser.settings.service") {
    if (!payload.is_string()) { fail("Invalid request"); return; }
    const auto& op = payload.GetString();
    if (op != "metrics" && op != "disk" && op != "check" &&
        op != "download" && op != "progress" && op != "install") {
      fail("Invalid operation");
      return;
    }
#if BUILDFLAG(IS_WIN)
    if (op != "metrics" && op != "disk" && AruniUpdateSession::HasUpdater()) {
      static base::NoDestructor<AruniUpdateSession> updates;
      ok(base::Value(updates->Perform(op)));
      return;
    }
#endif
    base::CommandLine command(base::PathService::CheckedGet(base::DIR_EXE)
                                  .AppendASCII("aruni-settings.exe"));
    command.AppendArg(op);
    command.AppendArg(base::NumberToString(base::GetCurrentProcId()));
    command.AppendArg(kAruniVersion);
    command.AppendArgPath(base::PathService::CheckedGet(chrome::DIR_USER_DATA));
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE, {base::MayBlock(), base::WithBaseSyncPrimitives(),
                    base::TaskPriority::USER_VISIBLE},
        base::BindOnce([](base::CommandLine cmd) {
          std::string output;
          if (!base::GetAppOutput(cmd, &output)) {
            return base::Value(base::DictValue().Set(
                "error", "Could not run aruni-settings.exe"));
          }
          auto result = base::JSONReader::Read(output, base::JSON_PARSE_RFC);
          if (!result || !result->is_dict()) {
            return base::Value(base::DictValue().Set(
                "error", "Invalid response from aruni-settings.exe"));
          }
          return std::move(*result);
        }, std::move(command)),
        base::BindOnce([](base::WeakPtr<AruniMessageHandler> self,
                          base::Value request_id, bool install, base::Value result) {
          if (!self) return;
          const bool quit = install && result.is_dict() &&
              result.GetDict().FindBool("launched").value_or(false);
          self->Reply(request_id, !result.is_none(), std::move(result));
          if (quit) chrome::AttemptExit();
        }, weak_factory_.GetWeakPtr(), id.Clone(), op == "install"));
    return;
  }
  if (action == "browser.performance.optimize") {
    SyncBackgroundTabs(true);
    ok(base::Value(Snapshot()));
    return;
  }
  if (action == "browser.detachTab") {
    const int index = IndexForId(payload);
    if (index < 0) {
      fail("Unknown tab in this window");
      return;
    }
#if BUILDFLAG(IS_WIN)
    POINT cursor{};
    if (::GetCursorPos(&cursor)) {
      const HWND hit = ::GetAncestor(::WindowFromPoint(cursor), GA_ROOT);
      BrowserWindowInterface* destination = nullptr;
      if (hit) {
        ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
            [&](BrowserWindowInterface* candidate) {
              if (candidate == browser_ || candidate->GetProfile() != browser_->GetProfile() ||
                  candidate->GetType() != BrowserWindowInterface::TYPE_NORMAL) {
                return true;
              }
              auto* window = WebUIBrowserWindow::FromBrowser(candidate);
              if (!window || views::HWNDForNativeWindow(window->GetNativeWindow()) != hit) {
                return true;
              }
              destination = candidate;
              return false;
            });
      }
      if (destination) {
        ok();
        chrome::MoveTabsToExistingWindow(browser_, destination, {index});
        return;
      }
    }
#endif
    if (!chrome::CanMoveTabsToNewWindow(browser_, {index})) {
      fail("This tab cannot move to a new window");
      return;
    }
    ok();
    chrome::MoveTabsToNewWindow(browser_, {index});
    return;
  }
  if (action == "browser.reorderTab") {
    const auto* request = payload.GetIfDict();
    const auto* source = request ? request->Find("id") : nullptr;
    const auto* target = request ? request->Find("target") : nullptr;
    const int from = source ? IndexForId(*source) : -1;
    const int to = target ? IndexForId(*target) : -1;
    if (from < 0 || to < 0 || model->IsTabPinned(from) != model->IsTabPinned(to)) {
      fail("Invalid tab move in this window");
      return;
    }
    if (from != to)
      model->MoveWebContentsAt(from, to, /*select_after_move=*/false);
    ok();
    return;
  }
  if (action == "browser.switchTab" || action == "browser.closeTab" ||
      action == "browser.pinTab" || action == "browser.tab.audio") {
    const int index = IndexForId(payload);
    if (index < 0) { fail("Unknown tab in this window"); return; }
    if (action == "browser.switchTab") model->ActivateTabAt(index);
    else if (action == "browser.pinTab") model->SetTabPinned(index, !model->IsTabPinned(index));
    else if (action == "browser.tab.audio") {
      auto* contents = model->GetWebContentsAt(index);
      contents->SetAudioMuted(!contents->IsAudioMuted());
    } else {
      // Closing the final tab can destroy this handler. Do not use it afterwards.
      Reply(id, true, base::Value());
      model->CloseWebContentsAt(index, TabCloseTypes::CLOSE_USER_GESTURE | TabCloseTypes::CLOSE_CREATE_HISTORICAL_TAB);
      return;
    }
    ok(); return;
  }
  if (action == "browser.bookmarks.get" || action == "browser.bookmarks.add" ||
      action == "browser.bookmarks.remove" ||
      action == "browser.bookmarks.change") {
    auto* bookmark_model = BookmarkModelFor(browser_->GetProfile());
    if (action == "browser.bookmarks.get") {
      ok(base::Value(ReadBookmarks(bookmark_model)));
      return;
    }
    if (!bookmark_model) {
      fail("The bookmark model is unavailable for this profile");
      return;
    }
    if (action == "browser.bookmarks.change") {
      auto result = payload.is_dict()
                        ? ChangeBookmark(*bookmark_model, payload.GetDict())
                        : base::Value();
      if (result.is_none()) {
        fail("Invalid bookmark change");
      } else {
        ok(std::move(result));
      }
      return;
    }
    const auto* bar = bookmark_model->bookmark_bar_node();
    if (action == "browser.bookmarks.add") {
      if (active && active->GetLastCommittedURL().SchemeIsHTTPOrHTTPS() &&
          bookmark_model->GetNodesByURL(active->GetLastCommittedURL()).empty()) {
        bookmark_model->AddNewURL(bar, bar->children().size(), active->GetTitle(),
                                  active->GetLastCommittedURL());
      }
    } else {
      const auto* node = payload.is_int() ? FindBookmark(*bookmark_model, payload.GetInt())
                                          : nullptr;
      if (!node) {
        fail("Unknown bookmark");
        return;
      }
      bookmark_model->Remove(node, bookmarks::metrics::BookmarkEditSource::kUser,
                             FROM_HERE);
    }
    ok(base::Value(ReadBookmarks(bookmark_model)));
    return;
  }
  if (action == "browser.navigate" || action == "browser.bookmarks.open") {
    if (!active || !payload.is_string()) { fail("Missing address or active tab"); return; }
    const auto text = base::TrimWhitespaceASCII(payload.GetString(), base::TRIM_ALL);
    if (text.empty()) { fail("Enter an address or search query"); return; }
    const auto settings = Settings();
    url::Parsed parts;
    const auto scheme = url_formatter::SegmentURL(text, &parts);
    if (parts.scheme.is_valid() && scheme != "http" && scheme != "https" &&
        scheme != "about") {
      fail("Executable, local-file and privileged schemes are not accepted"); return;
    }
    GURL url = url_formatter::FixupURL(std::string(text));
    if (!parts.scheme.is_valid() && !LooksLikeWebAddress(text, url)) {
      auto prefix = SearchPrefix(*settings.FindString("searchEngine"));
      if (prefix.empty()) prefix = SearchPrefix("google");
      url = GURL(base::StrCat({prefix, base::EscapeQueryParamValue(text, true)}));
    }
    if (!url.is_valid() || (!url.SchemeIsHTTPOrHTTPS() && !url.SchemeIs("about"))) {
      fail("Only HTTP(S) and about: navigation are currently implemented"); return;
    }
    const GURL& opened = active->GetLastCommittedURL();
    if (*settings.FindString("addressOpenMode") == "newIfOccupied" &&
        !opened.is_empty() && opened.spec() != "about:blank" &&
        opened.spec() != "chrome://newtab/" && opened.spec() != "chrome://new-tab-page/") {
      NavigateParams params(browser_, url, ui::PAGE_TRANSITION_TYPED);
      params.disposition = WindowOpenDisposition::kNewForegroundTab;
      Navigate(&params);
    } else {
      active->GetController().LoadURL(url, content::Referrer(), ui::PAGE_TRANSITION_TYPED, "");
    }
    ok(); return;
  }
  if (action == "browser.back" && active) {
    if (active->GetController().CanGoBack()) active->GetController().GoBack();
    ok(); return;
  }
  if (action == "browser.find") {
    const auto* options = payload.GetIfDict();
    const auto* query = options ? options->FindString("text") : nullptr;
    auto* helper = active ? find_in_page::FindTabHelper::FromWebContents(active) : nullptr;
    if (!helper || !query) {
      fail("Find in page is unavailable");
      return;
    }
    if (query->empty()) {
      helper->StopFinding(find_in_page::SelectionAction::kClear);
    } else {
      helper->StartFinding(base::UTF8ToUTF16(*query),
                           options->FindBool("forward").value_or(true),
                           /*case_sensitive=*/false, /*find_match=*/true);
    }
    ok();
    return;
  }
  if (action == "browser.reload" && active) {
    if (active->IsLoading()) active->Stop();
    else active->GetController().Reload(content::ReloadType::NORMAL, true);
    ok(); return;
  }
  if (action == "browser.toggleSidebar") {
    sidebar_visible_ = !sidebar_visible_; ok(); return;
  }
  if (action == "browser.overview") {
    if (!payload.is_bool()) {
      fail("Tab overview visibility must be a boolean");
      return;
    }
    overview_visible_ = payload.GetBool();
    overview_prewarm_ = false;
    overview_prewarm_timer_.Stop();
    // Aruni: thumbnails arrive one by one; batch them past the open animation.
    if (overview_visible_) overview_opened_at_ = base::TimeTicks::Now();
    else overview_thumbnail_timer_.Stop();
    SyncOverviewThumbnails();
    ok();
    return;
  }
  if (action == "browser.tabPreview") {
    // Aruni: hover preview of an inactive tab. Subscribing to the tab's ThumbnailImage is what
    // makes ThumbnailTabHelper keep a background capture, exactly like Chromium's tab hover card.
    // A reply carries the current JPEG data URL (empty until a frame exists); no state push.
    const std::string* want = payload.GetIfString();
    if (!want || want->empty()) {
      tab_preview_ = OverviewThumbnail();
      tab_preview_id_.clear();
      Reply(id, true, base::Value(base::DictValue()));
      return;
    }
    if (tab_preview_id_ != *want) {
      tab_preview_ = OverviewThumbnail();
      tab_preview_id_.clear();
      auto* tab_model = browser_->GetTabStripModel();
      for (int index = 0; index < tab_model->count(); ++index) {
        auto* tab = tab_model->GetTabAtIndex(index);
        if (index == tab_model->active_index() || Id(tab) != *want) continue;
        if (auto* helper = ThumbnailTabHelper::From(tab)) {
          tab_preview_id_ = *want;
          tab_preview_title_ = base::UTF16ToUTF8(tab->GetContents()->GetTitle());
          tab_preview_host_ = tab->GetContents()->GetVisibleURL().GetHost();
          tab_preview_.source = helper->thumbnail();
          tab_preview_.subscription = tab_preview_.source->Subscribe();
          tab_preview_.subscription->SetCompressedImageCallback(base::BindRepeating(
              &AruniMessageHandler::OnTabPreviewThumbnail, weak_factory_.GetWeakPtr(), *want));
          tab_preview_.source->RequestCompressedThumbnailData();
        }
        break;
      }
    }
    base::DictValue preview;
    preview.Set("image", tab_preview_.url);
    preview.Set("title", tab_preview_title_);
    preview.Set("host", tab_preview_host_);
    Reply(id, true, base::Value(std::move(preview)));
    return;
  }
  if (action == "browser.overview.prewarm") {
    // Aruni: warm the first thumbnail capture/encode/draw while the overview is hidden.
    if (!overview_visible_ && !overview_prewarm_) {
      overview_prewarm_ = true;
      overview_opened_at_ = base::TimeTicks::Now();
      SyncOverviewThumbnails();
      overview_prewarm_timer_.Start(FROM_HERE, base::Seconds(4), base::BindOnce(
          [](base::WeakPtr<AruniMessageHandler> self) {
            if (!self || !self->overview_prewarm_) return;
            self->overview_prewarm_ = false;
            self->SyncOverviewThumbnails();
            self->ScheduleState();
          }, weak_factory_.GetWeakPtr()));
    }
    ok();
    return;
  }
  if (action == "browser.bookmarks.sidebar") {
    if (!payload.is_bool()) {
      fail("Bookmark sidebar visibility must be a boolean");
      return;
    }
    bookmarks_sidebar_visible_ = payload.GetBool();
    ok();
    return;
  }
  if (action == "browser.bookmarks.auto" && payload.is_bool()) {
    bookmarks_auto_visible_ = payload.GetBool();
    ok();
    return;
  }
  if (action == "window.close" || action == "window.minimize" || action == "window.maximize") {
    auto* window = WebUIBrowserWindow::FromBrowser(browser_);
    if (!window) { fail("No browser window"); return; }
    Reply(id, true, base::Value());
    if (action == "window.close") window->Close();
    else if (action == "window.minimize") window->Minimize();
    else {
      if (window->IsMaximized()) window->Restore();
      else window->Maximize();
      ScheduleState();
    }
    return;
  }
  if (action == "browser.setSuggestionsHeight" || action == "browser.popover" ||
      action == "window.captionBounds") {
    // Chromium owns content geometry. These legacy sizing hints have no effect.
    Reply(id, true, base::Value()); return;
  }
  fail("Action is not yet implemented in the Chromium port");
}

void AruniMessageHandler::OnTabStripModelChanged(
    TabStripModel*, const TabStripModelChange&, const TabStripSelectionChange&) {
  const auto closed = [&](const auto& entry) {
    return IndexForId(base::Value(entry.first)) < 0;
  };
  std::erase_if(translation_sessions_, closed);
  std::erase_if(private_translation_settings_, closed);
  std::erase_if(reader_sessions_, closed);
  std::erase_if(cosmetic_documents_, closed);
  std::erase_if(background_tabs_, closed);
  SyncOverviewThumbnails();
  ScheduleState();
}
void AruniMessageHandler::OnTabChangedAt(tabs::TabInterface*, TabChangeType) {
  SyncOverviewThumbnails();
  ScheduleState();
}

void AruniMessageHandler::BookmarkModelChanged() {
  ScheduleState();
}

void AruniMessageHandler::BookmarkNodeFaviconChanged(const bookmarks::BookmarkNode*) {
  ScheduleState();
}

void AruniMessageHandler::BookmarkModelBeingDeleted() {
  bookmarks_observer_.Reset();
}

void AruniMessageHandler::ReadingListModelLoaded(const ReadingListModel*) {
  reading_list_pending_ = true;
  ScheduleUpdate();
}

void AruniMessageHandler::ReadingListDidApplyChanges(ReadingListModel* model) {
  ReadingListModelLoaded(model);
}

void AruniMessageHandler::ReadingListModelBeingShutdown(const ReadingListModel*) {
  reading_observer_.Reset();
  reading_list_pending_ = false;
}
void AruniMessageHandler::FileSelected(const ui::SelectedFileInfo& file, int index) {
  file_dialog_.reset();
  auto id = std::move(file_dialog_request_);
  file_dialog_request_ = base::Value();
  const bool export_bookmarks = std::exchange(exporting_bookmarks_, false);
  auto import_kind = std::exchange(picking_import_file_kind_, std::string());
  if (id.is_none()) return;
  if (import_kind == "portable") {
    const auto path = file.path();
    base::FilePath firefox_application;
    if (import_sources_ && !import_catalog_loading_) {
      for (size_t i = 0; i < import_sources_->count(); ++i) {
        const auto& source = import_sources_->GetSourceProfileAt(i);
        if (source.importer_type == user_data_importer::TYPE_FIREFOX && !source.app_path.empty()) {
          firefox_application = source.app_path;
          break;
        }
      }
    }
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
        base::BindOnce(&DiscoverPortableProfiles, path, std::move(firefox_application)),
        base::BindOnce([](base::WeakPtr<AruniMessageHandler> self, base::Value id,
                          std::vector<user_data_importer::SourceProfile> sources) {
          if (!self) return;
          if (sources.empty()) {
            self->Reply(id, false, base::Value("No supported profile data was found in the selected folder"));
            return;
          }
          base::ListValue profiles;
          const auto locale = g_browser_process->GetApplicationLocale();
          auto& known = self->import_portable_profiles_;
          for (auto& source : sources) {
            const auto prior = std::ranges::find_if(known, [&](const auto& entry) {
              return entry.second.source_path == source.source_path;
            });
            if (prior == known.end() && known.size() >= 256) continue;
            source.locale = locale;
            auto token = prior == known.end()
                ? "portable:" + base::NumberToString(++self->import_file_generation_)
                : prior->first;
            base::DictValue selection;
            selection.Set("id", token);
            selection.Set("name", source.profile);
            known.insert_or_assign(token, std::move(source));
            profiles.Append(std::move(selection));
          }
          if (profiles.empty()) {
            self->Reply(id, false, base::Value("Too many folders selected in this window"));
            return;
          }
          auto result = profiles.front().GetDict().Clone();
          result.Set("profiles", std::move(profiles));
          self->Reply(id, true, base::Value(std::move(result)));
        }, weak_factory_.GetWeakPtr(), std::move(id)));
    return;
  }
  if (!import_kind.empty()) {
    Reply(id, true, base::Value(RegisterImportFile(import_kind, file.path())));
    return;
  }
  if (!export_bookmarks) {
    Reply(id, true, base::Value(file.path().AsUTF8Unsafe()));
    return;
  }
  bookmark_html_writer::WriteBookmarks(browser_->GetProfile(), file.path(),
      base::BindPostTaskToCurrentDefault(base::BindOnce(
          [](base::WeakPtr<AruniMessageHandler> self, base::Value id, bookmark_html_writer::Result result) {
            if (!self) return;
            const bool success = result == bookmark_html_writer::Result::kSuccess;
            self->Reply(id, success, success ? base::Value() : base::Value("Could not write the bookmarks file"));
          }, weak_factory_.GetWeakPtr(), std::move(id))));
}

void AruniMessageHandler::FileSelectionCanceled() {
  file_dialog_.reset();
  exporting_bookmarks_ = false;
  picking_import_file_kind_.clear();
  if (!file_dialog_request_.is_none()) {
    Reply(file_dialog_request_, true, base::Value(""));
    file_dialog_request_ = base::Value();
  }
}

void AruniMessageHandler::OnBrowsingDataRemoverDone(uint64_t failed_data_types) {
  site_removal_.Reset();
  auto request = std::move(site_removal_request_);
  site_removal_request_ = base::Value();
  if (request.is_none()) return;
  if (failed_data_types) {
    Reply(request, false, base::Value("Some data could not be removed"));
    return;
  }
  base::DictValue result;
  result.Set("cleared", true);
  Reply(request, true, base::Value(std::move(result)));
}
void AruniMessageHandler::SyncOverviewThumbnails() {
  if (!overview_visible_ && !overview_prewarm_) {
    overview_thumbnails_.clear();
    return;
  }
  std::set<std::string> active_ids;
  auto* model = browser_->GetTabStripModel();
  for (int index = 0; index < model->count(); ++index) {
    auto* tab = model->GetTabAtIndex(index);
    auto* helper = ThumbnailTabHelper::From(tab);
    if (!helper) {
      continue;
    }
    const auto id = Id(tab);
    active_ids.insert(id);
    auto& thumbnail = overview_thumbnails_[id];
    auto source = helper->thumbnail();
    if (thumbnail.source == source) {
      continue;
    }
    thumbnail.url.clear();
    thumbnail.subscription.reset();
    thumbnail.source = std::move(source);
    thumbnail.subscription = thumbnail.source->Subscribe();
    thumbnail.subscription->SetCompressedImageCallback(base::BindRepeating(
        &AruniMessageHandler::OnOverviewThumbnail, weak_factory_.GetWeakPtr(), id));
    thumbnail.source->RequestCompressedThumbnailData();
  }
  std::erase_if(overview_thumbnails_, [&](const auto& entry) {
    return !active_ids.contains(entry.first);
  });
}

void AruniMessageHandler::OnOverviewThumbnail(
    std::string id, ThumbnailImage::CompressedThumbnailData image) {
  const auto thumbnail = overview_thumbnails_.find(id);
  if (thumbnail == overview_thumbnails_.end()) {
    return;
  }
  thumbnail->second.url = image && !image->data.empty()
                      ? base::StrCat({"data:image/jpeg;base64,",
                                     base::Base64Encode(base::span(image->data))})
                      : std::string();
  // Aruni: one state push per batch instead of one per tab (each push is a full UI re-render).
  if (overview_thumbnail_timer_.IsRunning()) return;
  const base::TimeDelta delay = std::max(base::Milliseconds(40),
      overview_opened_at_ + base::Milliseconds(280) - base::TimeTicks::Now());
  overview_thumbnail_timer_.Start(FROM_HERE, delay,
      base::BindOnce(&AruniMessageHandler::ScheduleState, weak_factory_.GetWeakPtr()));
}
void AruniMessageHandler::OnTabPreviewThumbnail(
    std::string id, ThumbnailImage::CompressedThumbnailData image) {
  if (id != tab_preview_id_) return;
  tab_preview_.url = image && !image->data.empty()
                         ? base::StrCat({"data:image/jpeg;base64,",
                                        base::Base64Encode(base::span(image->data))})
                         : std::string();
}
void AruniMessageHandler::OnManagerInitialized(content::DownloadManager*) {
  ScheduleDownloads();
}
void AruniMessageHandler::OnDownloadCreated(content::DownloadManager*,
                                           download::DownloadItem* item) {
  if (item && aruni::IsAiProfile(browser_->GetProfile())) {
    aruni::ApplyAiDownloadFolder(browser_->GetProfile());
    const auto target = item->GetTargetFilePath().AsUTF8Unsafe();
    if (!target.empty() && !aruni::ConfineAiDownloadPath(target)) {
      item->Cancel(true);
    }
  }
  ScheduleDownloads();
}
void AruniMessageHandler::OnDownloadUpdated(content::DownloadManager*,
                                           download::DownloadItem*) {
  ScheduleDownloads();
}
void AruniMessageHandler::OnDownloadRemoved(content::DownloadManager*,
                                           download::DownloadItem*) {
  ScheduleDownloads();
}
void AruniMessageHandler::ScheduleDownloads() {
  downloads_pending_ = true;
  ScheduleUpdate();
}
void AruniMessageHandler::ScheduleState() {
  tab_state_pending_ = true;
  ScheduleUpdate();
}
void AruniMessageHandler::ScheduleUpdate() {
  if (state_pending_ || !IsJavascriptAllowed()) return;
  state_pending_ = true;
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&AruniMessageHandler::SendState,
                                weak_factory_.GetWeakPtr()));
}
void AruniMessageHandler::SendState() {
  state_pending_ = false;
  if (IsJavascriptAllowed()) {
    if (reading_list_pending_) {
      reading_list_pending_ = false;
      web_ui()->CallJavascriptFunctionUnsafe("__aruniEmit", base::Value("readingListChanged"));
    }
    if (tab_state_pending_) {
      tab_state_pending_ = false;
      SyncBackgroundTabs(false);
#if BUILDFLAG(IS_WIN)
      if (!browser_->GetProfile()->IsOffTheRecord()) {
        AruniHistoryCleanup::For(browser_->GetProfile()).Configure();
      }
#endif
      SyncCosmeticFilters();
      SyncImagePreview();
      SyncCookieConsent();
      SyncVideoDocuments();
      // Aruni: many observers schedule identical snapshots (measured 5 of 6
      // pushes unchanged when closing a tab); each one re-rendered the shell.
      base::DictValue snapshot = Snapshot();
      if (!last_sent_state_ || *last_sent_state_ != snapshot) {
        last_sent_state_ = snapshot.Clone();
        web_ui()->CallJavascriptFunctionUnsafe("aruniChromiumState",
                                               base::Value(std::move(snapshot)));
      }
    }
    if (downloads_pending_) {
      downloads_pending_ = false;
      web_ui()->CallJavascriptFunctionUnsafe(
          "__aruniEmit", base::Value("downloads"),
          base::Value(ReadDownloads(downloads_->GetManager())));
    }
  }
}

void AruniMessageHandler::ImportStarted() {}

void AruniMessageHandler::ImportItemStarted(user_data_importer::ImportItem item) {
  for (const auto& [name, flag] : kImportCategories) {
    if (flag == item) import_running_ = std::string(name);
  }
}

void AruniMessageHandler::CancelImportForShutdown() {
  if (import_host_) {
    auto* host = import_host_.get();
    import_host_ = nullptr;
    host->set_observer(nullptr);
    host->Cancel();
  }
  password_importer_.reset();
  import_tabs_parser_.Reset();
  import_password_delegate_.reset();
  pending_firefox_session_.clear();
  pending_firefox_target_.reset();
  import_target_keep_alive_.reset();
  import_history_tracker_.TryCancelAll();
}

void AruniMessageHandler::ImportItemEnded(user_data_importer::ImportItem item) {
  import_completed_ |= item;
  for (const auto& [name, flag] : kImportCategories) {
    if (flag == item) ImportRecord(name, 0, 0, 0);
  }
}

void AruniMessageHandler::ImportRecord(std::string_view key, int imported, int skipped,
                                       int failed, std::string_view status,
                                       std::string_view message) {
  auto* entry = import_report_.EnsureDict(key);
  entry->Set("imported", entry->FindInt("imported").value_or(0) + imported);
  entry->Set("skipped", entry->FindInt("skipped").value_or(0) + skipped);
  entry->Set("failed", entry->FindInt("failed").value_or(0) + failed);
  const auto* previous = entry->FindString("status");
  if (!previous || (status != "ok" && *previous != "error")) entry->Set("status", status);
  if (!message.empty()) entry->Set("message", message);
}

void AruniMessageHandler::ImportHistoryRows(base::WeakPtr<Profile> target, history::URLRows rows,
                                            history::VisitSource source) {
  auto* history = target && !target->GetPrefs()->GetBoolean(prefs::kSavingBrowserHistoryDisabled)
      ? HistoryServiceFactory::GetForProfile(target.get(), ServiceAccessType::EXPLICIT_ACCESS)
      : nullptr;
  if (!history) {
    ImportRecord("history", 0, 0, static_cast<int>(rows.size()), "error",
                 "History is turned off in the destination profile");
    return;
  }
  if (rows.empty()) {
    ImportRecord("history", 0, 0, 0);
    return;
  }
  ++import_pending_writes_;
  history->ScheduleDBTask(FROM_HERE, std::make_unique<AruniHistoryFilterTask>(std::move(rows),
      base::BindOnce([](base::WeakPtr<AruniMessageHandler> self, base::Value request_id,
                        base::WeakPtr<Profile> target, history::VisitSource source,
                        history::URLRows kept, int skipped) {
        if (!self || self->import_request_ != request_id) return;
        auto* history = target ? HistoryServiceFactory::GetForProfile(
            target.get(), ServiceAccessType::EXPLICIT_ACCESS) : nullptr;
        if (history && !kept.empty()) history->AddPagesWithDetails(kept, source);
        self->ImportRecord("history", history ? static_cast<int>(kept.size()) : 0, skipped,
                           history ? 0 : static_cast<int>(kept.size()));
        --self->import_pending_writes_;
        self->AdvanceImport();
      }, weak_factory_.GetWeakPtr(), import_request_.Clone(), target, source)),
      &import_history_tracker_);
}

base::DictValue AruniMessageHandler::RegisterImportFile(const std::string& kind,
                                                        const base::FilePath& path) {
  std::erase_if(import_files_, [&](const auto& entry) {
    return entry.first.starts_with(kind + ":");
  });
  const std::string token = kind + ":" + base::NumberToString(++import_file_generation_);
  import_files_.emplace(token, path);
  base::DictValue selection;
  selection.Set("id", token);
  selection.Set("kind", kind);
  selection.Set("name", path.BaseName().AsUTF8Unsafe());
  return selection;
}

void AruniMessageHandler::ImportPasswordFile(const base::FilePath& path, Profile* target) {
  import_running_ = "passwords";
  import_password_delegate_ = extensions::PasswordsPrivateDelegateFactory::GetForBrowserContext(
      target, /*create=*/true);
  if (!import_password_delegate_) {
    ImportRecord("passwords", 0, 0, 0, "error", "The password manager is unavailable");
    ImportPhaseEnded();
    return;
  }
  import_password_conflicts_ = 0;
  import_password_known_ = 0;
  // Chromium counts identical credentials as imported. Read the CSV first so
  // rows whose site/username already exist can be reported as skipped.
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce([](base::FilePath path) {
        std::string csv;
        if (!base::ReadFileToStringWithMaxSize(path, &csv, 20 * 1024 * 1024)) csv.clear();
        return csv;
      }, path),
      base::BindOnce(&AruniMessageHandler::StartPasswordFileImport, weak_factory_.GetWeakPtr(),
                     import_request_.Clone(), path));
}

void AruniMessageHandler::StartPasswordFileImport(base::Value request_id, base::FilePath path,
                                                   std::string csv) {
  if (import_request_ != request_id || !import_password_delegate_) return;
  import_password_delegate_->GetSavedPasswordsList(base::BindOnce(
      [](base::WeakPtr<AruniMessageHandler> self, base::Value request_id,
         base::FilePath path, std::string csv,
         const extensions::PasswordsPrivateDelegate::UiEntries&) {
        if (!self || self->import_request_ != request_id || !self->import_password_delegate_) return;
        auto* presenter = self->import_password_delegate_->GetSavedPasswordsPresenter();
        if (!presenter) {
          self->import_password_delegate_.reset();
          self->ImportRecord("passwords", 0, 0, 0, "error", "The password manager is unavailable");
          self->ImportPhaseEnded();
          return;
        }
        auto key = [](const GURL& url, std::string_view username) {
          return base::StrCat({url::Origin::Create(url).Serialize(), "\n", username});
        };
        std::set<std::string> existing;
        for (const auto& entry : presenter->GetSavedPasswords())
          existing.insert(key(entry.GetURL(), base::UTF16ToUTF8(entry.username)));
        std::set<std::string> seen;
        if (auto rows = password_manager::CSVPasswordSequence::Create(csv);
            rows.has_value()) {
          while (auto row = rows->NextPassword()) {
            if (row->GetParseStatus() != password_manager::CSVPassword::Status::kOK ||
                !row->GetURL().has_value()) {
              continue;
            }
            const auto id = key(row->GetURL().value(), row->GetUsername());
            if (existing.contains(id) && seen.insert(id).second) {
              ++self->import_password_known_;
            }
          }
        }
        self->password_importer_ = std::make_unique<password_manager::PasswordImporter>(*presenter);
        self->password_importer_->Import(path, password_manager::PasswordForm::Store::kProfileStore,
            base::BindOnce(&AruniMessageHandler::OnPasswordFileImported, self));
      }, weak_factory_.GetWeakPtr(), std::move(request_id), std::move(path), std::move(csv)));
}

void AruniMessageHandler::ImportChromiumProfile(const base::FilePath& directory, Profile* target) {
  struct Data {
    std::optional<base::ListValue> bookmarks;
    std::optional<history::URLRows> history;
    std::optional<std::vector<autofill::AutocompleteEntry>> autocomplete;
    std::optional<ChromiumSessionCommands> session;
  };
  import_running_ = "*";
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce([](base::FilePath directory, uint16_t selected) {
        Data data;
        if (selected & user_data_importer::FAVORITES) data.bookmarks = ReadChromiumBookmarks(directory);
        if (selected & user_data_importer::HISTORY) data.history = ReadChromiumHistory(directory);
        if (selected & user_data_importer::AUTOFILL_FORM_DATA)
          data.autocomplete = ReadChromiumFormValues(directory);
        if (selected & kImportOpenTabs) data.session = ReadChromiumSessionCommands(directory);
        return data;
      }, directory, import_selected_),
      base::BindOnce([](base::WeakPtr<AruniMessageHandler> self, base::Value request_id,
                        base::WeakPtr<Profile> target, Data data) {
        if (!self || self->import_request_ != request_id) return;
        const uint16_t selected = self->import_selected_;
        std::optional<std::vector<GURL>> tabs;
        if (data.session) tabs = ChromiumSessionTabsFromCommands(*data.session);
        if (selected & user_data_importer::HISTORY) {
          if (!data.history) {
            self->ImportRecord("history", 0, 0, 0, "error",
                               "Close the source browser and retry: its history is busy");
          } else {
            self->ImportHistoryRows(target, std::move(*data.history),
                                    history::SOURCE_OS_MIGRATION_IMPORTED);
          }
        }
        if (selected & user_data_importer::AUTOFILL_FORM_DATA) {
          if (!data.autocomplete) {
            self->ImportRecord("autofill", 0, 0, 0, "error",
                               "Close the source browser and retry: its form data is busy");
          } else if (target &&
                     target->GetPrefs()->GetBoolean(autofill::prefs::kAutofillProfileEnabled)) {
            auto writer = base::MakeRefCounted<ProfileWriter>(target.get());
            writer->AddAutocompleteFormDataEntries(*data.autocomplete);
            self->import_completed_ |= user_data_importer::AUTOFILL_FORM_DATA;
            self->ImportRecord("autofill", static_cast<int>(data.autocomplete->size()), 0, 0);
          } else {
            self->ImportRecord("autofill", 0, 0, 0, "error",
                               "Autofill is turned off in the destination profile");
          }
        }
        if ((selected & kImportOpenTabs) && !tabs) {
          self->ImportRecord("tabs", 0, 0, 0, "error", "The source session could not be read");
        }
        if (!(selected & user_data_importer::FAVORITES)) {
          self->FinishChromiumProfileImport(target, std::move(tabs));
          return;
        }
        if (!data.bookmarks) {
          self->ImportRecord("bookmarks", 0, 0, 0, "error", "The bookmarks file could not be read");
          self->FinishChromiumProfileImport(target, std::move(tabs));
          return;
        }
        self->ApplyChromiumBookmarkRows(std::move(request_id), target, std::move(*data.bookmarks),
                                        std::move(tabs), 50);
      }, weak_factory_.GetWeakPtr(), import_request_.Clone(), target->GetWeakPtr()));
}

void AruniMessageHandler::ApplyChromiumBookmarkRows(
    base::Value request_id, base::WeakPtr<Profile> target, base::ListValue rows,
    std::optional<std::vector<GURL>> tabs, int attempts_left) {
  if (import_request_ != request_id) return;
  auto* model = target ? BookmarkModelFor(target.get()) : nullptr;
  if (!model && target && attempts_left > 0) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(FROM_HERE,
        base::BindOnce(&AruniMessageHandler::ApplyChromiumBookmarkRows, weak_factory_.GetWeakPtr(),
                       std::move(request_id), target, std::move(rows), std::move(tabs), attempts_left - 1),
        base::Milliseconds(100));
    return;
  }
  BookmarkImportStats stats;
  if (model && ImportBookmarks(*model, rows, &stats)) {
    import_completed_ |= user_data_importer::FAVORITES;
    ImportRecord("bookmarks", stats.added, stats.skipped, 0);
  } else {
    ImportRecord("bookmarks", 0, 0, CountBookmarkUrls(rows), "error",
                 "The bookmarks could not be added");
  }
  FinishChromiumProfileImport(target, std::move(tabs));
}

void AruniMessageHandler::FinishChromiumProfileImport(
    base::WeakPtr<Profile> target, std::optional<std::vector<GURL>> tabs) {
  if (!(import_selected_ & kImportOpenTabs) || !target || !tabs) {
    ImportEnded();
    return;
  }
  OpenImportedTabs(target->GetPath(), std::move(*tabs), 0);
}

// Opens imported URLs as background tabs, skipping those already open there.
void AruniMessageHandler::OpenImportedTabs(const base::FilePath& target_path,
                                           std::vector<GURL> urls, int skipped) {
  import_running_ = "tabs";
  if (urls.empty()) {
    ImportRecord("tabs", 0, skipped, 0);
    ImportPhaseEnded();
    return;
  }
  profiles::SwitchToProfile(target_path, /*always_create=*/false,
      base::BindOnce([](base::WeakPtr<AruniMessageHandler> self, base::Value request_id,
                        std::vector<GURL> urls, int skipped, BrowserWindowInterface* window) {
        if (!self || self->import_request_ != request_id) return;
        if (!window) {
          self->ImportRecord("tabs", 0, skipped, static_cast<int>(urls.size()), "error",
                             "No window is open for the destination profile");
          self->ImportPhaseEnded();
          return;
        }
        // Skip URLs already open in any normal window of the destination
        // profile, including background tabs that have not committed yet.
        std::set<GURL> open;
        ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
            [&](BrowserWindowInterface* candidate) {
              if (candidate->GetProfile() != window->GetProfile()) return true;
              auto* strip = candidate->GetTabStripModel();
              for (int i = 0; strip && i < strip->count(); ++i) {
                auto* contents = strip->GetWebContentsAt(i);
                if (!contents) continue;
                open.insert(contents->GetVisibleURL());
                open.insert(contents->GetLastCommittedURL());
                auto& controller = contents->GetController();
                if (auto* pending = controller.GetPendingEntry()) open.insert(pending->GetURL());
              }
              return true;
            });
        int imported = 0;
        int failed = 0;
        for (const auto& url : urls) {
          if (!open.insert(url).second) {
            ++skipped;
            continue;
          }
          NavigateParams navigation(window, url, ui::PAGE_TRANSITION_LINK);
          navigation.disposition = WindowOpenDisposition::kNewBackgroundTab;
          Navigate(&navigation);
          if (navigation.navigated_or_inserted_contents) ++imported;
          else ++failed;
        }
        if (imported || !failed) self->import_completed_ |= kImportOpenTabs;
        self->ImportRecord("tabs", imported, skipped, failed,
                           failed ? (imported ? "partial" : "error") : "ok");
        self->ImportPhaseEnded();
      }, weak_factory_.GetWeakPtr(), import_request_.Clone(), std::move(urls), skipped));
}

void AruniMessageHandler::ImportTabsFile(const base::FilePath& path, Profile* target) {
  import_running_ = "tabs";
  import_tabs_parser_ = base::SequenceBound<AruniTabsHtmlParser>(
      base::ThreadPool::CreateSequencedTaskRunner({base::MayBlock(), base::TaskPriority::USER_VISIBLE}));
  import_tabs_parser_.AsyncCall(&AruniTabsHtmlParser::Parse).WithArgs(
      path, base::BindPostTaskToCurrentDefault(base::BindOnce(
          [](base::WeakPtr<AruniMessageHandler> self, base::Value request_id,
             base::FilePath target_path,
             user_data_importer::BookmarkParser::BookmarkParsingResult parsed) {
            if (!self || self->import_request_ != request_id) return;
            self->import_tabs_parser_.Reset();
            if (!parsed) {
              self->ImportRecord("tabs", 0, 0, 0, "error", "The HTML file could not be read");
              self->ImportPhaseEnded();
              return;
            }
            std::vector<GURL> urls;
            std::set<GURL> seen;
            int skipped = 0;
            for (const auto& entry : parsed->bookmarks) {
              if (entry.is_folder) continue;
              if (!entry.url.is_valid() || !entry.url.SchemeIsHTTPOrHTTPS() ||
                  entry.url.has_username() || entry.url.has_password() ||
                  entry.url.spec().size() > 65536 || !seen.insert(entry.url).second) {
                ++skipped;
                continue;
              }
              if (urls.size() == 500) {
                self->ImportRecord("tabs", 0, 0, 0, "error",
                                   "The HTML file contains more than 500 tabs");
                self->ImportPhaseEnded();
                return;
              }
              urls.push_back(entry.url);
            }
            self->OpenImportedTabs(target_path, std::move(urls), skipped);
          }, weak_factory_.GetWeakPtr(), import_request_.Clone(), target->GetPath())));
}

void AruniMessageHandler::OnPasswordFileImported(const password_manager::ImportResults& result) {
  using ImportResults = password_manager::ImportResults;
  if (result.status == ImportResults::CONFLICTS && !result.displayed_entries.empty() &&
      !import_password_conflicts_) {
    // Existing site/username pairs are kept; conflicting rows are skipped.
    import_password_conflicts_ = result.displayed_entries.size();
    password_importer_->ContinueImport({},
        base::BindOnce(&AruniMessageHandler::OnPasswordFileImported, weak_factory_.GetWeakPtr()));
    return;
  }
  const bool success = result.status == ImportResults::SUCCESS;
  const int invalid = static_cast<int>(result.displayed_entries.size());
  if (success) import_completed_ |= user_data_importer::PASSWORDS;
  // Known site/username rows are either conflicts (kept, reported above) or
  // identical credentials that Chromium still counts as imported.
  const int identical = static_cast<int>(import_password_known_ > import_password_conflicts_
      ? import_password_known_ - import_password_conflicts_ : 0);
  const int imported = std::max(0, static_cast<int>(result.number_imported) - identical);
  ImportRecord("passwords", imported,
               static_cast<int>(import_password_conflicts_) +
                   (static_cast<int>(result.number_imported) - imported), invalid,
               success ? (invalid ? "partial" : "ok") : "error",
               success ? std::string_view() : "The CSV file could not be imported");
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(FROM_HERE, base::BindOnce(
      [](base::WeakPtr<AruniMessageHandler> self, base::Value request_id) {
        if (!self || self->import_request_ != request_id) return;
        self->password_importer_.reset();
        self->import_password_delegate_.reset();
        self->ImportPhaseEnded();
      }, weak_factory_.GetWeakPtr(), import_request_.Clone()));
}

void AruniMessageHandler::ImportEnded() {
  import_host_ = nullptr;
  auto firefox_path = std::exchange(pending_firefox_session_, base::FilePath());
  auto firefox_target = std::exchange(pending_firefox_target_, base::WeakPtr<Profile>());
  if (!firefox_path.empty() && firefox_target && !import_cancelled_) {
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
        base::BindOnce(&ReadFirefoxSessionTabs, firefox_path),
        base::BindOnce([](base::WeakPtr<AruniMessageHandler> self, base::Value request_id,
                          base::WeakPtr<Profile> target, std::optional<std::vector<GURL>> urls) {
          if (!self || self->import_request_ != request_id) return;
          if (!target || !urls) {
            self->ImportRecord("tabs", 0, 0, 0, "error", "The source session could not be read");
            self->ImportPhaseEnded();
            return;
          }
          self->OpenImportedTabs(target->GetPath(), std::move(*urls), 0);
        }, weak_factory_.GetWeakPtr(), import_request_.Clone(), firefox_target));
    return;
  }
  ImportPhaseEnded();
}

void AruniMessageHandler::ImportPhaseEnded() {
  import_phase_done_ = true;
  AdvanceImport();
}

// One run is the main source, then an attached password CSV. The reply waits
// for queued history writes so its counts are final.
void AruniMessageHandler::AdvanceImport() {
  if (import_request_.is_none() || !import_phase_done_ || import_pending_writes_ > 0) return;
  if (!import_cancelled_ && !import_csv_attachment_.empty() && import_target_) {
    import_phase_done_ = false;
    ImportPasswordFile(std::exchange(import_csv_attachment_, base::FilePath()),
                       import_target_.get());
    return;
  }
  ReplyImport();
}

void AruniMessageHandler::ReplyImport() {
  import_target_keep_alive_.reset();
  import_csv_attachment_.clear();
  import_running_.clear();
  import_target_.reset();
  int succeeded = 0;
  int unfinished = 0;
  base::DictValue categories;
  for (const auto& [name, flag] : kImportCategories) {
    if (!(import_selected_ & flag)) continue;
    const auto* reported = import_report_.FindDict(name);
    base::DictValue category = reported ? reported->Clone() : base::DictValue();
    if (!category.FindString("status")) {
      category.Set("status", (import_completed_ & flag) ? "ok"
                             : import_cancelled_ ? "cancelled" : "error");
    }
    for (const auto* key : {"imported", "skipped", "failed"}) {
      if (!category.FindInt(key)) category.Set(key, 0);
    }
    if (*category.FindString("status") == "ok") ++succeeded;
    else ++unfinished;
    categories.Set(name, std::move(category));
  }
  base::DictValue result;
  result.Set("status", import_cancelled_ ? "cancelled" : !unfinished ? "ok"
                       : succeeded ? "partial" : "error");
  result.Set("categories", std::move(categories));
  import_report_.clear();
  auto request = std::exchange(import_request_, base::Value());
  Reply(request, true, base::Value(std::move(result)));
  ScheduleState();
}

void AruniMessageHandler::SyncBackgroundTabs(bool optimize_now) {
  const auto settings = Settings();
  const std::string mode = settings.FindString("performanceMode")
                               ? *settings.FindString("performanceMode") : "balanced";
  const bool automatic = mode == "eco" ||
      settings.FindBool("freezeBackgroundTabs").value_or(false);
  if (mode == "performance" || !IsJavascriptAllowed() ||
      !performance_manager::PerformanceManager::IsAvailable()) {
    background_tabs_.clear();
    background_tabs_timer_.Stop();
    return;
  }
  const auto* exclusions = settings.FindString("performanceExclusions");
  const auto domains = base::SplitString(exclusions ? base::ToLowerASCII(*exclusions) : "",
      "\n", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  int seconds = 300;
  if (mode == "eco") seconds = 60;
  else if (const auto* timeout = settings.FindString("backgroundTabTimeout"))
    base::StringToInt(*timeout, &seconds);
  content::DownloadManager::DownloadVector downloads;
  if (auto* manager = browser_->GetProfile()->GetDownloadManager())
    manager->GetAllDownloads(&downloads);
  auto* model = browser_->GetTabStripModel();
  const auto now = base::TimeTicks::Now();
  bool has_manual_votes = false;
  for (int i = 0; i < model->count(); ++i) {
    auto* contents = model->GetWebContentsAt(i);
    int id = 0;
    if (!base::StringToInt(Id(model->GetTabAtIndex(i)), &id)) continue;
    if (i == model->active_index()) {
      background_tabs_.erase(id);
      continue;
    }
    auto& tab = background_tabs_[id];
    if (tab.hidden_since.is_null()) tab.hidden_since = now;
    auto page = performance_manager::PerformanceManager::GetPrimaryPageNodeForWebContents(contents);
    if (tab.page.get() != page.get()) tab.vote.reset();
    tab.page = std::move(page);
    const auto& url = contents->GetLastCommittedURL();
    const bool eligible = url.SchemeIsHTTPOrHTTPS() && !model->IsTabPinned(i) &&
        tab.page &&
        !contents->IsLoading() && !contents->IsCurrentlyAudible() &&
        !std::ranges::any_of(domains, [&](const auto& domain) { return url.DomainIs(domain); }) &&
        !std::ranges::any_of(downloads, [&](const download::DownloadItem* item) {
          return item->GetState() == download::DownloadItem::IN_PROGRESS &&
                 content::DownloadItemUtils::GetWebContents(item) == contents;
        });
    tab.manually_paused = eligible && (optimize_now || tab.manually_paused);
    has_manual_votes |= tab.manually_paused;
    const bool should_vote = eligible && (tab.manually_paused ||
        (automatic && now - tab.hidden_since >= base::Seconds(seconds)));
    if (should_vote && !tab.vote)
      tab.vote = std::make_unique<performance_manager::freezing::FreezingVote>(contents);
    else if (!should_vote)
      tab.vote.reset();
  }
  if (!automatic && !has_manual_votes) {
    background_tabs_timer_.Stop();
  } else if (!background_tabs_timer_.IsRunning()) {
    background_tabs_timer_.Start(FROM_HERE, base::Seconds(5),
        base::BindRepeating(&AruniMessageHandler::SyncBackgroundTabs,
                            base::Unretained(this), false));
  }
}

#if BUILDFLAG(IS_WIN)
std::optional<base::DictValue> AruniMessageHandler::LoadVideoPreferences() const {
  const auto* profile = browser_->GetProfile();
  base::DictValue preferences;
  if (profile->IsOffTheRecord()) {
    preferences = private_video_preferences_.Clone();
  } else {
    if (!video_encryptor_) return std::nullopt;
    auto encoded = profile->GetPrefs()->GetString(kAruniVideoPref);
    if (encoded.empty()) encoded = profile->GetPrefs()->GetString("sonect.video.settings");
    if (!encoded.empty()) {
      std::string ciphertext;
      std::string json;
      if (!base::Base64Decode(encoded, &ciphertext) ||
          !video_encryptor_->DecryptString(ciphertext, &json)) return std::nullopt;
      auto saved = base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
      if (!saved) return std::nullopt;
      preferences = std::move(*saved);
    }
  }
  if (!preferences.FindString("responseLanguage")) preferences.Set("responseLanguage", "ru");
  if (!preferences.FindString("localeLangOverride")) preferences.Set("localeLangOverride", "ru");
  preferences.Set("sendErrorReports", false);
  return preferences;
}

bool AruniMessageHandler::SaveVideoPreferences(base::DictValue preferences) {
  preferences.Set("sendErrorReports", false);
  const auto json = base::WriteJson(preferences);
  if (!json || json->size() > 1024 * 1024) return false;
  auto* profile = browser_->GetProfile();
  if (profile->IsOffTheRecord()) {
    private_video_preferences_ = std::move(preferences);
  } else {
    std::string ciphertext;
    if (!video_encryptor_ || !video_encryptor_->EncryptString(*json, &ciphertext)) return false;
    profile->GetPrefs()->SetString(kAruniVideoPref, base::Base64Encode(ciphertext));
  }
  SyncVideoPreferenceWatches();
  return true;
}

void AruniMessageHandler::SyncVideoPreferenceWatches() {
  auto* profile = browser_->GetProfile();
  if (!profile->IsOffTheRecord()) {
    const auto& revision = profile->GetPrefs()->GetString(kAruniVideoPref);
    if (revision == video_preferences_revision_) return;
    video_preferences_revision_ = revision;
  }
  const auto preferences = LoadVideoPreferences();
  if (!preferences) return;
  for (const auto& [id, document] : video_documents_) {
    if (document->watcher.empty()) continue;
    base::DictValue update;
    update.Set("ok", true);
    update.Set("values", preferences->Clone());
    ReplyToVideo(id, document->generation, document->watcher, std::move(update));
  }
}

void AruniMessageHandler::HandleVideoSettings(base::Value id, base::Value payload) {
  const auto* request = payload.GetIfDict();
  if (!browser_->GetProfile()->IsOffTheRecord() && !video_encryptor_) {
    g_browser_process->os_crypt_async()->GetInstance(base::BindOnce(
        [](base::WeakPtr<AruniMessageHandler> self, base::Value id, base::Value payload,
           scoped_refptr<os_crypt_async::Encryptor> encryptor) {
          if (!self) return;
          if (!encryptor) {
            self->Reply(id, false, base::Value("Could not unlock video settings"));
            return;
          }
          self->video_encryptor_ = std::move(encryptor);
          self->HandleVideoSettings(std::move(id), std::move(payload));
        }, weak_factory_.GetWeakPtr(), std::move(id), std::move(payload)));
    return;
  }
  if (const auto* operation = request ? request->FindString("operation") : nullptr) {
    if (*operation == "authStart") StartVideoAuthorization(std::move(id));
    else Reply(id, false, base::Value("Unknown video account operation"));
    return;
  }
  auto preferences = LoadVideoPreferences();
  if (!preferences) {
    Reply(id, false, base::Value("Could not read protected video settings"));
    return;
  }
  if (request && request->contains("values")) {
    const auto* patch = request->FindDict("values");
    const auto encoded = patch ? base::WriteJson(*patch) : std::nullopt;
    if (!encoded || encoded->size() > 65536 || patch->size() > 80) {
      Reply(id, false, base::Value("Invalid video settings"));
      return;
    }
    for (const auto [key, value] : *patch) {
      if (key.empty() || key.size() > 100 || (key == "account" && !value.is_none())) {
        Reply(id, false, base::Value("Invalid video setting name"));
        return;
      }
      preferences->Set(key, value.Clone());
    }
    preferences->Set("sendErrorReports", false);
    if (!SaveVideoPreferences(preferences->Clone())) {
      Reply(id, false, base::Value("Could not save protected video settings"));
      return;
    }
  }
  if (auto* account = preferences->FindDict("account")) account->Remove("token");
  Reply(id, true, base::Value(std::move(*preferences)));
}

void AruniMessageHandler::StartVideoAuthorization(base::Value id) {
  if (browser_->GetProfile()->IsOffTheRecord() || !video_encryptor_) {
    Reply(id, false, base::Value("Sign in from a regular Aruni window"));
    return;
  }
  video_auth_request_.reset();
  video_auth_verifier_ = base::Base64UrlEncode(
      base::RandBytesAsVector(32), base::Base64UrlEncodePolicy::OMIT_PADDING);
  video_auth_state_ = base::Base64UrlEncode(
      base::RandBytesAsVector(32), base::Base64UrlEncodePolicy::OMIT_PADDING);
  const auto challenge = base::Base64UrlEncode(
      crypto::SHA256HashString(video_auth_verifier_),
      base::Base64UrlEncodePolicy::OMIT_PADDING);
  video_auth_expiration_ = base::TimeTicks::Now() + base::Minutes(10);
  base::DictValue result;
  result.Set("url", base::StrCat({"https://oauth.yandex.ru/authorize?client_id=", kVideoOAuthClient,
      "&response_type=code&redirect_uri=", kVideoOAuthRedirect, "&force_confirm=1&state=",
      video_auth_state_, "&code_challenge=", challenge, "&code_challenge_method=S256"}));
  Reply(id, true, base::Value(std::move(result)));
}

void AruniMessageHandler::CompleteVideoAuthorization(content::RenderFrameHost* frame) {
  const auto& url = frame->GetLastCommittedURL();
  std::string state;
  if (video_auth_state_.empty() || !IsVideoAuthPage(url) ||
      !net::GetValueForKeyInQuery(url, "state", &state) || state != video_auth_state_) return;
  video_auth_state_.clear();
  auto verifier = std::exchange(video_auth_verifier_, std::string());
  auto document = frame->GetWeakDocumentPtr();
  std::string code;
  if (base::TimeTicks::Now() > video_auth_expiration_ ||
      !net::GetValueForKeyInQuery(url, "code", &code) || code.empty() || code.size() > 4096) {
    FinishVideoAuthorization(document, "Authorization was declined or expired");
    return;
  }
  auto* profile = browser_->GetProfile();
  auto factory = profile->GetDefaultStoragePartition()->GetURLLoaderFactoryForBrowserProcess();
  base::DictValue request;
  request.Set("url", "https://oauth.yandex.ru/token");
  request.Set("method", "POST");
  request.EnsureDict("headers")->Set("Content-Type", "application/x-www-form-urlencoded");
  request.Set("data", base::StrCat({
      "grant_type=authorization_code&client_id=", kVideoOAuthClient, "&redirect_uri=",
      kVideoOAuthRedirect, "&code=", base::EscapeQueryParamValue(code, true),
      "&code_verifier=", verifier}));
  video_auth_request_ = std::make_unique<aruni::VideoRequest>();
  const auto attempt = video_auth_expiration_;
  video_auth_request_->Start(request, *factory, base::BindOnce(
      [](base::WeakPtr<AruniMessageHandler> self, content::WeakDocumentPtr document,
         base::TimeTicks attempt, base::DictValue response) {
        if (!self || self->video_auth_expiration_ != attempt) return;
        self->video_auth_request_.reset();
        if (!document.AsRenderFrameHostIfValid()) return;
        auto token = ParseVideoAuthResponse(response);
        const auto* access = token ? token->FindString("access_token") : nullptr;
        const auto expires = token ? token->FindDouble("expires_in") : std::nullopt;
        if (!access || access->empty() || access->size() > 4096 ||
            !expires || *expires <= 0 || *expires > 10.0 * 366 * 24 * 3600) {
          self->FinishVideoAuthorization(document, "Yandex authorization failed");
          return;
        }
        base::DictValue identity;
        identity.Set("url", "https://login.yandex.ru/info?format=json");
        identity.Set("method", "GET");
        identity.EnsureDict("headers")->Set("Authorization", "OAuth " + *access);
        auto identity_factory = self->browser_->GetProfile()->GetDefaultStoragePartition()
                                    ->GetURLLoaderFactoryForBrowserProcess();
        self->video_auth_request_ = std::make_unique<aruni::VideoRequest>();
        self->video_auth_request_->Start(identity, *identity_factory, base::BindOnce(
            [](base::WeakPtr<AruniMessageHandler> self, content::WeakDocumentPtr document,
               base::TimeTicks attempt, std::string token, double expires, base::DictValue response) {
              if (!self || self->video_auth_expiration_ != attempt) return;
              self->video_auth_request_.reset();
              if (!document.AsRenderFrameHostIfValid()) return;
              const auto account_details = ParseVideoAuthResponse(response);
              const auto* login = account_details ? account_details->FindString("login") : nullptr;
              if (!login || login->empty() || login->size() > 512) {
                self->FinishVideoAuthorization(document, "Yandex account details unavailable");
                return;
              }
              auto preferences = self->LoadVideoPreferences();
              if (!preferences) {
                self->FinishVideoAuthorization(document, "Could not read protected video settings");
                return;
              }
              auto* account = preferences->EnsureDict("account");
              account->Set("token", std::move(token));
              account->Set("username", *login);
              if (const auto* avatar = account_details->FindString("default_avatar_id"); avatar && avatar->size() < 512)
                account->Set("avatarId", *avatar);
              account->Set("expires",
                  base::Time::Now().InMillisecondsFSinceUnixEpochIgnoringNull() + expires * 1000);
              self->FinishVideoAuthorization(document, self->SaveVideoPreferences(std::move(*preferences))
                  ? std::string_view() : "Could not save the Yandex account");
            }, self, document, attempt, *access, *expires));
      }, weak_factory_.GetWeakPtr(), document, attempt));
}

void AruniMessageHandler::FinishVideoAuthorization(content::WeakDocumentPtr document,
                                                   std::string_view error) {
  auto* frame = document.AsRenderFrameHostIfValid();
  if (!frame || !IsVideoAuthPage(frame->GetLastCommittedURL())) return;
  if (!error.empty()) {
    const auto json = base::WriteJson(base::Value(error));
    if (!json) return;
    frame->ExecuteJavaScriptInIsolatedWorld(base::UTF8ToUTF16(base::StrCat({
        "(message=>{const show=()=>{const p=document.createElement('p');"
        "p.textContent='Aruni Video Translate: '+message;document.body.prepend(p)};"
        "if(document.body)show();else addEventListener('DOMContentLoaded',show,{once:true})})(",
        *json, ");"})), base::NullCallback(), ISOLATED_WORLD_ID_CHROME_INTERNAL);
    return;
  }
  auto* contents = content::WebContents::FromRenderFrameHost(frame);
  auto* model = browser_->GetTabStripModel();
  const int index = model->GetIndexOfWebContents(contents);
  if (index >= 0 && model->count() > 1)
    model->CloseWebContentsAt(index, TabCloseTypes::CLOSE_USER_GESTURE);
}
#endif

void AruniMessageHandler::SyncCookieConsent() {
#if BUILDFLAG(IS_WIN)
  auto* contents = browser_->GetTabStripModel()->GetActiveWebContents();
  if (!contents) return;
  auto* frame = contents->GetPrimaryMainFrame();
  const GURL page = frame->GetLastCommittedURL();
  if (!frame->IsRenderFrameLive() || !page.SchemeIsHTTPOrHTTPS()) return;

  const auto settings = Settings();
  bool enabled = settings.FindBool("automaticCookieConsent").value_or(true);
  if (enabled) {
    if (const auto* exceptions = settings.FindString("cookieConsentExceptions")) {
      for (auto line : base::SplitStringPiece(*exceptions, "\n",
                                              base::TRIM_WHITESPACE,
                                              base::SPLIT_WANT_NONEMPTY)) {
        const GURL exception(base::StrCat({"https://", line}));
        if (exception.is_valid() && exception.has_host() &&
            !exception.has_username() && !exception.has_password() &&
            !exception.has_port() && exception.path() == "/" &&
            !exception.has_query() && !exception.has_ref() &&
            page.DomainIs(exception.host())) {
          enabled = false;
          break;
        }
      }
    }
  }
  if (!enabled) {
    frame->ExecuteJavaScriptInIsolatedWorld(
        u"globalThis.__aruniConsent?.stop();delete globalThis.__aruniConsent;",
        base::NullCallback(), ISOLATED_WORLD_ID_CHROME_INTERNAL);
    consent_document_ = {};
    return;
  }
  if (consent_document_.AsRenderFrameHostIfValid() == frame) return;
  consent_document_ = frame->GetWeakDocumentPtr();
  const auto script = ui::ResourceBundle::GetSharedInstance().LoadDataResourceString(
      IDR_WEBUI_BROWSER_ARUNI_COOKIE_CONSENT_JS);
  frame->ExecuteJavaScriptInIsolatedWorld(base::UTF8ToUTF16(script),
      base::NullCallback(), ISOLATED_WORLD_ID_CHROME_INTERNAL);
#endif
}

void AruniMessageHandler::CaptureVisionRegion(content::WebContents* contents) {
  auto* view = contents->GetRenderWidgetHostView();
  if (!view) return;
  auto document = contents->GetPrimaryMainFrame()->GetWeakDocumentPtr();
  view->CopyFromSurface(
      gfx::Rect(), gfx::Size(), base::Seconds(5),
      base::BindOnce(
          [](base::WeakPtr<AruniMessageHandler> self, content::WeakDocumentPtr document,
             const content::CopyFromSurfaceResult& result) {
            if (!self || !document.AsRenderFrameHostIfValid()) return;
            if (!result.has_value()) {
              self->web_ui()->CallJavascriptFunctionUnsafe(
                  "__aruniEmit", base::Value("visionRequest"), base::Value());
              return;
            }
            base::ThreadPool::PostTaskAndReplyWithResult(
                FROM_HERE, {base::TaskPriority::USER_VISIBLE},
                base::BindOnce([](SkBitmap bitmap) {
                  return gfx::PNGCodec::FastEncodeBGRASkBitmap(bitmap, false);
                }, result->bitmap),
                base::BindOnce(
                    [](base::WeakPtr<AruniMessageHandler> self, content::WeakDocumentPtr document,
                       std::optional<std::vector<uint8_t>> png) {
                      if (!self || !self->IsJavascriptAllowed()) return;
                      auto* frame = document.AsRenderFrameHostIfValid();
                      if (!frame || content::WebContents::FromRenderFrameHost(frame) !=
                                        self->browser_->GetTabStripModel()->GetActiveWebContents()) {
                        return;
                      }
                      base::DictValue event;
                      event.Set("mode", "region");
                      if (png && !png->empty() && png->size() <= 20 * 1024 * 1024) {
                        event.Set("image", base::StrCat(
                            {"data:image/png;base64,", base::Base64Encode(base::span(*png))}));
                      }
                      self->web_ui()->CallJavascriptFunctionUnsafe(
                          "__aruniEmit", base::Value("visionRequest"),
                          base::Value(std::move(event)));
                    }, self, document));
          }, weak_factory_.GetWeakPtr(), document));
}

void AruniMessageHandler::SyncImagePreview() {
#if BUILDFLAG(IS_WIN)
  auto* contents = browser_->GetTabStripModel()->GetActiveWebContents();
  if (!contents) return;
  const auto settings = Settings();
  const auto* language = settings.FindString("language");
  aruni::VisionContext::Set(
      contents, language && *language == "en",
      base::BindRepeating(
          [](base::WeakPtr<AruniMessageHandler> self, aruni::VisionCommand command,
             content::WeakDocumentPtr document, std::u16string selection, GURL url) {
            if (!self || !self->IsJavascriptAllowed()) return;
            auto* frame = document.AsRenderFrameHostIfValid();
            if (!frame) return;
            auto* visible = self->browser_->GetTabStripModel()->GetActiveWebContents();
            if (!visible) return;
            if (command == aruni::VisionCommand::kReadRegion) {
              self->CaptureVisionRegion(visible);
              return;
            }
            if (command == aruni::VisionCommand::kLinkQR ||
                command == aruni::VisionCommand::kSelectionQR) {
              base::DictValue event;
              event.Set("text", command == aruni::VisionCommand::kSelectionQR
                                    ? base::UTF16ToUTF8(selection) : url.spec());
              self->web_ui()->CallJavascriptFunctionUnsafe(
                  "__aruniEmit", base::Value("qrRequest"), base::Value(std::move(event)));
              return;
            }
            auto* source = content::WebContents::FromRenderFrameHost(frame);
            if (!source || (!url.SchemeIsHTTPOrHTTPS() && !url.SchemeIs("data") &&
                            !url.SchemeIs("blob"))) {
              return;
            }
            source->DownloadImageInFrame(
                frame->GetGlobalId(), url, false, gfx::Size(), 2400, false,
                base::BindOnce(
                    [](base::WeakPtr<AruniMessageHandler> self,
                       content::WeakDocumentPtr document, aruni::VisionCommand command,
                       int, int, const GURL&, const std::vector<SkBitmap>& images,
                       const std::vector<gfx::Size>&) {
                      if (!self || !document.AsRenderFrameHostIfValid()) return;
                      auto reply = base::BindOnce(
                          [](base::WeakPtr<AruniMessageHandler> self,
                             content::WeakDocumentPtr document, aruni::VisionCommand command,
                             std::optional<std::vector<uint8_t>> png) {
                            if (!self || !self->IsJavascriptAllowed() ||
                                !document.AsRenderFrameHostIfValid()) return;
                            base::DictValue event;
                            event.Set("mode", command == aruni::VisionCommand::kReadQR
                                                  ? "qr" : "image");
                            if (png && !png->empty() && png->size() <= 20 * 1024 * 1024) {
                              event.Set("image", base::StrCat({"data:image/png;base64,",
                                  base::Base64Encode(base::span(*png))}));
                            }
                            self->web_ui()->CallJavascriptFunctionUnsafe(
                                "__aruniEmit", base::Value("visionRequest"),
                                base::Value(std::move(event)));
                          }, self, document, command);
                      if (images.empty()) {
                        std::move(reply).Run(std::nullopt);
                        return;
                      }
                      base::ThreadPool::PostTaskAndReplyWithResult(
                          FROM_HERE, {base::TaskPriority::USER_VISIBLE},
                          base::BindOnce([](SkBitmap bitmap) {
                            return gfx::PNGCodec::FastEncodeBGRASkBitmap(bitmap, false);
                          }, images.front()),
                          std::move(reply));
                    }, self, document, command));
          }, weak_factory_.GetWeakPtr()));
  auto* frame = contents->GetPrimaryMainFrame();
  if (!frame->IsRenderFrameLive() ||
      !frame->GetLastCommittedURL().SchemeIsHTTPOrHTTPS() ||
      image_preview_document_.AsRenderFrameHostIfValid() == frame) {
    return;
  }
  image_preview_document_ = frame->GetWeakDocumentPtr();
  const auto script = ui::ResourceBundle::GetSharedInstance().LoadDataResourceString(
      IDR_WEBUI_BROWSER_ARUNI_IMAGE_PREVIEW_JS);
  frame->ExecuteJavaScriptInIsolatedWorld(base::UTF8ToUTF16(script),
      base::NullCallback(), ISOLATED_WORLD_ID_CHROME_INTERNAL);
#endif
}

void AruniMessageHandler::SyncVideoDocuments() {
#if BUILDFLAG(IS_WIN)
  const auto& settings = browser_->GetProfile()->GetPrefs()->GetDict(kSettingsPref).empty()
      ? browser_->GetProfile()->GetPrefs()->GetDict("soulu.settings")
      : browser_->GetProfile()->GetPrefs()->GetDict(kSettingsPref);
  if (!IsJavascriptAllowed()) return;
  auto* model = browser_->GetTabStripModel();
  if (!video_auth_state_.empty()) {
    for (int i = 0; i < model->count(); ++i) {
      auto* frame = model->GetWebContentsAt(i)->GetPrimaryMainFrame();
      if (frame->IsRenderFrameLive()) CompleteVideoAuthorization(frame);
    }
  }
  if (!settings.FindBool("videoTranslationEnabled").value_or(true)) {
    video_poll_.Stop();
    video_documents_.clear();
    return;
  }
  std::set<int> present;
  for (int i = 0; i < model->count(); ++i) {
    auto* contents = model->GetWebContentsAt(i);
    auto* frame = contents->GetPrimaryMainFrame();
    int id = 0;
    if (!frame->IsRenderFrameLive() || !IsVideoPage(frame->GetLastCommittedURL()) ||
        !base::StringToInt(Id(model->GetTabAtIndex(i)), &id)) continue;
    if (!browser_->GetProfile()->IsOffTheRecord() && !video_encryptor_) {
      if (!video_encryptor_pending_) {
        video_encryptor_pending_ = true;
        g_browser_process->os_crypt_async()->GetInstance(base::BindOnce(
            [](base::WeakPtr<AruniMessageHandler> self,
               scoped_refptr<os_crypt_async::Encryptor> encryptor) {
              if (!self) return;
              self->video_encryptor_pending_ = false;
              if (!encryptor) return;
              self->video_encryptor_ = std::move(encryptor);
              self->ScheduleState();
            }, weak_factory_.GetWeakPtr()));
      }
      return;
    }
    present.insert(id);
    auto& video = video_documents_[id];
    if (!video || video->document.AsRenderFrameHostIfValid() != frame) {
      video = std::make_unique<VideoDocument>();
      video->document = frame->GetWeakDocumentPtr();
      video->generation = ++next_video_generation_;
      const auto& resources = ui::ResourceBundle::GetSharedInstance();
      const auto bootstrap = resources.LoadDataResourceString(IDR_WEBUI_BROWSER_ARUNI_VIDEO_NATIVE_JS);
      const auto runtime = resources.LoadDataResourceString(IDR_WEBUI_BROWSER_ARUNI_VIDEO_RUNTIME_JS);
      const auto bundle = resources.LoadDataResourceString(IDR_WEBUI_BROWSER_ARUNI_THIRD_PARTY_VOT_VOT_USER_JS);
      const auto source = base::StrCat({bootstrap,
          "\nif(globalThis.__aruniVideoNative){ (", runtime,
          ")(function(GM,GM_getValue,GM_setValue,GM_deleteValue,GM_listValues,"
          "GM_addStyle,GM_info,GM_xmlhttpRequest,GM_notification){\n", bundle, "\n}); }"});
      frame->ExecuteJavaScriptInIsolatedWorld(base::UTF8ToUTF16(source), base::NullCallback(),
                                              ISOLATED_WORLD_ID_CHROME_INTERNAL);
    }
    if (video->polling) continue;
    video->polling = true;
    frame->ExecuteJavaScriptInIsolatedWorld(
        u"globalThis.__aruniVideoTransport?.take() ?? null",
        base::BindOnce(&AruniMessageHandler::ReceiveVideoRequest, weak_factory_.GetWeakPtr(),
                       id, video->generation), ISOLATED_WORLD_ID_CHROME_INTERNAL);
  }
  std::erase_if(video_documents_, [&](const auto& entry) { return !present.contains(entry.first); });
  if (!video_documents_.empty() && !browser_->GetProfile()->IsOffTheRecord())
    SyncVideoPreferenceWatches();
  if (video_documents_.empty()) video_poll_.Stop();
  else if (!video_poll_.IsRunning())
    video_poll_.Start(FROM_HERE, base::Milliseconds(250), this,
                      &AruniMessageHandler::SyncVideoDocuments);
#endif
}

void AruniMessageHandler::ReplyToVideo(int tab_id, int generation, std::string_view id,
                                       base::DictValue reply) {
#if BUILDFLAG(IS_WIN)
  const auto found = video_documents_.find(tab_id);
  if (found == video_documents_.end() || found->second->generation != generation) return;
  auto* frame = found->second->document.AsRenderFrameHostIfValid();
  if (!frame || !IsVideoPage(frame->GetLastCommittedURL())) return;
  const auto json = base::WriteJson(reply);
  if (!json) return;
  for (size_t offset = 0; offset < json->size();) {
    std::string part;
    base::TruncateUTF8ToByteSize(std::string_view(*json).substr(offset), 256 * 1024, &part);
    if (part.empty()) return;
    offset += part.size();
    base::ListValue arguments;
    arguments.Append(id);
    arguments.Append(std::move(part));
    arguments.Append(offset == json->size());
    const auto encoded = base::WriteJson(arguments);
    if (!encoded) return;
    const auto script = base::StrCat({"globalThis.__aruniVideoTransport?.replyPart(...",
                                      *encoded, ");"});
    frame->ExecuteJavaScriptInIsolatedWorld(base::UTF8ToUTF16(script), base::NullCallback(),
                                            ISOLATED_WORLD_ID_CHROME_INTERNAL);
  }
#endif
}

void AruniMessageHandler::ReceiveVideoRequest(int tab_id, int generation, base::Value envelope) {
#if BUILDFLAG(IS_WIN)
  const auto found = video_documents_.find(tab_id);
  if (found == video_documents_.end() || found->second->generation != generation) return;
  auto& video = *found->second;
  video.polling = false;
  auto* frame = video.document.AsRenderFrameHostIfValid();
  const auto* message = envelope.GetIfDict();
  const auto* id = message ? message->FindString("id") : nullptr;
  const auto* raw = message ? message->FindString("request") : nullptr;
  if (!frame || !IsVideoPage(frame->GetLastCommittedURL()) || !id || id->empty() ||
      id->size() > 32 || !raw || raw->size() > 4 * 1024 * 1024) return;
  const auto input = base::JSONReader::ReadDict(*raw, base::JSON_PARSE_RFC);
  const auto* operation = input ? input->FindString("op") : nullptr;
  base::DictValue reply;
  reply.Set("ok", true);
  const auto& settings = browser_->GetProfile()->GetPrefs()->GetDict(kSettingsPref).empty()
      ? browser_->GetProfile()->GetPrefs()->GetDict("soulu.settings")
      : browser_->GetProfile()->GetPrefs()->GetDict(kSettingsPref);
  if (!operation || !settings.FindBool("videoTranslationEnabled").value_or(true)) {
    reply.Set("ok", false);
    reply.Set("error", "Video translation is unavailable");
  } else if (*operation == "init" || *operation == "watch") {
    if (auto values = LoadVideoPreferences()) {
      if (*operation == "watch") video.watcher = *id;
      reply.Set("enabled", true);
      reply.Set("incognito", browser_->GetProfile()->IsOffTheRecord());
      reply.Set("version", "1.12.11");
      reply.Set("values", std::move(*values));
    } else {
      reply.Set("ok", false);
      reply.Set("error", "Could not read protected video settings");
    }
  } else if (*operation == "set" || *operation == "delete") {
    const auto* key = input->FindString("key");
    const auto* value = input->Find("value");
    if (!key || key->empty() || key->size() > 160 || raw->size() > 256 * 1024 ||
        (*operation == "set" && !value)) {
      reply.Set("ok", false);
      reply.Set("error", "Invalid video preference");
    } else if (auto preferences = LoadVideoPreferences()) {
      if (*operation == "delete") preferences->Remove(*key);
      else preferences->Set(*key, value->Clone());
      if (!SaveVideoPreferences(std::move(*preferences))) {
        reply.Set("ok", false);
        reply.Set("error", "Could not save protected video settings");
      }
    } else {
      reply.Set("ok", false);
      reply.Set("error", "Could not read protected video settings");
    }
  } else if (*operation == "abort" || *operation == "xhr") {
    if (*operation == "xhr") {
      if (auto local = BundledVideoResponse(*input)) {
        ReplyToVideo(tab_id, generation, *id, std::move(*local));
        return;
      }
    }
    const auto* network_id = input->FindString("id");
    if (*operation == "abort" && network_id) {
      const auto request = video.requests.find(*network_id);
      if (request != video.requests.end()) request->second->Cancel();
    } else if (network_id && !network_id->empty() && network_id->size() <= 32 &&
               video.requests.size() < 4 && !video.requests.contains(*network_id)) {
      auto factory = browser_->GetProfile()->GetDefaultStoragePartition()
                         ->GetURLLoaderFactoryForBrowserProcess();
      auto request = std::make_unique<aruni::VideoRequest>();
      auto* loader = request.get();
      video.requests.emplace(*network_id, std::move(request));
      loader->Start(*input, *factory, base::BindOnce(
          [](base::WeakPtr<AruniMessageHandler> self, int tab_id, int generation,
             std::string network_id, std::string id, base::DictValue result) {
            if (!self) return;
            const auto found = self->video_documents_.find(tab_id);
            if (found == self->video_documents_.end() || found->second->generation != generation) return;
            found->second->requests.erase(network_id);
            self->ReplyToVideo(tab_id, generation, id, std::move(result));
          }, weak_factory_.GetWeakPtr(), tab_id, generation, *network_id, *id));
      return;
    } else {
      reply.Set("ok", false);
      reply.Set("error", "Too many video requests or invalid request ID");
    }
  } else {
    reply.Set("ok", false);
    reply.Set("error", "Unknown video operation");
  }
  ReplyToVideo(tab_id, generation, *id, std::move(reply));
#endif
}

void AruniMessageHandler::SyncCosmeticFilters() {
#if BUILDFLAG(IS_WIN)
  cosmetic_timer_.Stop();
  auto* model = browser_->GetTabStripModel();
  auto* tab = model->GetActiveTab();
  auto* contents = model->GetActiveWebContents();
  if (!tab || !contents || contents->IsLoading()) return;
  const auto page = contents->GetLastCommittedURL();
  if (!page.SchemeIsHTTPOrHTTPS()) return;
  int id = 0;
  if (!base::StringToInt(Id(tab), &id)) return;
  const int generation = NavigationGeneration(contents);
  auto settings = ReadAdblockSettings(browser_->GetProfile()->GetPrefs());
  const bool enabled = settings.FindDict("sites")->FindBool(page.host()).value_or(
      settings.FindBool("enabled").value_or(false));
  auto current = cosmetic_documents_.find(id);
  auto* frame = contents->GetPrimaryMainFrame();
  if (!enabled) {
    if (current != cosmetic_documents_.end() &&
        current->second == std::pair(generation, true)) {
      frame->ExecuteJavaScriptInIsolatedWorld(uR"JS(
          globalThis.__aruniFilterState?.observer.disconnect();
          globalThis.__aruniFilterState?.sheet?.replaceSync('');
          delete globalThis.__aruniFilterState;
          )JS",
          base::NullCallback(), ISOLATED_WORLD_ID_CHROME_INTERNAL);
    }
    cosmetic_documents_.insert_or_assign(id, std::pair(generation, false));
    return;
  }
  cosmetic_timer_.Start(FROM_HERE, base::Seconds(2), this,
                        &AruniMessageHandler::SyncCosmeticFilters);
  if (!aruni::IsAdblockReady()) return;
  cosmetic_documents_.insert_or_assign(id, std::pair(generation, true));
  frame->ExecuteJavaScriptInIsolatedWorld(uR"JS((()=>{
      let state=globalThis.__aruniFilterState;
      if(!state){
        const pending=new Map(),seen=new Set();
        const add=(kind,value)=>{
          if(!value||value.length>256||pending.size>=8192||seen.size>=65536)return;
          const key=kind+value;
          if(!seen.has(key))pending.set(key,[kind,value]);
        };
        const collect=node=>{
          if(node.nodeType!==Node.ELEMENT_NODE)return;
          add('ids',node.id);
          for(const name of node.classList)add('classes',name);
        };
        const scan=(root,limit)=>{
          collect(root);
          const walker=document.createTreeWalker(root,NodeFilter.SHOW_ELEMENT);
          for(let index=0,node;index<limit&&(node=walker.nextNode());index++)collect(node);
        };
        const observer=new MutationObserver(records=>{
          let budget=256;
          for(const record of records){
            if(budget--<=0)break;
            if(record.type==='attributes')collect(record.target);
            else for(const node of record.addedNodes){
              if(budget--<=0)break;
              if(node.nodeType===Node.ELEMENT_NODE)scan(node,32);
            }
          }
        });
        scan(document,10000);
        observer.observe(document,{subtree:true,childList:true,attributes:true,
                                   attributeFilter:['class','id']});
        state=globalThis.__aruniFilterState={pending,seen,observer,selectors:new Set(),initial:true};
      }
      if(!state.initial&&!state.pending.size)return null;
      state.initial=false;
      const tokens={classes:[],ids:[]};
      for(const [key,[kind,value]] of state.pending){
        tokens[kind].push(value);
        state.pending.delete(key);
        state.seen.add(key);
        if(tokens.classes.length+tokens.ids.length>=256)break;
      }
      return tokens;
    })())JS", base::BindOnce([](base::WeakPtr<AruniMessageHandler> self, int id,
                                int generation, GURL page, base::Value tokens) {
    if (!self || !tokens.is_dict()) return;
    auto* model = self->browser_->GetTabStripModel();
    const auto index = self->IndexForId(base::Value(id));
    auto* current = index >= 0 ? model->GetWebContentsAt(index) : nullptr;
    const auto state = self->cosmetic_documents_.find(id);
    if (!current || NavigationGeneration(current) != generation || current->GetLastCommittedURL() != page ||
        state == self->cosmetic_documents_.end() || state->second != std::pair(generation, true)) return;
    const auto serialized = base::WriteJson(tokens);
    if (!serialized) return;
    const auto filters = aruni::CosmeticSelectors(page, *serialized);
    const auto json = base::WriteJson(filters);
    if (!json || json->size() > 1024 * 1024) return;
    const auto script = base::StrCat({R"JS((selectors=>{
      const state=globalThis.__aruniFilterState;
      if(!state)return;
      const sheet=state.sheet??=new CSSStyleSheet();
      if(!document.adoptedStyleSheets.includes(sheet)){
        document.adoptedStyleSheets=[...document.adoptedStyleSheets,sheet];
      }
      for(const selector of selectors){
        if(state.selectors.size>=16384)break;
        if(typeof selector!=='string'||selector.length>4096||
           /[{};@]/.test(selector)||state.selectors.has(selector))continue;
        try{
          sheet.insertRule(selector+'{display:none!important}',sheet.cssRules.length);
          state.selectors.add(selector);
        }catch{}
      }
    })()JS", *json, ");"});
    current->GetPrimaryMainFrame()->ExecuteJavaScriptInIsolatedWorld(base::UTF8ToUTF16(script),
        base::NullCallback(), ISOLATED_WORLD_ID_CHROME_INTERNAL);
  }, weak_factory_.GetWeakPtr(), id, generation, page), ISOLATED_WORLD_ID_CHROME_INTERNAL);
#endif
}
