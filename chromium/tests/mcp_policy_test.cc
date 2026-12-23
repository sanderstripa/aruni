// Host-compiler test for Stage 1 MCP policy. No Chromium toolchain required.
#include "aruni_mcp_policy.h"

#include <iostream>
#include <string>

using aruni::mcp::CheckOrigin;
using aruni::mcp::ConstantTimeEquals;
using aruni::mcp::EvaluateNavigate;
using aruni::mcp::IsForbiddenCapability;
using aruni::mcp::IsStage1Tool;
using aruni::mcp::LooksLikeLoginPage;
using aruni::mcp::MayOperateOnProfile;
using aruni::mcp::NavigateDecision;
using aruni::mcp::OriginStatus;
using aruni::mcp::OwnerMayChangeMcpRights;

namespace {
int failures = 0;
void Expect(bool condition, const char* message) {
  if (!condition) {
    std::cerr << "FAIL: " << message << "\n";
    ++failures;
  }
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
  Expect(EvaluateNavigate("https://example.com", false) == NavigateDecision::kAllow,
         "stage 1 http allowed");
  Expect(EvaluateNavigate("file:///tmp", false) == NavigateDecision::kDenyScheme,
         "file denied");
  Expect(EvaluateNavigate("https://example.com", true) == NavigateDecision::kDenyHook,
         "allowlist hook");
  Expect(LooksLikeLoginPage(true, "https://example.com", "Home"), "password field");
  Expect(MayOperateOnProfile(true, false), "ai profile");
  Expect(!MayOperateOnProfile(false, false), "main profile denied");
  Expect(!OwnerMayChangeMcpRights(true), "agent cannot change rights");
  if (failures) {
    return 1;
  }
  std::cout << "mcp policy tests passed\n";
  return 0;
}
