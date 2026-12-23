# Aruni MCP 2.0.0 Developer Preview — Stage 1

Stage 1 adds an owner-controlled MCP endpoint, an isolated AI profile, and
page-reading tools. There is no built-in model. An external client (Hermes or
any MCP client) talks to the browser. Enforcement lives in browser code.

## Defaults and control

* MCP is **off** by default. When it is off, the port is not listening.
* Only the owner can turn MCP on, issue a key, or revoke a key.
* The AI profile cannot change those rights, read passwords, or clear a log.
* Page content returned to the agent is untrusted data.
* The AI profile appears in the regular profile list as «AI-профиль».
  Opening it from the switcher does not turn MCP on. Its windows keep the
  orange frame and the «Стоп» button. Its cookies, history and downloads stay
  separate from the other profiles.

## Transport

* Protocol revision **2026-07-28 only**. `initialize` is rejected with
  `-32022` and `supported: ["2026-07-28"]`. There is no older-version fallback.
* Streamable HTTP on `http://127.0.0.1:17321/mcp`.
* Origin, if present, must be loopback. Native clients may omit Origin.
* Requests need `Authorization: Bearer <key>` (or `X-Aruni-Mcp-Key`).
* Chrome DevTools Protocol is not exposed.
* `aruni-mcp-bridge.exe` adapts stdio clients to the same HTTP endpoint.
  Settings builds the Claude Desktop snippet from the running install
  directory (`DIR_EXE`), which for a per-user install is
  `%LOCALAPPDATA%\Programs\Aruni`.

## Stage 1 tools

`tabs_list`, `tab_open`, `tab_close`, `navigate`, `page_read`, `screenshot`.

All of them operate only inside the AI profile. If MCP is on and the AI-profile
window is closed, `tab_open` opens a visible AI-profile window.

**Navigate choice for this stage:** http(s) navigation is unrestricted inside
the AI profile. `EvaluateNavigate(..., allowlist_enabled)` is the hook for the
later site allowlist. Non-http schemes and URLs with credentials are denied.

If a page looks like a login form, `page_read` returns `status: login_required`
and the AI-profile window shows the **Войдите** banner.

**Стоп** in the AI-profile window disconnects the current MCP client and aborts
in-flight work.

## Later stages

Site allowlist, audit log, and click/type/download with confirmations are not
in Stage 1.

## What CI can check

* Overlay patches apply to the pinned Chromium files.
* Policy unit tests, mock Streamable HTTP protocol tests, and Go bridge tests.

## What only the owner's Windows builder can verify

* Native Chromium compilation of `aruni_mcp_*.cc` against 160.0.8195.20.
* The real `net::HttpServer` bind, AI-profile creation, page_read/screenshot
  against live tabs, and the Stop button in a built `Aruni.exe`.
