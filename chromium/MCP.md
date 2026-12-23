# Aruni MCP 2.0.0 Developer Preview — Stage 3

Stage 3 keeps the Stage 1 transport and AI profile, and the Stage 2 allowlist
and audit log. It adds click, type, download and upload. There is no built-in
model. An external client talks to the browser. Enforcement lives in browser
code.

## Defaults and control

* MCP is **off** by default. When it is off, the port is not listening.
* Only the owner can turn MCP on, issue a key, or revoke a key.
* The site allowlist is **on** by default and starts **empty**. Until the owner
  adds a site, the agent can open only `about:blank`.
* Stage 3 tools are **enabled** by default. The owner can turn each one off.
  Even when enabled they run only on sites with level **read+act**, and
  dangerous actions wait for a confirmation in the browser UI.
* The agent cannot change the allowlist, tool toggles, or the audit log, and
  cannot answer a confirmation through MCP.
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

`tabs_list`, `tab_open`, `tab_close`, `navigate`, `page_read`, `screenshot`,
`click`, `type`, `download`, `upload`.

All of them operate only inside the AI profile. Stage 1–2 tools need **read**
level. `click`, `type`, `download` and `upload` need **read+act**.

`page_read` returns element refs for later click/type. Password values, card
fields, cookies and storage are omitted.

`click` accepts a `page_read` ref, a short CSS selector, or coordinates.
`type` writes text into a field and can optionally submit. Typed text is not
written to the audit log.

The agent cannot type into or read `type=password` fields, fields with
`autocomplete` `cc-*`, current/new password autocomplete, or fields whose
name/id looks like a password or card secret. Autofill and the password
manager are not available. The tool returns a clear error.

## Confirmations

Confirmations are shown in the AI-profile window, not through MCP. The prompt
shows the site, action, element description and client name. Buttons:
**Разрешить / Запретить** (Allow / Deny). No answer within **60 seconds**
counts as deny. **Стоп** cancels a pending prompt.

Confirmation is required for:

* form submit, including `type` with `submit: true`, submit controls, and
  forms with method POST;
* purchase or payment wording (`buy`, `pay`, `order`, `оплатить`, `купить`, …);
* delete-like wording (`delete`, `удалить`, …);
* navigation to another origin;
* download and upload, always;
* unclear cases: coordinate clicks, hidden targets, missing description.

A simple click or typing into an ordinary field on a read+act site can proceed
without a prompt.

## Files folder

Download and upload use one dedicated folder: `Aruni AI` inside the AI-profile
directory. Settings show the path and can open the folder. Upload accepts only
a file that already sits in that folder. Paths with `..` or outside the folder
are denied. AI-profile downloads that would land outside the folder are
cancelled.

## Allowlist and audit

`navigate`, `tab_open`, `page_read`, `screenshot` and every Stage 3 action
check the site allowlist. A `NavigationThrottle` also checks every main-frame
navigation and redirect in the AI profile.

`file:`, `chrome:` and URLs with credentials stay denied.

If a page looks like a login form, `page_read` returns `status: login_required`
and the AI-profile window shows the **Войдите** banner.

The log lives in SQLite under the AI profile / user data directory. Each row
stores time, client name, tool, origin only, result and the owner decision
(`allowed`, `denied`, `timeout`, `stopped`, `blocked-by-allowlist`,
`blocked-read-only`, `sensitive-field`, `folder-confined`, `n/a`). Keys, URL
paths, query strings, typed text and page content are not stored.
The owner can filter by day and site, export CSV or JSON, and clear the log.
Rows older than 30 days are pruned automatically.

## What CI can check

* Overlay patches apply to the pinned Chromium files.
* Policy unit tests, confirmation heuristics, password/card refusal,
  read-only refusal, folder confinement, mock Streamable HTTP protocol tests,
  acceptance checks for form-submit confirmation and a malicious page, audit
  redaction and retention, and Go bridge tests.

## What only the owner's Windows builder can verify

* Native Chromium compilation of `aruni_mcp_*.cc` against 160.0.8195.45.
* The real `net::HttpServer` bind, AI-profile creation, allowlist throttle,
  live click/type/download/upload, confirmation prompts, timeout, and **Стоп**.
* That downloads and uploads stay inside the `Aruni AI` folder.
* Settings UI for the allowlist, tools, files folder and the audit log.
