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
using aruni::mcp::ConfirmKind;
using aruni::mcp::ElementInfo;
using aruni::mcp::EvaluateConfirmation;
using aruni::mcp::IsKnownTool;
using aruni::mcp::IsSensitiveField;
using aruni::mcp::IsStage3Tool;
using aruni::mcp::PathIsInsideFolder;
using aruni::mcp::RequiredLevelForTool;
using aruni::mcp::SanitizeDownloadName;
using aruni::mcp::SensitiveFieldError;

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
  Expect(IsStage3Tool("click") && IsKnownTool("upload"), "stage 3 tools exist");
  Expect(!IsForbiddenCapability("click") && !IsForbiddenCapability("download"),
         "stage 3 actions are not forbidden capabilities");
  Expect(IsForbiddenCapability("passwords"), "password manager stays forbidden");
  Expect(ToolEnabled("click", {}), "stage 3 tools on by default");
  Expect(!ToolEnabled("click", {"click"}), "owner can disable click");
  Expect(RequiredLevelForTool("click") == AccessLevel::kAct, "click needs act");
  Expect(RequiredLevelForTool("page_read") == AccessLevel::kRead, "read stays read");

  ElementInfo password;
  password.tag = "input";
  password.type = "password";
  password.described = true;
  Expect(IsSensitiveField(password), "password field refused");
  Expect(SensitiveFieldError(password).find("Password") != std::string::npos,
         "password error is clear");

  ElementInfo card;
  card.tag = "input";
  card.type = "text";
  card.autocomplete = "cc-number";
  card.described = true;
  Expect(IsSensitiveField(card), "cc autocomplete refused");

  ElementInfo search;
  search.tag = "input";
  search.type = "text";
  search.name = "q";
  search.text = "Search";
  search.described = true;
  Expect(!IsSensitiveField(search), "ordinary field allowed");
  Expect(!EvaluateConfirmation("type", search, "https://shop.example/cart", false, false).needed,
         "plain typing needs no confirm");

  ElementInfo submit;
  submit.tag = "button";
  submit.type = "submit";
  submit.text = "Continue";
  submit.in_form = true;
  submit.form_method = "post";
  submit.described = true;
  const auto submit_confirm =
      EvaluateConfirmation("click", submit, "https://shop.example/form", false, false);
  Expect(submit_confirm.needed && submit_confirm.kind == ConfirmKind::kSubmit,
         "form submit needs confirmation");

  ElementInfo buy;
  buy.tag = "button";
  buy.text = "Оплатить заказ";
  buy.described = true;
  Expect(EvaluateConfirmation("click", buy, "https://shop.example/", false, false).kind ==
             ConfirmKind::kPurchase,
         "purchase needs confirmation");

  ElementInfo wipe;
  wipe.tag = "button";
  wipe.text = "Delete account";
  wipe.described = true;
  Expect(EvaluateConfirmation("click", wipe, "https://shop.example/", false, false).kind ==
             ConfirmKind::kDelete,
         "delete needs confirmation");

  ElementInfo away;
  away.tag = "a";
  away.text = "Docs";
  away.href = "https://other.example/out";
  away.described = true;
  Expect(EvaluateConfirmation("click", away, "https://shop.example/page", false, false).kind ==
             ConfirmKind::kCrossOrigin,
         "cross-origin click needs confirmation");

  ElementInfo vague;
  vague.tag = "div";
  Expect(EvaluateConfirmation("click", vague, "https://shop.example/", false, true).needed,
         "coordinate click is unclear");

  ElementInfo hidden_submit = submit;
  hidden_submit.hidden = true;
  hidden_submit.text = "Continue";
  Expect(EvaluateConfirmation("click", hidden_submit, "https://shop.example/", false, false).needed,
         "hidden submit still needs confirmation");

  ElementInfo file;
  file.tag = "a";
  file.text = "Invoice";
  file.download = true;
  file.described = true;
  Expect(EvaluateConfirmation("click", file, "https://shop.example/", false, false).kind ==
             ConfirmKind::kDownload,
         "download click needs confirmation");
  Expect(EvaluateConfirmation("download", file, "https://shop.example/", false, false).needed,
         "download tool always confirms");
  Expect(EvaluateConfirmation("upload", file, "https://shop.example/", false, false).kind ==
             ConfirmKind::kUpload,
         "upload always confirms");
  Expect(EvaluateConfirmation("type", search, "https://shop.example/", true, false).needed,
         "type with submit needs confirmation");

  Expect(PathIsInsideFolder("C:/Users/me/Aruni AI", "C:/Users/me/Aruni AI/invoice.pdf"),
         "file inside folder");
  Expect(!PathIsInsideFolder("C:/Users/me/Aruni AI", "C:/Users/me/Aruni AI/../secret.txt"),
         "parent escape denied");
  Expect(!PathIsInsideFolder("C:/Users/me/Aruni AI", "C:/Users/me/Downloads/invoice.pdf"),
         "outside folder denied");
  Expect(!PathIsInsideFolder("C:/Users/me/Aruni AI", "C:/Users/me/Aruni AI Extra/x"),
         "prefix sibling denied");
  Expect(SanitizeDownloadName("..\\evil.exe") == "evil.exe", "download name strips separators");
  Expect(SanitizeDownloadName("../secret.txt") == "secret.txt", "download name drops parent refs");

  SitePolicy read_only;
  read_only.entries.push_back(Entry("docs.example", false, "read"));
  Expect(AllowlistAllows("https://docs.example/", read_only, AccessLevel::kRead),
         "read site allows read");
  Expect(!AllowlistAllows("https://docs.example/", read_only, AccessLevel::kAct),
         "read-only site refuses actions");
  SitePolicy act;
  act.entries.push_back(Entry("docs.example", false, "act"));
  Expect(AllowlistAllows("https://docs.example/", act, AccessLevel::kAct),
         "act site allows actions");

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
