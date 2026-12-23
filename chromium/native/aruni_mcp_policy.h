// Standalone MCP policy. No Chromium headers: unit-tested with a host compiler.
#ifndef CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MCP_POLICY_H_
#define CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MCP_POLICY_H_

#include <cstdint>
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
inline constexpr char kAllowlistEnabledPref[] = "aruni.mcp.allowlist_enabled";
inline constexpr char kAllowlistPref[] = "aruni.mcp.allowlist";
inline constexpr char kToolsPref[] = "aruni.mcp.tools";
inline constexpr int kAuditRetentionDays = 30;

enum class OriginStatus { kAllow, kReject };

// Empty Origin is allowed (native clients). Present Origin must be loopback HTTP.
OriginStatus CheckOrigin(std::string_view origin);

bool ConstantTimeEquals(std::string_view left, std::string_view right);

bool IsStage1Tool(std::string_view name);
bool IsForbiddenCapability(std::string_view name);
std::vector<std::string_view> Stage1Tools();

enum class AccessLevel { kRead, kAct };

struct AllowlistEntry {
  std::string host;
  std::string scheme;
  int port = 0;
  bool include_subdomains = false;
  std::string level = "read";
};

struct SitePolicy {
  // Safer default: deny by default once the allowlist is on.
  bool allowlist_enabled = true;
  std::vector<AllowlistEntry> entries;
};

enum class NavigateDecision {
  kAllow,
  kDenyScheme,
  kDenyCredentials,
  kDenyAllowlist,
  kDenyInvalid
};

struct ParsedUrl {
  bool ok = false;
  bool credentials = false;
  std::string scheme;
  std::string host;
  int port = 0;
  std::string origin;
};

ParsedUrl ParseHttpUrl(std::string_view url);
std::string OriginOnly(std::string_view url);
std::string CanonicalHost(std::string_view host);
bool ParseAllowlistInput(std::string_view input,
                         bool include_subdomains,
                         std::string_view level,
                         AllowlistEntry* out,
                         std::string* error);
bool HostMatches(const AllowlistEntry& entry, std::string_view host, int port,
                 std::string_view scheme);
const AllowlistEntry* FindAllowlistMatch(const SitePolicy& policy,
                                         std::string_view url);
bool AllowlistAllows(std::string_view url, const SitePolicy& policy,
                     AccessLevel needed);

// Stage 2: scheme/credentials checks, then the owner allowlist when enabled.
// `allowlist_enabled=false` is the explicit owner choice that restores
// unrestricted http(s) inside the AI profile.
NavigateDecision EvaluateNavigate(std::string_view url, bool allowlist_enabled);
NavigateDecision EvaluateNavigate(std::string_view url, const SitePolicy& policy,
                                  AccessLevel needed = AccessLevel::kRead);

bool ToolEnabled(std::string_view name, const std::vector<std::string>& disabled_tools);
AccessLevel RequiredLevelForTool(std::string_view name);

bool LooksLikeLoginPage(bool has_password_field,
                        std::string_view url,
                        std::string_view title);

bool MayOperateOnProfile(bool target_is_ai_profile, bool target_is_off_the_record);
bool OwnerMayChangeMcpRights(bool caller_is_ai_profile);

std::string RedactSecrets(std::string_view text);
std::string SanitizeAuditClient(std::string_view name);
std::string SanitizeAuditSite(std::string_view url_or_origin);
bool AuditResultAllowed(std::string_view result);
bool AuditRecordLooksSafe(std::string_view client,
                          std::string_view tool,
                          std::string_view site,
                          std::string_view result,
                          std::string_view owner_decision);
std::int64_t AuditCutoffUnix(std::int64_t now_unix, int retention_days = kAuditRetentionDays);
bool AuditEntryExpired(std::int64_t entry_unix, std::int64_t now_unix,
                       int retention_days = kAuditRetentionDays);

}  // namespace aruni::mcp

#endif  // CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MCP_POLICY_H_
