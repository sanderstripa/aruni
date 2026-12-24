// Browser-process MCP host: owner settings, AI profile, Stop, login banner.
#ifndef CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MCP_HOST_H_
#define CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MCP_HOST_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/functional/callback.h"
#include "base/values.h"
#include "chrome/browser/ui/webui_browser/aruni_mcp_policy.h"

class BrowserWindowInterface;
class Profile;

// Forward-declared at global scope: inside namespace aruni a nested
// declaration would create a distinct aruni::content namespace.
namespace content {
class FileSelectListener;
class RenderFrameHost;
}  // namespace content

namespace aruni {

void EnsureMcpHostStarted();
void ShutdownMcpHost();

bool IsAiProfile(const Profile* profile);
bool IsMcpEnabled();
bool IsMcpListening();
int McpBoundPort();

mcp::SitePolicy CurrentMcpSitePolicy();
std::vector<std::string> CurrentMcpDisabledTools();
bool McpToolEnabled(std::string_view name);
void SetCurrentMcpClientName(std::string name);
std::string CurrentMcpClientName();

base::DictValue McpSettingsSnapshot();
base::DictValue SetMcpEnabled(Profile* caller, bool enabled);
base::DictValue IssueMcpKey(Profile* caller);
base::DictValue RevokeMcpKey(Profile* caller);
base::DictValue OpenAiProfileWindow(Profile* caller);
base::DictValue SetMcpAllowlistEnabled(Profile* caller, bool enabled);
base::DictValue AddMcpAllowlistEntry(Profile* caller, const base::DictValue& entry);
base::DictValue UpdateMcpAllowlistEntry(Profile* caller, const base::DictValue& entry);
base::DictValue RemoveMcpAllowlistEntry(Profile* caller, const base::DictValue& entry);
base::DictValue SetMcpToolEnabled(Profile* caller, std::string_view tool, bool enabled);
base::DictValue QueryMcpAuditForOwner(Profile* caller, const base::DictValue& filter);
base::DictValue ExportMcpAuditForOwner(Profile* caller, const base::DictValue& filter);
base::DictValue ClearMcpAuditForOwner(Profile* caller);

void StopMcpFromOwner(Profile* caller);
void SetLoginRequiredBanner(bool required, std::string url);
bool LoginRequiredBanner();
std::string LoginRequiredUrl();

struct McpConfirmPrompt {
  int id = 0;
  std::string site;
  std::string action;
  std::string element;
  std::string client;
  std::string tool;
  std::string kind;
};

std::optional<McpConfirmPrompt> PendingMcpConfirmPrompt();
void RequestMcpConfirmation(McpConfirmPrompt prompt,
                            base::OnceCallback<void(std::string decision)> done);
bool RespondMcpConfirmation(Profile* caller, int id, std::string_view decision);
void CancelMcpConfirmation(std::string_view decision);

std::string McpFilesFolderPath();
base::DictValue OpenMcpFilesFolder(Profile* caller);
void SetPendingAiUpload(std::string path);
std::string TakePendingAiUpload();
bool ConfineAiDownloadPath(std::string_view path);
void ApplyAiDownloadFolder(Profile* profile);


// Answers an AI-profile file chooser with the owner-confirmed upload file.
// Returns true when the chooser was handled and the native picker must not open.
bool MaybeInterceptAiFileChooser(content::RenderFrameHost* render_frame_host,
                                 content::FileSelectListener* listener);

void RegisterAiWindow(BrowserWindowInterface* browser);
void UnregisterAiWindow(BrowserWindowInterface* browser);
BrowserWindowInterface* FindAiBrowser();
void EnsureAiProfileWindow(base::OnceCallback<void(BrowserWindowInterface*)> done);

using McpStateCallback = base::RepeatingClosure;
void AddMcpStateObserver(McpStateCallback callback);

}  // namespace aruni

#endif  // CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MCP_HOST_H_
