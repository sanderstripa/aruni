// Copyright 2026 Aruni
// Site permission requests (camera, microphone, location, notifications) are
// answered in the Aruni shell prompt. Webium has no
// location bar or bubble anchor, so Chromium's own prompt never appears there.

#ifndef CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_PERMISSION_PROMPT_H_
#define CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_PERMISSION_PROMPT_H_

#include <memory>
#include <optional>
#include <string_view>

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/values.h"
#include "components/permissions/permission_prompt.h"

class BrowserWindowInterface;

namespace content {
class WebContents;
}

namespace aruni {

// Returns the Aruni shell prompt for tabs of a Aruni (WebUI) window, or
// nullptr so the caller falls back to Chromium's own prompt.
std::unique_ptr<permissions::PermissionPrompt> MaybeCreatePermissionPrompt(
    BrowserWindowInterface* browser,
    content::WebContents* web_contents,
    permissions::PermissionPrompt::Delegate* delegate);

// The pending request for the shell (`permissionPrompt` state), if any.
std::optional<base::DictValue> DescribePermissionPrompt(
    content::WebContents* web_contents);

// Applies "allow", "block" or "dismiss". False if the request is gone.
bool RespondToPermissionPrompt(content::WebContents* web_contents,
                               int id,
                               std::string_view decision);

// Runs |callback| (asynchronously) whenever a prompt appears or disappears.
base::CallbackListSubscription OnPermissionPromptsChanged(
    base::RepeatingClosure callback);

}  // namespace aruni

#endif  // CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_PERMISSION_PROMPT_H_
