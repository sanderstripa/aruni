#include "chrome/browser/ui/webui/history/aruni_history_handler.h"

#include <cstdint>
#include <optional>
#include <string_view>

#include "base/functional/bind.h"
#include "base/scoped_observation.h"
#include "base/time/time.h"
#include "base/values.h"
#include "chrome/browser/browsing_data/chrome_browsing_data_remover_constants.h"
#include "chrome/browser/profiles/profile.h"
#include "components/history/core/common/pref_names.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/browsing_data_remover.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_message_handler.h"
#include "url/gurl.h"

namespace {

using Remover = content::BrowsingDataRemover;

std::optional<base::Time> HistoryStart(std::string_view range) {
  if (range == "all") return base::Time();
  const auto now = base::Time::Now();
  if (range == "15m") return now - base::Minutes(15);
  if (range == "hour") return now - base::Hours(1);
  if (range == "day") return now - base::Days(1);
  if (range == "week") return now - base::Days(7);
  if (range == "month") return now - base::Days(28);
  return std::nullopt;
}

class AruniHistoryHandler : public content::WebUIMessageHandler,
                             public Remover::Observer {
 public:
  void RegisterMessages() override {
    web_ui()->RegisterMessageCallback(
        "aruniClearBrowsingData", base::BindRepeating(&AruniHistoryHandler::Clear,
                                                       base::Unretained(this)));
  }

  void OnJavascriptDisallowed() override {
    callback_ = base::Value();
  }

  void OnBrowsingDataRemoverDone(uint64_t failed_data_types) override {
    failed_ |= failed_data_types;
    if (history_begin_) {
      const auto begin = *history_begin_;
      history_begin_.reset();
      Remove(begin, chrome_browsing_data_remover::DATA_TYPE_HISTORY);
      return;
    }
    observation_.Reset();
    if (!callback_.is_none() && IsJavascriptAllowed()) {
      base::DictValue result;
      result.Set("ok", failed_ == 0);
      if (failed_) {
        result.Set("error", "Some selected browsing data could not be removed");
      }
      ResolveJavascriptCallback(callback_, base::Value(std::move(result)));
    }
    callback_ = base::Value();
  }

 private:
  void Clear(const base::ListValue& args) {
    if (args.size() != 2 || !args[0].is_string()) {
      return;
    }
    const GURL& page = web_ui()->GetWebContents()->GetLastCommittedURL();
    if (!page.SchemeIs("chrome") || page.host() != "history" ||
        page.path() != "/aruni/history.html") {
      return;
    }
    AllowJavascript();
    const auto* options = args[1].GetIfDict();
    auto* profile = Profile::FromWebUI(web_ui());
    if (!options || profile->IsOffTheRecord() || observation_.IsObserving()) {
      RejectJavascriptCallback(args[0], base::Value("History clearing is unavailable"));
      return;
    }
    uint64_t web_mask = 0;
    if (options->FindBool("sites").value_or(false)) {
      web_mask |= Remover::DATA_TYPE_COOKIES | Remover::DATA_TYPE_DOM_STORAGE;
    }
    if (options->FindBool("cache").value_or(false)) {
      web_mask |= Remover::DATA_TYPE_CACHE;
    }
    std::optional<base::Time> history_begin;
    const bool clear_history = options->FindBool("history").value_or(false);
    if (clear_history) {
      const auto* range = options->FindString("range");
      if (range && profile->GetPrefs()->GetBoolean(prefs::kAllowDeletingBrowserHistory)) {
        history_begin = HistoryStart(*range);
      }
    }
    if ((clear_history && !history_begin) || (!clear_history && !web_mask) ||
        (web_mask && !options->FindBool("webAllTimeAcknowledged").value_or(false))) {
      RejectJavascriptCallback(args[0], base::Value("Invalid browsing data selection"));
      return;
    }

    callback_ = args[0].Clone();
    failed_ = 0;
    observation_.Observe(profile->GetBrowsingDataRemover());
    if (web_mask) {
      history_begin_ = history_begin;
      Remove(base::Time(), web_mask);
    } else {
      Remove(*history_begin, chrome_browsing_data_remover::DATA_TYPE_HISTORY);
    }
  }

  void Remove(base::Time begin, uint64_t mask) {
    observation_.GetSource()->RemoveAndReply(
        begin, base::Time::Max(), mask, Remover::ORIGIN_TYPE_UNPROTECTED_WEB, this);
  }

  base::ScopedObservation<Remover, Remover::Observer> observation_{this};
  base::Value callback_;
  std::optional<base::Time> history_begin_;
  uint64_t failed_ = 0;
};

}  // namespace

std::unique_ptr<content::WebUIMessageHandler> CreateAruniHistoryHandler() {
  return std::make_unique<AruniHistoryHandler>();
}
