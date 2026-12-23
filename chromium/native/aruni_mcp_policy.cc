#include "chrome/browser/ui/webui_browser/aruni_mcp_policy.h"

#include <algorithm>
#include <cctype>
#include <string>

namespace aruni::mcp {
namespace {

std::string Lower(std::string_view value) {
  std::string out(value);
  std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return out;
}

bool StartsWith(std::string_view value, std::string_view prefix) {
  return value.size() >= prefix.size() && value.substr(0, prefix.size()) == prefix;
}

bool HostIsLoopback(std::string_view host) {
  return host == "127.0.0.1" || host == "localhost" || host == "[::1]" || host == "::1";
}

}  // namespace

OriginStatus CheckOrigin(std::string_view origin) {
  if (origin.empty() || origin == "null") {
    return OriginStatus::kAllow;
  }
  const auto lower = Lower(origin);
  if (!StartsWith(lower, "http://") && !StartsWith(lower, "https://")) {
    return OriginStatus::kReject;
  }
  const auto scheme_end = lower.find("://");
  auto rest = lower.substr(scheme_end + 3);
  const auto slash = rest.find('/');
  if (slash != std::string_view::npos) {
    rest = rest.substr(0, slash);
  }
  std::string_view host = rest;
  if (!rest.empty() && rest.front() == '[') {
    const auto close = rest.find(']');
    if (close == std::string_view::npos) {
      return OriginStatus::kReject;
    }
    host = rest.substr(0, close + 1);
  } else {
    const auto colon = rest.rfind(':');
    if (colon != std::string_view::npos) {
      host = rest.substr(0, colon);
    }
  }
  return HostIsLoopback(host) ? OriginStatus::kAllow : OriginStatus::kReject;
}

bool ConstantTimeEquals(std::string_view left, std::string_view right) {
  if (left.size() != right.size()) {
    return false;
  }
  unsigned char diff = 0;
  for (size_t i = 0; i < left.size(); ++i) {
    diff |= static_cast<unsigned char>(left[i] ^ right[i]);
  }
  return diff == 0;
}

bool IsStage1Tool(std::string_view name) {
  for (const auto tool : Stage1Tools()) {
    if (tool == name) {
      return true;
    }
  }
  return false;
}

bool IsForbiddenCapability(std::string_view name) {
  const auto lower = Lower(name);
  constexpr std::string_view kBlocked[] = {
      "password", "passwords", "cookie", "cookies", "cdp", "devtools",
      "debugger", "chrome.debugger", "storage", "localstorage",
      "sessionstorage", "history", "bookmark", "download", "click", "type",
      "evaluate", "runtime.evaluate", "network.getcookies"};
  for (const auto blocked : kBlocked) {
    if (lower == blocked || lower.find(blocked) != std::string::npos) {
      return true;
    }
  }
  return false;
}

std::vector<std::string_view> Stage1Tools() {
  return {"tabs_list", "tab_open", "tab_close", "navigate", "page_read", "screenshot"};
}

NavigateDecision EvaluateNavigate(std::string_view url, bool allowlist_enabled) {
  const auto lower = Lower(url);
  if (lower.find('@') != std::string::npos &&
      (StartsWith(lower, "http://") || StartsWith(lower, "https://"))) {
    const auto scheme = lower.find("://");
    const auto rest = lower.substr(scheme + 3);
    const auto slash = rest.find('/');
    const auto authority = slash == std::string::npos ? rest : rest.substr(0, slash);
    if (authority.find('@') != std::string::npos) {
      return NavigateDecision::kDenyCredentials;
    }
  }
  if (!StartsWith(lower, "http://") && !StartsWith(lower, "https://") &&
      lower != "about:blank") {
    return NavigateDecision::kDenyScheme;
  }
  // Later stages replace this with the owner site allowlist. Stage 1 keeps the
  // hook and leaves navigation unrestricted inside the AI profile.
  if (allowlist_enabled) {
    return NavigateDecision::kDenyHook;
  }
  return NavigateDecision::kAllow;
}

bool LooksLikeLoginPage(bool has_password_field,
                        std::string_view url,
                        std::string_view title) {
  if (has_password_field) {
    return true;
  }
  const auto hay = Lower(std::string(url) + " " + std::string(title));
  constexpr std::string_view kHints[] = {"/login", "/signin", "/sign-in", "/auth",
                                         "войти", "вход", "sign in", "log in"};
  for (const auto hint : kHints) {
    if (hay.find(hint) != std::string::npos) {
      return true;
    }
  }
  return false;
}

bool MayOperateOnProfile(bool target_is_ai_profile, bool target_is_off_the_record) {
  return target_is_ai_profile && !target_is_off_the_record;
}

bool OwnerMayChangeMcpRights(bool caller_is_ai_profile) {
  return !caller_is_ai_profile;
}

std::string RedactSecrets(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  const auto lower = Lower(text);
  size_t i = 0;
  while (i < text.size()) {
    const auto cookie = lower.find("cookie:", i);
    const auto password = lower.find("password", i);
    size_t hit = std::string::npos;
    size_t skip = 0;
    if (cookie != std::string::npos) {
      hit = cookie;
      skip = 7;
    }
    if (password != std::string::npos && (hit == std::string::npos || password < hit)) {
      hit = password;
      skip = 8;
    }
    if (hit == std::string::npos) {
      out.append(text.substr(i));
      break;
    }
    out.append(text.substr(i, hit - i));
    out.append("[redacted]");
    i = hit + skip;
    while (i < text.size() && text[i] != '\n') {
      ++i;
    }
  }
  return out;
}

}  // namespace aruni::mcp
