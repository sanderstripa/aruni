// Standalone MCP Stage 1 policy. No Chromium headers: unit-tested with a host compiler.
#ifndef CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MCP_POLICY_H_
#define CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MCP_POLICY_H_

#include <string>
#include <string_view>
#include <vector>

namespace aruni::mcp {

inline constexpr char kProtocolVersion[] = "2026-07-28";
inline constexpr int kDefaultPort = 17321;
inline constexpr char kEndpointPath[] = "/mcp";
inline constexpr char kAiProfilePref[] = "aruni.ai_profile";
inline constexpr char kMcpEnabledPref[] = "aruni.mcp.enabled";
inline constexpr char kMcpPortPref[] = "aruni.mcp.port";
inline constexpr char kMcpKeyHashPref[] = "aruni.mcp.key_hash";
inline constexpr char kMcpAiProfilePathPref[] = "aruni.mcp.ai_profile_path";
inline constexpr char kLoginRequiredPref[] = "aruni.mcp.login_required";

enum class OriginStatus { kAllow, kReject };

// Empty Origin is allowed (native clients). Present Origin must be loopback HTTP.
OriginStatus CheckOrigin(std::string_view origin);

bool ConstantTimeEquals(std::string_view left, std::string_view right);

bool IsStage1Tool(std::string_view name);
bool IsForbiddenCapability(std::string_view name);
std::vector<std::string_view> Stage1Tools();

enum class NavigateDecision { kAllow, kDenyScheme, kDenyCredentials, kDenyHook };

// Stage 1: http(s) inside the AI profile is allowed. The allowlist hook is
// present and currently unused; later stages set allowlist_enabled.
NavigateDecision EvaluateNavigate(std::string_view url, bool allowlist_enabled);

bool LooksLikeLoginPage(bool has_password_field,
                        std::string_view url,
                        std::string_view title);

bool MayOperateOnProfile(bool target_is_ai_profile, bool target_is_off_the_record);
bool OwnerMayChangeMcpRights(bool caller_is_ai_profile);

std::string RedactSecrets(std::string_view text);

}  // namespace aruni::mcp

#endif  // CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MCP_POLICY_H_
