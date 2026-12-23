# Aruni AdBlock

## Original failure

Audited base: `17483c8554fe044d515fef35d6e9f76e982108c8`, Beta 1.0.52.
The original `BlockResource` was an eight-domain hardcoded allow/block check,
not a filter-list engine. Only script, image, stylesheet and font requests were
considered. `GetResourceRequestHandler` excluded all navigations (including
iframes), and `OnBeforeResourceLoad` required both browser and frame. XHR/fetch,
iframe, media and browserless worker requests bypassed it. There were no bundled
subscriptions, parser, updater, cache, cosmetic filtering or runtime counters.
Settings persisted, but ON could only activate this small subset.

Published Beta 1.0.52 was run locally on E1 with a disposable profile, HTTP cache
disabled and OFF/ON captures. Both showed a large top advertisement and side
advertisements. Those screenshots are an original-version baseline, not evidence
of the new implementation.

## Engine and dependencies

The placeholder matcher is removed. One process-wide `adblock-rust 0.13.3`
engine handles ABP-compatible rules. Cargo.lock pins the dependency graph.
Windows builds link a native Rust static library through a narrow C ABI; no
browser extension, proxy, driver, certificate, administrative rights or separate
runtime service is needed. Rust panic boundaries prevent unwinding into C++.
The engine uses indexed compiled rules and its embedded public-suffix resolver.
Request scheme/hostname/IDNA/trailing-dot normalization preserves URL path case.
Rules support hostname/URL/wildcard/regex matching, domain restrictions, first-
and third-party restrictions, positive/negative resource types, exceptions and
explicit important-rule semantics. Generic matches do not override exceptions.

Engine: MPL-2.0. EasyList/EasyPrivacy: CC-BY-SA-3.0 option of their dual licence.
RU AdList: CC-BY-3.0. Notices, licence texts and transitive dependency attribution
are shipped in `licenses/adblock`. Original lists remain unchanged in source.

## Lists, cache and updates

Bundled directly in the executable, so a new installation works offline:

| Subscription | Official HTTPS source | Bundled version |
| --- | --- | --- |
| EasyList | https://easylist.to/easylist/easylist.txt | 202610040711 |
| EasyPrivacy | https://easylist.to/easylist/easyprivacy.txt | 202610040711 |
| RU AdList | https://easylist-downloads.adblockplus.org/ruadlist.txt | 202610040712 |

A background thread checks hourly, updating when the last successful update
is at least 24 hours old. HTTPS-only downloads use 10-second connection and
30-second request timeouts. Redirects are rejected, including HTTP redirects;
updates never weaken TLS checks. Each list has a 16 MiB limit. HTTP status,
text/plain content type, UTF-8, ABP header, version, parser result and meaningful
per-list rule counts are validated. A large count reduction is rejected.
Only a fully compiled candidate can replace the current rules. The cache is
written to a temporary file, synced, then atomically replaced using MoveFileExW.
After that, an Arc rules snapshot swaps under a short write lock. Requests
already in progress keep their old immutable engine alive.

Timeout, HTTP error, redirect, invalid content, failed write or invalid parser
result retains the last working engine/cache and records an update error.
Corrupt cache falls back to the bundled lists, without crashing or claiming
zero-rule protection. Missing cache is an ordinary first-install condition.
No visited domains, filter hits or browsing data are sent to Aruni servers.

## Cosmetic filtering and diagnostics

A fixed local renderer program gathers class/id tokens in batches (256 per
message), on initial DOM creation and debounced mutations. The engine selects
only relevant generic/domain-specific CSS selectors and honors cosmetic
exceptions/generichide. CSSStyleSheet/adoptedStyleSheets applies rules without
relaxing site CSP. JSON serialization keeps selectors as data. Selectors with
rule-breaking punctuation are rejected; invalid CSS is ignored independently.
SPA insertions and subframes use the same lifecycle. Disabling protection removes
the injected stylesheet immediately.

Scriptlets, arbitrary downloaded JavaScript, procedural cosmetic actions,
resource redirects and removeparam rewriting are not implemented by this
adapter. No claim of complete uBlock Origin compatibility or complete removal
of YouTube/first-party/server-side advertising is made. Token collection is
bounded (10,000 elements per collection, 20,000 unique classes/IDs per document).

SiteSnapshot.adblock reports setting state separately from readiness/active
protection, real loaded rule counts, engine version, subscription versions,
cache/bundled source, last successful update/error and blocked/checked requests.
Counter scope: current tab document, reset on main navigation, not an eternal
global statistic. Browserless worker hits are not attributed to a tab counter.
Detailed hit samples exist only in an explicit ARUNI_UI_TEST_PORT diagnostic
process, are capped at 200 per document and include timestamp/site/type/URL/rule.
They contain no headers, cookies, Authorization, request bodies or passwords.
Site Info displays readiness and its real blocked count without a redesign.

