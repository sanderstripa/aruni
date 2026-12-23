// Blocks AI-profile main-frame navigations and redirects that miss the allowlist.
#ifndef CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MCP_THROTTLE_H_
#define CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MCP_THROTTLE_H_

namespace content {
class NavigationThrottleRegistry;
}

namespace aruni {

void MaybeAddMcpNavigationThrottle(content::NavigationThrottleRegistry& registry);

}  // namespace aruni

#endif  // CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MCP_THROTTLE_H_
