// Browser-process MCP host: owner settings, AI profile, Stop, login banner.
#ifndef CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MCP_HOST_H_
#define CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MCP_HOST_H_

#include <string>

#include "base/functional/callback.h"
#include "base/values.h"

class BrowserWindowInterface;
class Profile;

namespace aruni {

void EnsureMcpHostStarted();
void ShutdownMcpHost();

bool IsAiProfile(const Profile* profile);
bool IsMcpEnabled();
bool IsMcpListening();
int McpBoundPort();

base::DictValue McpSettingsSnapshot();
base::DictValue SetMcpEnabled(Profile* caller, bool enabled);
base::DictValue IssueMcpKey(Profile* caller);
base::DictValue RevokeMcpKey(Profile* caller);
base::DictValue OpenAiProfileWindow(Profile* caller);

void StopMcpFromOwner(Profile* caller);
void SetLoginRequiredBanner(bool required, std::string url);
bool LoginRequiredBanner();
std::string LoginRequiredUrl();

void RegisterAiWindow(BrowserWindowInterface* browser);
void UnregisterAiWindow(BrowserWindowInterface* browser);
BrowserWindowInterface* FindAiBrowser();
void EnsureAiProfileWindow(base::OnceCallback<void(BrowserWindowInterface*)> done);

using McpStateCallback = base::RepeatingClosure;
void AddMcpStateObserver(McpStateCallback callback);

}  // namespace aruni

#endif  // CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MCP_HOST_H_
