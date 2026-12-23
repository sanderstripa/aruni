#include "chrome/browser/ui/webui/new_tab_page/aruni_home_handler.h"

#include <array>
#include <atomic>
#include <set>
#include <optional>
#include <cmath>
#include <string>
#include <vector>
#include <string_view>
#include <utility>
#include <windows.devices.geolocation.h>
#include <wrl/client.h>

#include "base/base_paths.h"
#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/memory/ref_counted.h"
#include "base/native_library.h"
#include "base/path_service.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/threading/scoped_blocking_call.h"
#include "base/logging.h"
#include "base/json/json_reader.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/strings/escape.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"
#include "base/time/time.h"
#include "base/win/post_async_results.h"
#include "base/win/scoped_hstring.h"
#include "base/win/core_winrt_util.h"
#include "chrome/browser/bookmarks/bookmark_model_factory.h"
#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/base_bookmark_model_observer.h"
#include "components/bookmarks/browser/bookmark_utils.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/pref_change_registrar.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "components/url_formatter/url_fixer.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_message_handler.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "ui/base/page_transition_types.h"
#include "ui/base/window_open_disposition.h"
#include "ui/native_theme/native_theme.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace {

constexpr char kSettingsPref[] = "aruni.settings";
constexpr auto kAruniWeatherCityTraffic = net::DefineNetworkTrafficAnnotation(
    "aruni_home_weather_city", R"(
      semantics {
        sender: "Aruni Home weather"
        description: "Resolves the current coordinates to a city name for weather and Settings."
        trigger: "Automatic Home weather uses the permitted Windows location."
        data: "Rounded latitude and longitude, plus the interface language."
        destination: WEBSITE
      }
      policy {
        cookies_allowed: NO
        setting: "Revoke location permission or switch weather to a configured city."
        policy_exception_justification: "Only rounded coordinates already used for weather are sent."
      })");
constexpr auto kAruniWeatherTraffic = net::DefineNetworkTrafficAnnotation(
    "aruni_home_weather", R"(
      semantics {
        sender: "Aruni Home weather"
        description: "Displays weather for the configured city or the current location when permission is granted."
        trigger: "A Home page is opened or the user requests a weather refresh."
        data: "The configured city or rounded coordinates for the current location, language, and temperature units."
        destination: WEBSITE
      }
      policy {
        cookies_allowed: NO
        setting: "Remove the configured city, revoke location permission, or disable Home weather."
        policy_exception_justification: "Only an explicitly configured city is sent."
      })");

base::DictValue HomeSnapshot(Profile& profile) {
  auto values = profile.GetPrefs()->GetDict(kSettingsPref).Clone();
  if (values.empty()) values = profile.GetPrefs()->GetDict("soulu.settings").Clone();
  values.Set("incognito", profile.IsOffTheRecord());
  const auto* theme = values.FindString("theme");
  const bool system_dark =
      ui::NativeTheme::GetInstanceForNativeUi()->preferred_color_scheme() ==
      ui::NativeTheme::PreferredColorScheme::kDark;
  const bool dark = theme && *theme != "system" ? *theme == "dark" : system_dark;
  values.Set("resolvedTheme", dark ? "dark" : "light");
  return values;
}

GURL ResolveAddress(std::string_view input, std::string_view provider) {
  const auto text = base::TrimWhitespaceASCII(input, base::TRIM_ALL);
  if (text.empty()) return GURL();
  GURL supplied(text);
  if (supplied.SchemeIsHTTPOrHTTPS()) return supplied;
  if (supplied.has_scheme()) return GURL();
  if (text.find_first_of(" \t\r\n") == std::string_view::npos &&
      (text.find('.') != std::string_view::npos || text == "localhost")) {
    return url_formatter::FixupURL(std::string(text));
  }
  const std::string_view prefix = provider == "perplexity"
      ? "https://www.perplexity.ai/search?s=o&q="
      : "https://www.google.com/search?q=";
  return GURL(base::StrCat({prefix, base::EscapeQueryParamValue(text, true)}));
}

// Offline Home voice search: aruni_home_speech.dll (whisper.cpp,
// built from chromium/speech) and ui/speech/ggml-tiny.bin live next to
// Aruni.exe. The DLL checks Windows microphone consent and the model hash.
using SpeechCancelled = bool (*)(void*);
using SpeechProgress = void (*)(void*, const char*);
using RecognizeSpeech = int (*)(const wchar_t*, const char*, SpeechCancelled,
                                SpeechProgress, void*, char*, size_t);

RecognizeSpeech LoadHomeSpeech() {
  static const RecognizeSpeech recognize = []() -> RecognizeSpeech {
    base::FilePath executable;
    if (!base::PathService::Get(base::DIR_EXE, &executable)) return nullptr;
    auto library = base::LoadNativeLibrary(
        executable.AppendASCII("aruni_home_speech.dll"), nullptr);
    if (!library) return nullptr;
    auto symbol = reinterpret_cast<RecognizeSpeech>(
        base::GetFunctionPointerFromNativeLibrary(library, "AruniRecognizeHomeSpeech"));
    if (!symbol) base::UnloadNativeLibrary(library);
    // On success the library stays loaded for the process lifetime.
    return symbol;
  }();
  return recognize;
}

struct HomeSpeechJob : base::RefCountedThreadSafe<HomeSpeechJob> {
  std::atomic<bool> cancelled{false};
  scoped_refptr<base::SequencedTaskRunner> reply_runner;
  base::RepeatingCallback<void(std::string)> phase;

 private:
  friend class base::RefCountedThreadSafe<HomeSpeechJob>;
  ~HomeSpeechJob() = default;
};

struct HomeSpeechOutcome {
  int status = 0;
  std::string text;
};

HomeSpeechOutcome RecognizeHomeSpeech(scoped_refptr<HomeSpeechJob> job,
                                      std::string language) {
  base::ScopedBlockingCall blocking(FROM_HERE, base::BlockingType::WILL_BLOCK);
  HomeSpeechOutcome outcome;
  base::FilePath executable;
  const auto recognize = LoadHomeSpeech();
  if (!recognize || !base::PathService::Get(base::DIR_EXE, &executable)) return outcome;
  const auto model =
      executable.AppendASCII("ui").AppendASCII("speech").AppendASCII("ggml-tiny.bin");
  std::array<char, 4096> text{};
  outcome.status = recognize(
      model.value().c_str(), language.c_str(),
      [](void* data) {
        return static_cast<HomeSpeechJob*>(data)->cancelled.load();
      },
      [](void* data, const char* phase) {
        auto* current = static_cast<HomeSpeechJob*>(data);
        current->reply_runner->PostTask(
            FROM_HERE, base::BindOnce(current->phase, std::string(phase ? phase : "")));
      },
      job.get(), text.data(), text.size());
  if (outcome.status == 1) outcome.text = text.data();
  text.fill(0);
  return outcome;
}

class AruniHomeHandler : public content::WebUIMessageHandler,
                          private bookmarks::BaseBookmarkModelObserver {
 public:
  ~AruniHomeHandler() override {
    if (voice_job_) voice_job_->cancelled = true;
  }

  void RegisterMessages() override {
    web_ui()->RegisterMessageCallback(
        "aruniHome", base::BindRepeating(&AruniHomeHandler::Handle, base::Unretained(this)));
  }

  void OnJavascriptDisallowed() override {
    weak_factory_.InvalidateWeakPtrs();
    loader_.reset();
    weather_location_pending_ = false;
    weather_replies_.clear();
    CancelVoice();
    settings_observer_.RemoveAll();
    bookmarks_observer_.Reset();
  }

  void OnJavascriptAllowed() override {
    auto* profile = Profile::FromWebUI(web_ui());
    settings_observer_.Init(profile->GetPrefs());
    settings_observer_.Add(kSettingsPref, base::BindRepeating(
        &AruniHomeHandler::UpdateHome, base::Unretained(this)));
    if (!profile->IsOffTheRecord()) {
      auto* model = BookmarkModelFactory::GetForBrowserContext(profile);
      if (model) bookmarks_observer_.Observe(model);
    }
  }

 private:
  void BookmarkModelChanged() override { UpdateHome(); }
  void BookmarkModelBeingDeleted() override { bookmarks_observer_.Reset(); }

  void UpdateHome() {
    if (IsJavascriptAllowed()) {
      FireWebUIListener("aruni-home-settings", HomeSnapshot(*Profile::FromWebUI(web_ui())));
    }
  }

  void Handle(const base::ListValue& args) {
    if (args.size() != 3 || !args[0].is_string() || !args[1].is_string()) {
      LOG(WARNING) << "aruniHome: malformed request, args=" << args.size();
      return;
    }
    // The committed document origin is authoritative; the WebContents URL can be
    // the chrome://newtab virtual URL for the native NTP.
    const url::Origin origin = web_ui()->GetRenderFrameHost()
                                   ? web_ui()->GetRenderFrameHost()->GetLastCommittedOrigin()
                                   : url::Origin();
    if (origin.scheme() != "chrome" || origin.host() != "new-tab-page") {
      LOG(WARNING) << "aruniHome: rejected origin " << origin.Serialize();
      return;
    }
    AllowJavascript();
    const auto& id = args[0];
    const auto& action = args[1].GetString();
    const auto& payload = args[2];
    auto& profile = *Profile::FromWebUI(web_ui());
    const auto fail = [&](std::string_view message) {
      RejectJavascriptCallback(id, base::Value(message));
    };
    if (action == "home.get") {
      ResolveJavascriptCallback(id, base::Value(HomeSnapshot(profile)));
    } else if (action == "home.ready") {
      ResolveJavascriptCallback(id, base::Value());
    } else if (action == "home.weather") {
      RequestWeather(id, profile);
    } else if (action == "home.set") {
      const auto* options = payload.GetIfDict();
      const auto* provider = options ? options->FindString("homeProvider") : nullptr;
      if (profile.IsOffTheRecord() || !provider || (*provider != "google" && *provider != "perplexity")) {
        fail("Invalid Home search provider");
        return;
      }
      ScopedDictPrefUpdate settings(profile.GetPrefs(), kSettingsPref);
      settings->Set("homeProvider", *provider);
      ResolveJavascriptCallback(id, base::Value(HomeSnapshot(profile)));
    } else if (action == "home.navigate" && payload.is_string()) {
      const auto& home_settings = profile.GetPrefs()->GetDict(kSettingsPref).empty()
          ? profile.GetPrefs()->GetDict("soulu.settings")
          : profile.GetPrefs()->GetDict(kSettingsPref);
      const auto* provider = home_settings.FindString("homeProvider");
      Open(id, ResolveAddress(payload.GetString(), provider ? *provider : "google"),
           WindowOpenDisposition::kCurrentTab);
    } else if (action == "home.voice.cancel") {
      CancelVoice();
      ResolveJavascriptCallback(id, base::Value());
    } else if (action == "home.voice") {
      StartVoice(id, profile);
    } else {
      fail("Home action is not available");
    }
  }

  void FetchJson(Profile& profile, const GURL& url,
                 base::OnceCallback<void(std::optional<base::DictValue>)> callback) {
    auto request = std::make_unique<network::ResourceRequest>();
    request->url = url;
    request->credentials_mode = network::mojom::CredentialsMode::kOmit;
    request->redirect_mode = network::mojom::RedirectMode::kError;
    loader_ = network::SimpleURLLoader::Create(std::move(request), kAruniWeatherTraffic);
    loader_->SetTimeoutDuration(base::Seconds(6));
    auto factory = profile.GetDefaultStoragePartition()->GetURLLoaderFactoryForBrowserProcess();
    loader_->DownloadToString(factory.get(), base::BindOnce(
        [](base::WeakPtr<AruniHomeHandler> self,
           base::OnceCallback<void(std::optional<base::DictValue>)> done,
           std::optional<std::string> body) {
          if (!self) return;
          self->loader_.reset();
          std::move(done).Run(body ? base::JSONReader::ReadDict(*body, base::JSON_PARSE_RFC)
                                   : std::nullopt);
        }, weak_factory_.GetWeakPtr(), std::move(callback)), 256 * 1024);
  }

  void RequestWeather(const base::Value& id, Profile& profile) {
    const auto& settings = profile.GetPrefs()->GetDict(kSettingsPref).empty()
        ? profile.GetPrefs()->GetDict("soulu.settings")
        : profile.GetPrefs()->GetDict(kSettingsPref);
    const auto* city = settings.FindString("homeWeatherCity");
    const auto* mode = settings.FindString("homeWeatherMode");
    const auto* unit = settings.FindString("homeWeatherUnits");
    const auto* language_setting = settings.FindString("language");
    const bool automatic = !mode || *mode == "automatic";
    if (profile.IsOffTheRecord() ||
        (automatic ? !CanUseHomeLocation(profile) : !city || city->empty() || city->size() > 160) ||
        !settings.FindBool("homeShowWeather").value_or(true)) {
      base::DictValue result;
      result.Set("status", "unavailable");
      ResolveJavascriptCallback(id, base::Value(std::move(result)));
      return;
    }
    const std::string units = unit && *unit == "fahrenheit" ? "fahrenheit" : "celsius";
    const std::string_view language = language_setting && *language_setting == "en" ? "en" : "ru";
    const std::string key = base::StrCat({automatic ? "location" : "city", "\n",
        automatic ? std::string_view() : std::string_view(*city), "\n", units, "\n", language});
    if (key == weather_key_ && !weather_cache_.empty() &&
        base::TimeTicks::Now() - weather_time_ < base::Minutes(15)) {
      ResolveJavascriptCallback(id, base::Value(weather_cache_.Clone()));
      return;
    }
    if (loader_ || weather_location_pending_) {
      if (key == weather_key_) {
        weather_replies_.push_back(id.Clone());
        return;
      }
      loader_.reset();
      weather_location_pending_ = false;
      FinishWeather({}, std::nullopt);
    }
    if (key != weather_key_) weather_cache_.clear();
    weather_key_ = key;
    weather_replies_.push_back(id.Clone());
    if (automatic) {
      RequestHomeLocation(profile, units, language == "en" ? "Current location" : "Текущее местоположение");
      return;
    }
    const GURL url(base::StrCat({"https://geocoding-api.open-meteo.com/v1/search?count=1&format=json&language=",
                                language, "&name=", base::EscapeQueryParamValue(*city, true)}));
    FetchJson(profile, url, base::BindOnce(&AruniHomeHandler::FetchForecast,
                                          weak_factory_.GetWeakPtr(), profile.GetWeakPtr(), units));
  }

  bool CanUseHomeLocation(Profile& profile) {
    auto* settings = HostContentSettingsMapFactory::GetForProfile(&profile);
    const GURL home("chrome://new-tab-page/");
    return settings && settings->GetContentSetting(home, home, ContentSettingsType::GEOLOCATION)
                           == CONTENT_SETTING_ALLOW;
  }

  void RequestHomeLocation(Profile& profile, std::string units, std::string label) {
    using namespace ABI::Windows::Devices::Geolocation;
    using Microsoft::WRL::ComPtr;
    const auto name = base::win::ScopedHString::Create(
        RuntimeClass_Windows_Devices_Geolocation_Geolocator);
    ComPtr<IGeolocator> locator;
    ComPtr<ABI::Windows::Foundation::IAsyncOperation<Geoposition*>> operation;
    if (FAILED(base::win::RoActivateInstance(name.get(), &locator)) ||
        FAILED(locator->GetGeopositionAsyncWithAgeAndTimeout(
            {base::Minutes(15).InNanoseconds() / 100},
            {base::Seconds(10).InNanoseconds() / 100}, &operation))) {
      FinishWeather({}, std::nullopt);
      return;
    }
    weather_location_pending_ = true;
    const int generation = ++weather_location_generation_;
    const HRESULT registered = base::win::PostAsyncResults(
        operation, base::BindOnce([](base::WeakPtr<AruniHomeHandler> self,
                                     base::WeakPtr<Profile> profile, int generation,
                                     std::string units, std::string label, ComPtr<IGeoposition> position) {
          if (!self || !self->weather_location_pending_ ||
              self->weather_location_generation_ != generation) return;
          self->weather_location_pending_ = false;
          ComPtr<IGeocoordinate> coordinate;
          ComPtr<IGeocoordinateWithPoint> with_point;
          ComPtr<IGeopoint> geopoint;
          BasicGeoposition point{};
          if (!profile || !self->CanUseHomeLocation(*profile) || !position ||
              FAILED(position->get_Coordinate(&coordinate)) ||
              FAILED(coordinate.As(&with_point)) || FAILED(with_point->get_Point(&geopoint)) ||
              FAILED(geopoint->get_Position(&point))) {
            self->FinishWeather({}, std::nullopt);
            return;
          }
          const double latitude = std::round(point.Latitude * 100) / 100;
          const double longitude = std::round(point.Longitude * 100) / 100;
          self->ResolveWeatherCity(*profile, units, std::move(label), latitude, longitude);
        }, weak_factory_.GetWeakPtr(), profile.GetWeakPtr(), generation,
           std::move(units), std::move(label)));
    if (FAILED(registered)) {
      weather_location_pending_ = false;
      FinishWeather({}, std::nullopt);
    }
  }

  void FetchForecast(base::WeakPtr<Profile> profile, std::string units,
                     std::optional<base::DictValue> geocoding) {
    const auto* rows = geocoding ? geocoding->FindList("results") : nullptr;
    const auto* location = rows && !rows->empty() ? (*rows)[0].GetIfDict() : nullptr;
    const auto latitude = location ? location->FindDouble("latitude") : std::nullopt;
    const auto longitude = location ? location->FindDouble("longitude") : std::nullopt;
    const auto* city = location ? location->FindString("name") : nullptr;
    if (!profile || !latitude || !longitude || !city) {
      FinishWeather({}, std::nullopt);
      return;
    }
    FetchForecastAt(*profile, units, *city, *latitude, *longitude);
  }

  void PersistDetectedCity(Profile& profile, const std::string& city) {
    if (city.empty() || city.size() > 160) return;
    ScopedDictPrefUpdate settings(profile.GetPrefs(), kSettingsPref);
    settings->Set("homeWeatherDetectedCity", city);
  }

  void ResolveWeatherCity(Profile& profile, std::string units, std::string fallback,
                          double latitude, double longitude) {
    const auto& settings = profile.GetPrefs()->GetDict(kSettingsPref).empty()
        ? profile.GetPrefs()->GetDict("soulu.settings")
        : profile.GetPrefs()->GetDict(kSettingsPref);
    const auto* language_setting = settings.FindString("language");
    const std::string language = language_setting && *language_setting == "en" ? "en" : "ru";
    auto request = std::make_unique<network::ResourceRequest>();
    request->url = GURL(base::StrCat({
        "https://api.bigdatacloud.net/data/reverse-geocode-client?latitude=",
        base::NumberToString(latitude), "&longitude=", base::NumberToString(longitude),
        "&localityLanguage=", language}));
    request->credentials_mode = network::mojom::CredentialsMode::kOmit;
    request->redirect_mode = network::mojom::RedirectMode::kError;
    loader_ = network::SimpleURLLoader::Create(std::move(request), kAruniWeatherCityTraffic);
    loader_->SetTimeoutDuration(base::Seconds(6));
    auto factory = profile.GetDefaultStoragePartition()->GetURLLoaderFactoryForBrowserProcess();
    loader_->DownloadToString(factory.get(), base::BindOnce(
        [](base::WeakPtr<AruniHomeHandler> self, base::WeakPtr<Profile> profile,
           std::string units, std::string fallback, double latitude, double longitude,
           std::optional<std::string> body) {
          if (!self || !profile) return;
          std::string city = fallback;
          const auto parsed = body ? base::JSONReader::ReadDict(*body, base::JSON_PARSE_RFC) : std::nullopt;
          if (parsed) {
            if (const auto* name = parsed->FindString("city"); name && !name->empty()) city = *name;
            else if (const auto* locality = parsed->FindString("locality"); locality && !locality->empty()) city = *locality;
          }
          if (city != fallback) self->PersistDetectedCity(*profile, city);
          self->FetchForecastAt(*profile, units, std::move(city), latitude, longitude);
        }, weak_factory_.GetWeakPtr(), profile.GetWeakPtr(), std::move(units),
           std::move(fallback), latitude, longitude), 64 * 1024);
  }

  void FetchForecastAt(Profile& profile, std::string_view units, std::string city,
                       double latitude, double longitude) {
    if (!std::isfinite(latitude) || !std::isfinite(longitude) ||
        std::abs(latitude) > 90 || std::abs(longitude) > 180) {
      FinishWeather({}, std::nullopt);
      return;
    }
    const GURL url(base::StrCat({
        "https://api.open-meteo.com/v1/forecast?latitude=", base::NumberToString(latitude),
        "&longitude=", base::NumberToString(longitude),
        "&current=temperature_2m,relative_humidity_2m,apparent_temperature,weather_code,precipitation,wind_speed_10m",
        "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max",
        "&forecast_days=6&timezone=auto&temperature_unit=", units}));
    FetchJson(profile, url, base::BindOnce(&AruniHomeHandler::FinishWeather,
                                          weak_factory_.GetWeakPtr(), std::move(city)));
  }

  void FinishWeather(std::string city, std::optional<base::DictValue> forecast) {
    const auto* current = forecast ? forecast->FindDict("current") : nullptr;
    const auto* daily = forecast ? forecast->FindDict("daily") : nullptr;
    const auto* days = daily ? daily->FindList("time") : nullptr;
    const auto now = base::TimeTicks::Now();
    if (forecast && current && current->FindDouble("temperature_2m") &&
        current->FindInt("weather_code") && days && days->size() >= 4 && days->size() <= 7) {
      forecast->Set("city", city);
      forecast->Set("status", "ready");
      if (city != "Current location" && city != "Текущее местоположение") {
        if (auto* profile = Profile::FromWebUI(web_ui())) PersistDetectedCity(*profile, city);
      }
      forecast->Set("fetchedAt", base::Time::Now().InSecondsFSinceUnixEpoch());
      weather_cache_ = std::move(*forecast);
      weather_time_ = now;
    }
    base::DictValue result;
    if (!weather_cache_.empty() && now - weather_time_ < base::Days(1)) {
      result = weather_cache_.Clone();
      if (now - weather_time_ >= base::Minutes(15)) result.Set("status", "stale");
    } else {
      result.Set("status", "unavailable");
    }
    for (const auto& callback : std::exchange(weather_replies_, {})) {
      ResolveJavascriptCallback(callback, base::Value(result.Clone()));
    }
  }

  void Open(const base::Value& id, const GURL& url,
            WindowOpenDisposition disposition) {
    if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS() || url.has_username() || url.has_password()) {
      RejectJavascriptCallback(id, base::Value("Enter an HTTP or HTTPS address"));
      return;
    }
    ResolveJavascriptCallback(id, base::Value());
    web_ui()->GetWebContents()->OpenURL(
        content::OpenURLParams::CreateBrowserInitiated(url, disposition, ui::PAGE_TRANSITION_LINK),
        /*navigation_handle_callback=*/{});
  }

  void StartVoice(const base::Value& id, Profile& profile) {
    CancelVoice();
    const int generation = voice_generation_;
    // Honour an explicit Home page microphone permission;
    // block for the Home origin (the button press itself is the request).
    auto* map = HostContentSettingsMapFactory::GetForProfile(&profile);
    const GURL home("chrome://new-tab-page/");
    if (map && map->GetContentSetting(home, home, ContentSettingsType::MEDIASTREAM_MIC) ==
                   CONTENT_SETTING_BLOCK) {
      base::DictValue result;
      result.Set("status", "denied");
      ResolveJavascriptCallback(id, base::Value(std::move(result)));
      return;
    }
    const auto& voice_settings = profile.GetPrefs()->GetDict(kSettingsPref).empty()
        ? profile.GetPrefs()->GetDict("soulu.settings")
        : profile.GetPrefs()->GetDict(kSettingsPref);
    const auto* language = voice_settings.FindString("language");
    voice_job_ = base::MakeRefCounted<HomeSpeechJob>();
    voice_job_->reply_runner = base::SequencedTaskRunner::GetCurrentDefault();
    voice_job_->phase = base::BindRepeating(&AruniHomeHandler::OnVoicePhase,
                                            weak_factory_.GetWeakPtr(), generation);
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE,
        {base::MayBlock(), base::TaskPriority::USER_BLOCKING,
         base::TaskShutdownBehavior::CONTINUE_ON_SHUTDOWN},
        base::BindOnce(&RecognizeHomeSpeech, voice_job_,
                       std::string(language && *language == "en" ? "en" : "ru")),
        base::BindOnce(&AruniHomeHandler::OnVoiceResult, weak_factory_.GetWeakPtr(),
                       id.Clone(), generation));
  }

  void CancelVoice() {
    ++voice_generation_;
    if (voice_job_) voice_job_->cancelled = true;
    voice_job_.reset();
  }

  void OnVoicePhase(int generation, std::string phase) {
    if (generation != voice_generation_ || !IsJavascriptAllowed() ||
        (phase != "listening" && phase != "processing")) {
      return;
    }
    FireWebUIListener("aruni-home-voice", base::Value(phase));
  }

  void OnVoiceResult(base::Value id, int generation, HomeSpeechOutcome outcome) {
    if (!IsJavascriptAllowed()) return;
    if (generation != voice_generation_) {
      RejectJavascriptCallback(id, base::Value("Voice request cancelled"));
      return;
    }
    voice_job_.reset();
    static constexpr std::array<const char*, 6> kStatus = {"unavailable", "recognized", "no_speech",
                                              "unrecognized", "denied", "cancelled"};
    base::DictValue result;
    result.Set("status", outcome.status >= 0 && outcome.status < 6 ? kStatus[static_cast<size_t>(outcome.status)]
                                                                   : "unavailable");
    if (outcome.status == 1) result.Set("text", std::move(outcome.text));
    ResolveJavascriptCallback(id, base::Value(std::move(result)));
  }

  std::unique_ptr<network::SimpleURLLoader> loader_;
  std::string weather_key_;
  bool weather_location_pending_ = false;
  int weather_location_generation_ = 0;
  base::DictValue weather_cache_;
  base::TimeTicks weather_time_;
  std::vector<base::Value> weather_replies_;
  scoped_refptr<HomeSpeechJob> voice_job_;
  int voice_generation_ = 0;
  PrefChangeRegistrar settings_observer_;
  base::ScopedObservation<bookmarks::BookmarkModel,
                          bookmarks::BookmarkModelObserver> bookmarks_observer_{this};
  base::WeakPtrFactory<AruniHomeHandler> weak_factory_{this};
};

}  // namespace

std::unique_ptr<content::WebUIMessageHandler> CreateAruniHomeHandler() {
  return std::make_unique<AruniHomeHandler>();
}
