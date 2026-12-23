#include "chrome/browser/ui/webui_browser/aruni_mcp_throttle.h"

#include <memory>

#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/webui_browser/aruni_mcp_audit.h"
#include "chrome/browser/ui/webui_browser/aruni_mcp_host.h"
#include "chrome/browser/ui/webui_browser/aruni_mcp_policy.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/web_contents.h"

namespace aruni {
namespace {

class McpNavigationThrottle : public content::NavigationThrottle {
 public:
  explicit McpNavigationThrottle(content::NavigationThrottleRegistry& registry)
      : content::NavigationThrottle(registry) {}

  ThrottleCheckResult WillStartRequest() override { return Check("navigate"); }
  ThrottleCheckResult WillRedirectRequest() override { return Check("navigate"); }

  const char* GetNameForLogging() override { return "AruniMcpAllowlistThrottle"; }

 private:
  ThrottleCheckResult Check(const char* tool) {
    auto* handle = navigation_handle();
    if (!handle || !handle->IsInPrimaryMainFrame()) {
      return PROCEED;
    }
    const auto url = handle->GetURL().spec();
    const auto decision =
        mcp::EvaluateNavigate(url, CurrentMcpSitePolicy(), mcp::AccessLevel::kRead);
    if (decision == mcp::NavigateDecision::kAllow) {
      return PROCEED;
    }
    RecordMcpAudit({.client = CurrentMcpClientName(),
                    .tool = tool,
                    .site = url,
                    .result = "blocked",
                    .owner_decision = "blocked-by-allowlist"});
    return BLOCK_REQUEST;
  }
};

}  // namespace

void MaybeAddMcpNavigationThrottle(content::NavigationThrottleRegistry& registry) {
  auto* contents = registry.GetNavigationHandle().GetWebContents();
  if (!contents) {
    return;
  }
  auto* profile = Profile::FromBrowserContext(contents->GetBrowserContext());
  if (!IsAiProfile(profile)) {
    return;
  }
  registry.AddThrottle(std::make_unique<McpNavigationThrottle>(registry));
}

}  // namespace aruni
