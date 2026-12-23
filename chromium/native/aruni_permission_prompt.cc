// Copyright 2026 Aruni

#include "chrome/browser/ui/webui_browser/aruni_permission_prompt.h"

#include <map>
#include <set>
#include <string>
#include <utility>
#include <variant>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/no_destructor.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/ui/webui_browser/webui_browser_window.h"
#include "components/permissions/permission_request.h"
#include "components/permissions/permission_uma_constants.h"
#include "components/permissions/request_type.h"
#include "components/permissions/resolvers/permission_prompt_options.h"
#include "content/public/browser/web_contents.h"
#include "url/origin.h"

namespace aruni {
namespace {

class ShellPermissionPrompt;

base::RepeatingClosureList& Listeners() {
  static base::NoDestructor<base::RepeatingClosureList> listeners;
  return *listeners;
}

std::map<content::WebContents*, ShellPermissionPrompt*>& Prompts() {
  static base::NoDestructor<std::map<content::WebContents*, ShellPermissionPrompt*>> prompts;
  return *prompts;
}

void NotifyLater() {
  // Never re-enter the permission manager from inside its own calls.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce([] { Listeners().Notify(); }));
}

// Names used by the shell prompt (site-reader.js) for its icon and text.
std::string PermissionName(permissions::RequestType type) {
  switch (type) {
    case permissions::RequestType::kGeolocation:
      return "geolocation";
    case permissions::RequestType::kCameraStream:
      return "camera";
    case permissions::RequestType::kMicStream:
      return "microphone";
    case permissions::RequestType::kNotifications:
      return "notifications";
    default: {
      const char* key = permissions::PermissionKeyForRequestType(type);
      return key ? key : "";
    }
  }
}

int g_next_prompt_id = 0;

class ShellPermissionPrompt : public permissions::PermissionPrompt {
 public:
  ShellPermissionPrompt(content::WebContents* web_contents, Delegate* delegate)
      : web_contents_(web_contents), delegate_(delegate), id_(++g_next_prompt_id) {
    Prompts()[web_contents_] = this;
    NotifyLater();
  }
  ShellPermissionPrompt(const ShellPermissionPrompt&) = delete;
  ShellPermissionPrompt& operator=(const ShellPermissionPrompt&) = delete;
  ~ShellPermissionPrompt() override {
    auto it = Prompts().find(web_contents_);
    if (it != Prompts().end() && it->second == this) Prompts().erase(it);
    NotifyLater();
  }

  int id() const { return id_; }
  Delegate* delegate() const { return delegate_; }

  // permissions::PermissionPrompt:
  bool UpdateAnchor() override { return true; }
  TabSwitchingBehavior GetTabSwitchingBehavior() override {
    return TabSwitchingBehavior::kDestroyPromptButKeepRequestPending;
  }
  permissions::PermissionPromptDisposition GetPromptDisposition() const override {
    return permissions::PermissionPromptDisposition::ANCHORED_BUBBLE;
  }
  bool IsAskPrompt() const override { return true; }
  std::optional<gfx::Rect> GetViewBoundsInScreen() const override {
    return std::nullopt;
  }
  std::vector<permissions::ElementAnchoredBubbleVariant> GetPromptVariants()
      const override {
    return {};
  }
  std::optional<permissions::feature_params::PermissionElementPromptPosition>
  GetPromptPosition() const override {
    return std::nullopt;
  }

 private:
  const raw_ptr<content::WebContents> web_contents_;
  const raw_ptr<Delegate> delegate_;
  const int id_;
};

}  // namespace

std::unique_ptr<permissions::PermissionPrompt> MaybeCreatePermissionPrompt(
    BrowserWindowInterface* browser,
    content::WebContents* web_contents,
    permissions::PermissionPrompt::Delegate* delegate) {
  if (!browser || !web_contents || !delegate ||
      !WebUIBrowserWindow::FromBrowser(browser) || delegate->Requests().empty()) {
    return nullptr;
  }
  return std::make_unique<ShellPermissionPrompt>(web_contents, delegate);
}

std::optional<base::DictValue> DescribePermissionPrompt(
    content::WebContents* web_contents) {
  const auto it = Prompts().find(web_contents);
  if (it == Prompts().end()) return std::nullopt;
  auto* delegate = it->second->delegate();
  const GURL origin_url = delegate->GetRequestingOrigin();
  base::ListValue names;
  std::set<std::string> seen;
  for (const auto& request : delegate->Requests()) {
    std::string name = PermissionName(request->request_type());
    if (!name.empty() && seen.insert(name).second) names.Append(name);
  }
  if (names.empty()) return std::nullopt;
  base::DictValue prompt;
  prompt.Set("id", it->second->id());
  prompt.Set("origin", url::Origin::Create(origin_url).Serialize());
  prompt.Set("domain", origin_url.host());
  prompt.Set("permissions", std::move(names));
  return prompt;
}

bool RespondToPermissionPrompt(content::WebContents* web_contents,
                               int id,
                               std::string_view decision) {
  const auto it = Prompts().find(web_contents);
  if (it == Prompts().end() || it->second->id() != id) return false;
  auto* delegate = it->second->delegate();
  const PromptOptions none = std::monostate();
  // The calls below can destroy the prompt; do not touch |it| afterwards.
  if (decision == "allow") {
    const bool with_options =
        !delegate->Requests().empty() &&
        delegate->Requests()[0]->GetContentSettingsType() ==
            ContentSettingsType::GEOLOCATION_WITH_OPTIONS;
    delegate->Accept(with_options
                         ? PromptOptions(GeolocationPromptOptions{
                               .selected_accuracy = GeolocationAccuracy::kPrecise})
                         : none);
  } else if (decision == "block") {
    delegate->Deny(none);
  } else if (decision == "dismiss") {
    delegate->Dismiss(none);
  } else {
    return false;
  }
  return true;
}

base::CallbackListSubscription OnPermissionPromptsChanged(
    base::RepeatingClosure callback) {
  return Listeners().Add(std::move(callback));
}

}  // namespace aruni
