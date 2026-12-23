// Host-compiler test for MCP policy, allowlist matching and audit redaction.
#include "aruni_mcp_policy.h"

#include <iostream>
#include <string>
#include <vector>

using aruni::mcp::AccessLevel;
using aruni::mcp::AllowlistAllows;
using aruni::mcp::AllowlistEntry;
using aruni::mcp::AuditEntryExpired;
using aruni::mcp::AuditRecordLooksSafe;
using aruni::mcp::CanonicalHost;
using aruni::mcp::CheckOrigin;
using aruni::mcp::ConstantTimeEquals;
using aruni::mcp::EvaluateNavigate;
using aruni::mcp::IsForbiddenCapability;
using aruni::mcp::IsStage1Tool;
using aruni::mcp::LooksLikeLoginPage;
using aruni::mcp::MayOperateOnProfile;
using aruni::mcp::NavigateDecision;
using aruni::mcp::OriginOnly;
using aruni::mcp::OriginStatus;
using aruni::mcp::OwnerMayChangeMcpRights;
using aruni::mcp::ParseAllowlistInput;
using aruni::mcp::SanitizeAuditSite;
using aruni::mcp::SitePolicy;
using aruni::mcp::ToolEnabled;

namespace {
int failures = 0;
void Expect(bool condition, const char* message) {
  if (!condition) {
    std::cerr << "FAIL: " << message << "\n";
    ++failures;
  }
}

AllowlistEntry Entry(const char* input, bool sub = false, const char* level = "read") {
  AllowlistEntry entry;
  std::string error;
  if (!ParseAllowlistInput(input, sub, level, &entry, &error)) {
    std::cerr << "FAIL: parse " << input << " (" << error << ")\n";
    ++failures;
  }
  return entry;
}
}  // namespace

int main() {
  Expect(CheckOrigin("") == OriginStatus::kAllow, "empty origin");
  Expect(CheckOrigin("http://127.0.0.1:9") == OriginStatus::kAllow, "loopback origin");
  Expect(CheckOrigin("https://evil.example") == OriginStatus::kReject, "remote origin");
  Expect(ConstantTimeEquals("abcd", "abcd"), "equal keys");
  Expect(!ConstantTimeEquals("abcd", "abce"), "unequal keys");
  Expect(IsStage1Tool("page_read"), "page_read allowed");
  Expect(!IsStage1Tool("passwords"), "passwords not a stage 1 tool");
  Expect(IsForbiddenCapability("document.cookie"), "cookie forbidden");
  Expect(IsForbiddenCapability("audit_log"), "agent cannot call audit tools");
  Expect(EvaluateNavigate("https://example.com", false) == NavigateDecision::kAllow,
         "owner can restore unrestricted http");
  Expect(EvaluateNavigate("file:///tmp", false) == NavigateDecision::kDenyScheme,
         "file denied");
  Expect(EvaluateNavigate("https://example.com", true) == NavigateDecision::kDenyAllowlist,
         "empty allowlist denies by default");
  Expect(EvaluateNavigate("about:blank", true) == NavigateDecision::kAllow,
         "about:blank allowed");
  Expect(LooksLikeLoginPage(true, "https://example.com", "Home"), "password field");
  Expect(MayOperateOnProfile(true, false), "ai profile");
  Expect(!MayOperateOnProfile(false, false), "main profile denied");
  Expect(!OwnerMayChangeMcpRights(true), "agent cannot change rights");

  SitePolicy policy;
  policy.entries.push_back(Entry("example.com"));
  policy.entries.push_back(Entry("*.example.org"));
  policy.entries.push_back(Entry("пример.рф"));
  policy.entries.push_back(Entry("https://secure.example:8443"));

  Expect(AllowlistAllows("https://example.com/path?q=1", policy, AccessLevel::kRead),
         "exact host");
  Expect(!AllowlistAllows("https://www.example.com/", policy, AccessLevel::kRead),
         "subdomain denied without flag");
  Expect(AllowlistAllows("https://www.example.org/a", policy, AccessLevel::kRead),
         "wildcard subdomain");
  Expect(!AllowlistAllows("https://example.org.evil.test/", policy, AccessLevel::kRead),
         "suffix trick denied");
  Expect(!AllowlistAllows("https://notexample.com/", policy, AccessLevel::kRead),
         "prefix trick denied");
  Expect(CanonicalHost("пример.рф") == "xn--e1afmkfd.xn--p1ai", "idn to punycode");
  Expect(AllowlistAllows("https://пример.рф/", policy, AccessLevel::kRead),
         "idn host matches punycode entry");
  Expect(AllowlistAllows("https://xn--e1afmkfd.xn--p1ai/", policy, AccessLevel::kRead),
         "punycode url matches idn entry");
  Expect(AllowlistAllows("https://secure.example:8443/x", policy, AccessLevel::kRead),
         "explicit port");
  Expect(!AllowlistAllows("https://secure.example/", policy, AccessLevel::kRead),
         "default port does not match explicit port");
  Expect(EvaluateNavigate("https://user:pass@example.com", policy) ==
             NavigateDecision::kDenyCredentials,
         "userinfo denied");
  Expect(EvaluateNavigate("https://example.com:@evil.test/", policy) !=
             NavigateDecision::kAllow,
         "userinfo host confusion denied");
  Expect(OriginOnly("https://example.com/secret?token=1#x") == "https://example.com",
         "origin strips path and query");
  Expect(SanitizeAuditSite("https://example.com/secret?token=1") == "https://example.com",
         "audit site is origin only");
  Expect(AuditRecordLooksSafe("Hermes", "navigate", "https://example.com", "blocked",
                              "blocked-by-allowlist"),
         "safe audit row");
  Expect(!AuditRecordLooksSafe("Hermes", "navigate", "https://example.com/secret", "ok", "n/a"),
         "path must not be stored");
  Expect(!AuditRecordLooksSafe("Bearer abc", "navigate", "https://example.com", "ok", "n/a"),
         "secrets must not be stored");
  Expect(AuditEntryExpired(100, 100 + 31 * 24 * 60 * 60), "older than 30 days expires");
  Expect(!AuditEntryExpired(100, 100 + 10 * 24 * 60 * 60), "recent row kept");
  Expect(!ToolEnabled("navigate", {"navigate"}), "owner can disable a tool");
  Expect(ToolEnabled("navigate", {}), "tools on by default");

  SitePolicy redirect = policy;
  Expect(AllowlistAllows("https://example.com/start", redirect, AccessLevel::kRead),
         "allowed start");
  Expect(!AllowlistAllows("https://evil.test/landing", redirect, AccessLevel::kRead),
         "redirect target denied");

  if (failures) {
    return 1;
  }
  std::cout << "mcp policy tests passed\n";
  return 0;
}
