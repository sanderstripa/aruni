# Aruni MCP 2.0.0 Developer Preview — Stage 2

Stage 2 keeps the Stage 1 transport and AI profile, and adds a deny-by-default
site allowlist plus an owner-only audit log. There is no built-in model. An
external client talks to the browser. Enforcement lives in browser code.

## Defaults and control

* MCP is **off** by default. When it is off, the port is not listening.
* Only the owner can turn MCP on, issue a key, or revoke a key.
* The site allowlist is **on** by default and starts **empty**. Until the owner
  adds a site, the agent can open only `about:blank`. Stage 1 unrestricted
  http(s) is gone unless the owner explicitly turns the allowlist off.
* The agent cannot change the allowlist, tool toggles, or the audit log.
* Page content returned to the agent is untrusted data.
* The AI profile appears in the regular profile list as «AI-профиль».
  Opening it from the switcher does not turn MCP on. Its windows keep the
  orange frame and the «Стоп» button.

## Transport

* Protocol revision **2026-07-28 only**. `initialize` is rejected with
  `-32022` and `supported: ["2026-07-28"]`. There is no older-version fallback.
* Streamable HTTP on `http://127.0.0.1:17321/mcp`.
* Origin, if present, must be loopback. Native clients may omit Origin.
* Requests need `Authorization: Bearer <key>` (or `X-Aruni-Mcp-Key`).
* Chrome DevTools Protocol is not exposed.
* `aruni-mcp-bridge.exe` adapts stdio clients to the same HTTP endpoint.

## Tools

`tabs_list`, `tab_open`, `tab_close`, `navigate`, `page_read`, `screenshot`.

All of them operate only inside the AI profile. The owner can disable any of
these tools in Settings. Stage 2 tools need **read** level. **read+act** is
stored now for Stage 3 click/type/download/upload.

`navigate`, `tab_open`, `page_read` and `screenshot` check the site allowlist.
A `NavigationThrottle` also checks every main-frame navigation and redirect in
the AI profile. A disallowed site is blocked, returned as a tool error, and
written to the audit log.

`file:`, `chrome:` and URLs with credentials stay denied.

If a page looks like a login form, `page_read` returns `status: login_required`
and the AI-profile window shows the **Войдите** banner.

**Стоп** in the AI-profile window disconnects the current MCP client and aborts
in-flight work.

## Audit log

The log lives in SQLite under the AI profile / user data directory. Each row
stores time, client name, tool, origin only, result
(`ok` / `blocked` / `error` / `login_required` / `stopped`) and the owner
decision. Keys, URL paths, query strings and page content are not stored.
The owner can filter by day and site, export CSV or JSON, and clear the log.
Rows older than 30 days are pruned automatically.

## Later stages

Click/type/download/upload with confirmations are not in Stage 2.

## What CI can check

* Overlay patches apply to the pinned Chromium files.
* Policy unit tests, mock Streamable HTTP protocol tests, audit redaction and
  retention, and Go bridge tests.

## What only the owner's Windows builder can verify

* Native Chromium compilation of `aruni_mcp_*.cc` against 160.0.8195.20.
* The real `net::HttpServer` bind, AI-profile creation, allowlist throttle,
  live `page_read`/`screenshot`, and the Stop button in a built `Aruni.exe`.
* Settings UI for the allowlist and the audit log in a built browser.
