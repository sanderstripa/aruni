#include "chrome/browser/ui/webui_browser/aruni_mcp_policy.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>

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

bool IsHex(char c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

int HexValue(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  return c - 'A' + 10;
}

std::string PercentDecode(std::string_view value) {
  std::string out;
  out.reserve(value.size());
  for (size_t i = 0; i < value.size(); ++i) {
    if (value[i] == '%' && i + 2 < value.size() && IsHex(value[i + 1]) && IsHex(value[i + 2])) {
      out.push_back(static_cast<char>((HexValue(value[i + 1]) << 4) | HexValue(value[i + 2])));
      i += 2;
    } else {
      out.push_back(value[i]);
    }
  }
  return out;
}

bool DecodeUtf8(std::string_view input, std::vector<uint32_t>* out) {
  out->clear();
  size_t i = 0;
  while (i < input.size()) {
    const unsigned char c = static_cast<unsigned char>(input[i]);
    uint32_t cp = 0;
    size_t need = 0;
    if (c < 0x80) {
      cp = c;
      need = 0;
    } else if ((c & 0xE0) == 0xC0) {
      cp = c & 0x1F;
      need = 1;
    } else if ((c & 0xF0) == 0xE0) {
      cp = c & 0x0F;
      need = 2;
    } else if ((c & 0xF8) == 0xF0) {
      cp = c & 0x07;
      need = 3;
    } else {
      return false;
    }
    if (i + need >= input.size()) {
      return false;
    }
    for (size_t j = 1; j <= need; ++j) {
      const unsigned char n = static_cast<unsigned char>(input[i + j]);
      if ((n & 0xC0) != 0x80) {
        return false;
      }
      cp = (cp << 6) | (n & 0x3F);
    }
    out->push_back(cp);
    i += need + 1;
  }
  return true;
}

constexpr int kPunyBase = 36;
constexpr int kPunyTmin = 1;
constexpr int kPunyTmax = 26;
constexpr int kPunySkew = 38;
constexpr int kPunyDamp = 700;
constexpr uint32_t kPunyInitialBias = 72;
constexpr uint32_t kPunyInitialN = 128;

int PunyAdapt(int delta, int num_points, bool first) {
  delta = first ? delta / kPunyDamp : delta / 2;
  delta += delta / num_points;
  int k = 0;
  while (delta > ((kPunyBase - kPunyTmin) * kPunyTmax) / 2) {
    delta /= (kPunyBase - kPunyTmin);
    k += kPunyBase;
  }
  return k + (((kPunyBase - kPunyTmin + 1) * delta) / (delta + kPunySkew));
}

char PunyDigit(int value) {
  return static_cast<char>(value < 26 ? 'a' + value : '0' + (value - 26));
}

bool PunycodeEncode(const std::vector<uint32_t>& input, std::string* output) {
  output->clear();
  uint32_t n = kPunyInitialN;
  int delta = 0;
  int bias = static_cast<int>(kPunyInitialBias);
  size_t handled = 0;
  for (uint32_t cp : input) {
    if (cp < 0x80) {
      output->push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(cp))));
      ++handled;
    }
  }
  const size_t basic = handled;
  if (basic > 0) {
    output->push_back('-');
  }
  while (handled < input.size()) {
    uint32_t m = 0x10FFFF;
    for (uint32_t cp : input) {
      if (cp >= n && cp < m) {
        m = cp;
      }
    }
    if (m == 0x10FFFF) {
      return false;
    }
    delta += static_cast<int>((m - n) * (handled + 1));
    n = m;
    for (uint32_t cp : input) {
      if (cp < n) {
        ++delta;
      }
      if (cp != n) {
        continue;
      }
      int q = delta;
      for (int k = kPunyBase;; k += kPunyBase) {
        const int t = k <= bias ? kPunyTmin : (k >= bias + kPunyTmax ? kPunyTmax : k - bias);
        if (q < t) {
          break;
        }
        output->push_back(PunyDigit(t + ((q - t) % (kPunyBase - t))));
        q = (q - t) / (kPunyBase - t);
      }
      output->push_back(PunyDigit(q));
      bias = PunyAdapt(delta, static_cast<int>(handled + 1), handled == basic);
      delta = 0;
      ++handled;
    }
    ++delta;
    ++n;
  }
  return true;
}

bool LabelToAscii(std::string_view label, std::string* out) {
  bool ascii = true;
  for (unsigned char c : label) {
    if (c >= 0x80) {
      ascii = false;
      break;
    }
  }
  if (ascii) {
    *out = Lower(label);
    return !out->empty();
  }
  std::vector<uint32_t> cps;
  if (!DecodeUtf8(label, &cps) || cps.empty()) {
    return false;
  }
  std::string encoded;
  if (!PunycodeEncode(cps, &encoded) || encoded.empty()) {
    return false;
  }
  *out = "xn--" + encoded;
  return true;
}

int DefaultPort(std::string_view scheme) {
  if (scheme == "https") {
    return 443;
  }
  if (scheme == "http") {
    return 80;
  }
  return 0;
}

bool ParsePort(std::string_view text, int* port) {
  if (text.empty()) {
    return false;
  }
  int value = 0;
  for (char c : text) {
    if (c < '0' || c > '9') {
      return false;
    }
    value = value * 10 + (c - '0');
    if (value > 65535) {
      return false;
    }
  }
  if (value <= 0) {
    return false;
  }
  *port = value;
  return true;
}

std::string MakeOrigin(std::string_view scheme, std::string_view host, int port) {
  std::string origin(scheme);
  origin.append("://");
  origin.append(host);
  if (port > 0 && port != DefaultPort(scheme)) {
    origin.push_back(':');
    origin.append(std::to_string(port));
  }
  return origin;
}

bool LooksLikeSecret(std::string_view text) {
  const auto lower = Lower(text);
  return lower.find("bearer ") != std::string::npos ||
         lower.find("password") != std::string::npos ||
         lower.find("cookie:") != std::string::npos ||
         lower.find("authorization") != std::string::npos;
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
  std::string_view rest = std::string_view(lower).substr(scheme_end + 3);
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

bool IsStage3Tool(std::string_view name) {
  for (const auto tool : Stage3Tools()) {
    if (tool == name) {
      return true;
    }
  }
  return false;
}

bool IsKnownTool(std::string_view name) {
  return IsStage1Tool(name) || IsStage3Tool(name);
}

bool IsForbiddenCapability(std::string_view name) {
  const auto lower = Lower(name);
  constexpr std::string_view kBlocked[] = {
      "password", "passwords", "cookie", "cookies", "cdp", "devtools",
      "debugger", "chrome.debugger", "storage", "localstorage",
      "sessionstorage", "history", "bookmark",
      "evaluate", "runtime.evaluate", "network.getcookies", "audit", "allowlist",
      "autofill", "passwordmanager"};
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

std::vector<std::string_view> Stage3Tools() {
  return {"click", "type", "download", "upload"};
}

std::vector<std::string_view> KnownTools() {
  auto tools = Stage1Tools();
  const auto extra = Stage3Tools();
  tools.insert(tools.end(), extra.begin(), extra.end());
  return tools;
}

std::string CanonicalHost(std::string_view host) {
  std::string decoded = PercentDecode(host);
  while (!decoded.empty() && decoded.back() == '.') {
    decoded.pop_back();
  }
  if (decoded.empty()) {
    return {};
  }
  if (decoded.front() == '[') {
    return Lower(decoded);
  }
  std::string out;
  size_t start = 0;
  while (start <= decoded.size()) {
    const auto dot = decoded.find('.', start);
    const auto label = decoded.substr(start, dot == std::string::npos ? std::string::npos : dot - start);
    std::string ascii;
    if (!LabelToAscii(label, &ascii)) {
      return {};
    }
    if (!out.empty()) {
      out.push_back('.');
    }
    out.append(ascii);
    if (dot == std::string::npos) {
      break;
    }
    start = dot + 1;
  }
  return out;
}

ParsedUrl ParseHttpUrl(std::string_view url) {
  ParsedUrl parsed;
  if (url == "about:blank") {
    parsed.ok = true;
    parsed.scheme = "about";
    parsed.origin = "about:blank";
    return parsed;
  }
  const auto raw = std::string(url);
  const auto scheme_end = raw.find("://");
  if (scheme_end == std::string::npos) {
    return parsed;
  }
  parsed.scheme = Lower(raw.substr(0, scheme_end));
  if (parsed.scheme != "http" && parsed.scheme != "https") {
    return parsed;
  }
  auto rest = std::string_view(raw).substr(scheme_end + 3);
  const auto cut = rest.find_first_of("/?#");
  auto authority = cut == std::string_view::npos ? rest : rest.substr(0, cut);
  if (authority.find('@') != std::string_view::npos) {
    parsed.credentials = true;
    return parsed;
  }
  if (authority.find('\\') != std::string_view::npos) {
    return parsed;
  }
  std::string_view host = authority;
  int port = DefaultPort(parsed.scheme);
  if (!authority.empty() && authority.front() == '[') {
    const auto close = authority.find(']');
    if (close == std::string_view::npos) {
      return parsed;
    }
    host = authority.substr(0, close + 1);
    if (close + 1 < authority.size()) {
      if (authority[close + 1] != ':' || !ParsePort(authority.substr(close + 2), &port)) {
        return parsed;
      }
    }
  } else {
    const auto colon = authority.rfind(':');
    if (colon != std::string_view::npos) {
      host = authority.substr(0, colon);
      if (!ParsePort(authority.substr(colon + 1), &port)) {
        return parsed;
      }
    }
  }
  parsed.host = CanonicalHost(host);
  if (parsed.host.empty()) {
    return parsed;
  }
  parsed.port = port;
  parsed.origin = MakeOrigin(parsed.scheme, parsed.host, parsed.port);
  parsed.ok = true;
  return parsed;
}

std::string OriginOnly(std::string_view url) {
  const auto parsed = ParseHttpUrl(url);
  return parsed.ok ? parsed.origin : std::string();
}

bool ParseAllowlistInput(std::string_view input,
                         bool include_subdomains,
                         std::string_view level,
                         AllowlistEntry* out,
                         std::string* error) {
  auto text = std::string(input);
  while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) {
    text.erase(text.begin());
  }
  while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) {
    text.pop_back();
  }
  if (text.empty()) {
    if (error) {
      *error = "empty";
    }
    return false;
  }
  if (StartsWith(text, "*.")) {
    include_subdomains = true;
    text = text.substr(2);
  }
  std::string url = text;
  if (text.find("://") == std::string::npos) {
    url = "https://" + text;
  }
  const auto parsed = ParseHttpUrl(url);
  if (!parsed.ok || parsed.credentials) {
    if (error) {
      *error = parsed.credentials ? "credentials" : "invalid";
    }
    return false;
  }
  const auto level_lower = Lower(level);
  if (level_lower != "read" && level_lower != "act") {
    if (error) {
      *error = "level";
    }
    return false;
  }
  out->host = parsed.host;
  out->scheme = text.find("://") == std::string::npos ? std::string() : parsed.scheme;
  const bool explicit_port = text.find("://") != std::string::npos
                                 ? (parsed.port != DefaultPort(parsed.scheme))
                                 : (text.find(':') != std::string::npos && text.front() != '[');
  if (text.front() == '[' || text.find("]:") != std::string::npos) {
    out->port = parsed.port != DefaultPort(parsed.scheme) ? parsed.port : 0;
  } else {
    out->port = explicit_port ? parsed.port : 0;
  }
  if (text.find("://") == std::string::npos) {
    const auto colon = text.rfind(':');
    if (colon != std::string::npos && text.find(']') == std::string::npos) {
      int port = 0;
      if (ParsePort(text.substr(colon + 1), &port)) {
        out->port = port;
        out->host = CanonicalHost(text.substr(0, colon));
      }
    }
  }
  out->include_subdomains = include_subdomains;
  out->level = level_lower;
  return !out->host.empty();
}

bool HostMatches(const AllowlistEntry& entry, std::string_view host, int port,
                 std::string_view scheme) {
  if (!entry.scheme.empty() && entry.scheme != scheme) {
    return false;
  }
  if (entry.port > 0 && entry.port != port) {
    return false;
  }
  if (host == entry.host) {
    return true;
  }
  if (!entry.include_subdomains) {
    return false;
  }
  const std::string suffix = "." + entry.host;
  return host.size() > suffix.size() &&
         host.substr(host.size() - suffix.size()) == suffix;
}

const AllowlistEntry* FindAllowlistMatch(const SitePolicy& policy,
                                         std::string_view url) {
  const auto parsed = ParseHttpUrl(url);
  if (!parsed.ok || parsed.scheme == "about") {
    return nullptr;
  }
  const AllowlistEntry* best = nullptr;
  for (const auto& entry : policy.entries) {
    if (!HostMatches(entry, parsed.host, parsed.port, parsed.scheme)) {
      continue;
    }
    if (!best || entry.host.size() > best->host.size()) {
      best = &entry;
    }
  }
  return best;
}

bool AllowlistAllows(std::string_view url, const SitePolicy& policy,
                     AccessLevel needed) {
  if (url == "about:blank") {
    return true;
  }
  const auto parsed = ParseHttpUrl(url);
  if (!parsed.ok || parsed.credentials) {
    return false;
  }
  if (!policy.allowlist_enabled) {
    return true;
  }
  const auto* match = FindAllowlistMatch(policy, url);
  if (!match) {
    return false;
  }
  if (needed == AccessLevel::kAct) {
    return match->level == "act";
  }
  return match->level == "read" || match->level == "act";
}

NavigateDecision EvaluateNavigate(std::string_view url, const SitePolicy& policy,
                                  AccessLevel needed) {
  if (url == "about:blank") {
    return NavigateDecision::kAllow;
  }
  const auto parsed = ParseHttpUrl(url);
  if (parsed.credentials) {
    return NavigateDecision::kDenyCredentials;
  }
  const auto lower = Lower(url);
  if (!StartsWith(lower, "http://") && !StartsWith(lower, "https://")) {
    return NavigateDecision::kDenyScheme;
  }
  if (!parsed.ok) {
    return NavigateDecision::kDenyInvalid;
  }
  if (!AllowlistAllows(url, policy, needed)) {
    return NavigateDecision::kDenyAllowlist;
  }
  return NavigateDecision::kAllow;
}

NavigateDecision EvaluateNavigate(std::string_view url, bool allowlist_enabled) {
  SitePolicy policy;
  policy.allowlist_enabled = allowlist_enabled;
  return EvaluateNavigate(url, policy, AccessLevel::kRead);
}

bool ToolEnabled(std::string_view name, const std::vector<std::string>& disabled_tools) {
  if (!IsKnownTool(name) || IsForbiddenCapability(name)) {
    return false;
  }
  for (const auto& tool : disabled_tools) {
    if (tool == name) {
      return false;
    }
  }
  return true;
}

namespace {

bool ContainsToken(std::string_view hay, std::string_view needle) {
  return Lower(hay).find(Lower(needle)) != std::string::npos;
}

std::string CombinedLabel(const ElementInfo& element) {
  return element.text + " " + element.name + " " + element.id + " " +
         element.placeholder + " " + element.role + " " + element.type;
}

bool AutocompleteHas(std::string_view autocomplete, std::string_view token) {
  const auto lower = Lower(autocomplete);
  const auto want = Lower(token);
  size_t start = 0;
  while (start <= lower.size()) {
    const auto space = lower.find(' ', start);
    const auto part = lower.substr(start, space == std::string::npos ? std::string::npos
                                                                    : space - start);
    if (part == want || (want.back() == '-' && StartsWith(part, want))) {
      return true;
    }
    if (space == std::string::npos) {
      break;
    }
    start = space + 1;
  }
  return false;
}

std::string NormalizePath(std::string_view path) {
  std::string out;
  out.reserve(path.size());
  for (char c : path) {
    out.push_back(c == '\\' ? '/' : c);
  }
  while (out.size() > 1 && out.back() == '/') {
    out.pop_back();
  }
  return Lower(out);
}

bool HasParentRef(std::string_view path) {
  const auto normalized = NormalizePath(path);
  if (normalized == ".." || StartsWith(normalized, "../") ||
      normalized.find("/../") != std::string::npos ||
      (normalized.size() >= 3 && normalized.substr(normalized.size() - 3) == "/..")) {
    return true;
  }
  return path.find('\0') != std::string_view::npos;
}

}  // namespace

bool IsSensitiveField(const ElementInfo& element) {
  const auto type = Lower(element.type);
  if (type == "password") {
    return true;
  }
  const auto autocomplete = Lower(element.autocomplete);
  if (StartsWith(autocomplete, "cc-") || autocomplete.find(" cc-") != std::string::npos ||
      AutocompleteHas(autocomplete, "current-password") ||
      AutocompleteHas(autocomplete, "new-password") ||
      AutocompleteHas(autocomplete, "one-time-code")) {
    return true;
  }
  const auto label = Lower(CombinedLabel(element));
  constexpr std::string_view kHints[] = {
      "password", "passwd", "cvv", "cvc", "csc", "cardnumber", "card-number",
      "card_number", "cc-number", "ccnumber", "парол"};
  for (const auto hint : kHints) {
    if (label.find(hint) != std::string::npos) {
      return true;
    }
  }
  return false;
}

std::string SensitiveFieldError(const ElementInfo& element) {
  if (Lower(element.type) == "password" ||
      ContainsToken(element.autocomplete, "password") ||
      ContainsToken(CombinedLabel(element), "password") ||
      ContainsToken(CombinedLabel(element), "парол")) {
    return "Password fields cannot be read or typed by the agent";
  }
  return "Payment card fields cannot be read or typed by the agent";
}

bool LooksLikePurchaseText(std::string_view text) {
  const auto lower = Lower(text);
  constexpr std::string_view kHints[] = {
      "buy", "pay", "purchase", "checkout", "order", "payment", "credit card",
      "оплат", "купить", "покуп", "заказ", "корзин", "оформить"};
  for (const auto hint : kHints) {
    if (lower.find(hint) != std::string::npos) {
      return true;
    }
  }
  return false;
}

bool LooksLikeDeleteText(std::string_view text) {
  const auto lower = Lower(text);
  constexpr std::string_view kHints[] = {
      "delete", "remove", "erase", "destroy", "unsubscribe",
      "удалить", "удален", "стереть", "очистить"};
  for (const auto hint : kHints) {
    if (lower.find(hint) != std::string::npos) {
      return true;
    }
  }
  return false;
}

bool LooksLikeSubmitText(std::string_view text) {
  const auto lower = Lower(text);
  constexpr std::string_view kHints[] = {
      "submit", "send", "confirm", "continue", "отправить", "подтверд",
      "продолжить"};
  for (const auto hint : kHints) {
    if (lower.find(hint) != std::string::npos) {
      return true;
    }
  }
  return false;
}

ConfirmDecision EvaluateConfirmation(std::string_view tool,
                                     const ElementInfo& element,
                                     std::string_view page_url,
                                     bool submit_requested,
                                     bool used_coordinates) {
  ConfirmDecision decision;
  if (tool == "upload") {
    decision.needed = true;
    decision.kind = ConfirmKind::kUpload;
    decision.reason = "upload";
    return decision;
  }
  if (tool == "download" || element.download) {
    decision.needed = true;
    decision.kind = ConfirmKind::kDownload;
    decision.reason = "download";
    return decision;
  }
  const auto label = CombinedLabel(element);
  if (LooksLikePurchaseText(label)) {
    decision.needed = true;
    decision.kind = ConfirmKind::kPurchase;
    decision.reason = "purchase";
    return decision;
  }
  if (LooksLikeDeleteText(label)) {
    decision.needed = true;
    decision.kind = ConfirmKind::kDelete;
    decision.reason = "delete";
    return decision;
  }
  const auto type = Lower(element.type);
  const auto method = Lower(element.form_method);
  const bool submit_control =
      type == "submit" || type == "image" ||
      (Lower(element.tag) == "button" && (type.empty() || type == "submit") &&
       element.in_form);
  if (submit_requested || submit_control || method == "post" ||
      LooksLikeSubmitText(label)) {
    decision.needed = true;
    decision.kind = ConfirmKind::kSubmit;
    decision.reason = "submit";
    return decision;
  }
  if (!element.href.empty()) {
    const auto page = ParseHttpUrl(page_url);
    const auto target = ParseHttpUrl(element.href);
    if (page.ok && target.ok && page.origin != target.origin) {
      decision.needed = true;
      decision.kind = ConfirmKind::kCrossOrigin;
      decision.reason = "cross-origin";
      return decision;
    }
  }
  if (used_coordinates || element.hidden || !element.described) {
    decision.needed = true;
    decision.kind = ConfirmKind::kUnclear;
    decision.reason = "unclear";
    return decision;
  }
  return decision;
}

bool PathIsInsideFolder(std::string_view folder, std::string_view candidate) {
  if (folder.empty() || candidate.empty() || HasParentRef(folder) ||
      HasParentRef(candidate)) {
    return false;
  }
  const auto root = NormalizePath(folder);
  const auto path = NormalizePath(candidate);
  if (path == root) {
    return true;
  }
  return path.size() > root.size() && StartsWith(path, root) &&
         path[root.size()] == '/';
}

std::string SanitizeDownloadName(std::string_view name) {
  std::string out;
  for (unsigned char c : name) {
    if (c < 32 || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' ||
        c == '"' || c == '<' || c == '>' || c == '|') {
      continue;
    }
    out.push_back(static_cast<char>(c));
    if (out.size() >= 120) {
      break;
    }
  }
  while (!out.empty() && (out.front() == ' ' || out.front() == '.')) {
    out.erase(out.begin());
  }
  while (!out.empty() && (out.back() == ' ' || out.back() == '.')) {
    out.pop_back();
  }
  if (out.empty() || out == "." || out == "..") {
    return "download";
  }
  return out;
}

std::string ConfirmKindName(ConfirmKind kind) {
  switch (kind) {
    case ConfirmKind::kSubmit:
      return "submit";
    case ConfirmKind::kPurchase:
      return "purchase";
    case ConfirmKind::kDelete:
      return "delete";
    case ConfirmKind::kDownload:
      return "download";
    case ConfirmKind::kUpload:
      return "upload";
    case ConfirmKind::kCrossOrigin:
      return "cross-origin";
    case ConfirmKind::kUnclear:
      return "unclear";
    case ConfirmKind::kNone:
      return "none";
  }
  return "none";
}

AccessLevel RequiredLevelForTool(std::string_view name) {
  if (name == "click" || name == "type" || name == "download" || name == "upload") {
    return AccessLevel::kAct;
  }
  return AccessLevel::kRead;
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

std::string SanitizeAuditClient(std::string_view name) {
  std::string out;
  for (unsigned char c : name) {
    if (std::isalnum(c) || c == ' ' || c == '.' || c == '_' || c == '-' || c == '/') {
      out.push_back(static_cast<char>(c));
    }
    if (out.size() >= 80) {
      break;
    }
  }
  if (out.empty() || LooksLikeSecret(out)) {
    return "unknown";
  }
  return out;
}

std::string SanitizeAuditSite(std::string_view url_or_origin) {
  if (url_or_origin.empty() || url_or_origin == "about:blank") {
    return std::string(url_or_origin);
  }
  auto origin = OriginOnly(url_or_origin);
  if (origin.empty()) {
    const auto parsed = ParseHttpUrl(std::string("https://") + std::string(url_or_origin));
    origin = parsed.ok ? parsed.host : std::string();
  }
  if (LooksLikeSecret(origin)) {
    return {};
  }
  return origin;
}

bool AuditResultAllowed(std::string_view result) {
  return result == "ok" || result == "blocked" || result == "error" ||
         result == "login_required" || result == "stopped";
}

bool AuditRecordLooksSafe(std::string_view client,
                          std::string_view tool,
                          std::string_view site,
                          std::string_view result,
                          std::string_view owner_decision) {
  if (!AuditResultAllowed(result) || LooksLikeSecret(client) || LooksLikeSecret(tool) ||
      LooksLikeSecret(site) || LooksLikeSecret(owner_decision)) {
    return false;
  }
  if (site.find('/') != std::string_view::npos && site != "about:blank") {
    // Origins contain "://", never a path slash after the host.
    const auto scheme = site.find("://");
    if (scheme == std::string_view::npos) {
      return false;
    }
    if (site.find('/', scheme + 3) != std::string_view::npos) {
      return false;
    }
  }
  if (site.find('?') != std::string_view::npos || site.find('#') != std::string_view::npos ||
      site.find('@') != std::string_view::npos) {
    return false;
  }
  return true;
}

std::int64_t AuditCutoffUnix(std::int64_t now_unix, int retention_days) {
  return now_unix - static_cast<std::int64_t>(retention_days) * 24 * 60 * 60;
}

bool AuditEntryExpired(std::int64_t entry_unix, std::int64_t now_unix, int retention_days) {
  return entry_unix < AuditCutoffUnix(now_unix, retention_days);
}

}  // namespace aruni::mcp
