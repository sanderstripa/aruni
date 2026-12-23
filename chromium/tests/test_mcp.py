import json
import sys
import threading
import unittest
import urllib.error
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HERE / "mcp"))
from protocol import (  # noqa: E402
    PROTOCOL,
    MockState,
    handle_http,
    hash_key,
    looks_like_login,
    navigate_allowed,
    origin_allowed,
    serve,
    tool_allowed,
)


def modern_headers(method, name=None, key="test-key", origin=None, version=PROTOCOL):
    headers = {
        "Content-Type": "application/json",
        "Accept": "application/json, text/event-stream",
        "MCP-Protocol-Version": version,
        "Mcp-Method": method,
        "Authorization": f"Bearer {key}",
    }
    if name:
        headers["Mcp-Name"] = name
    if origin is not None:
        headers["Origin"] = origin
    return headers


def rpc(method, params=None, request_id=1):
    body = {
        "jsonrpc": "2.0",
        "id": request_id,
        "method": method,
        "params": {
            **(params or {}),
            "_meta": {
                "io.modelcontextprotocol/protocolVersion": PROTOCOL,
                "io.modelcontextprotocol/clientCapabilities": {},
            },
        },
    }
    return json.dumps(body).encode()


class PolicyTests(unittest.TestCase):
    def test_origin_loopback_only(self):
        self.assertTrue(origin_allowed(None))
        self.assertTrue(origin_allowed("http://127.0.0.1:17321"))
        self.assertTrue(origin_allowed("http://localhost:6274"))
        self.assertFalse(origin_allowed("https://evil.example"))
        self.assertFalse(origin_allowed("http://192.168.1.8"))

    def test_tools_deny_secrets_and_later_stage_actions(self):
        for name in ("tabs_list", "tab_open", "tab_close", "navigate", "page_read", "screenshot"):
            self.assertTrue(tool_allowed(name), name)
        for name in ("passwords", "cookies", "cdp", "click", "type", "download"):
            self.assertFalse(tool_allowed(name), name)

    def test_navigate_stage1_http_only_with_allowlist_hook(self):
        self.assertTrue(navigate_allowed("https://example.com/path"))
        self.assertFalse(navigate_allowed("file:///etc/passwd"))
        self.assertFalse(navigate_allowed("chrome://settings"))
        self.assertFalse(navigate_allowed("https://user:pass@example.com"))
        self.assertFalse(navigate_allowed("https://example.com", allowlist_enabled=True))

    def test_login_detection(self):
        self.assertTrue(looks_like_login(True, "https://example.com/", "Home"))
        self.assertTrue(looks_like_login(False, "https://example.com/login", "Welcome"))
        self.assertFalse(looks_like_login(False, "https://example.com/", "Example"))


class ProtocolTests(unittest.TestCase):
    def setUp(self):
        self.state = MockState()

    def call(self, headers, body):
        return handle_http(self.state, "POST", "/mcp", headers, body)

    def test_mcp_off_is_unavailable(self):
        self.state.enabled = False
        status, payload, _ = self.call(modern_headers("tools/list"), rpc("tools/list"))
        self.assertEqual(status, 503)
        self.assertIn("off", payload["error"])

    def test_missing_key_rejected(self):
        headers = modern_headers("tools/list")
        headers.pop("Authorization")
        status, payload, _ = self.call(headers, rpc("tools/list"))
        self.assertEqual(status, 401)
        self.assertEqual(payload["error"]["message"], "Invalid connection key")

    def test_bad_origin_rejected(self):
        status, payload, _ = self.call(
            modern_headers("tools/list", origin="https://evil.example"), rpc("tools/list"))
        self.assertEqual(status, 403)
        self.assertEqual(payload["error"]["message"], "Invalid Origin")

    def test_legacy_initialize_rejected_with_supported_version(self):
        body = json.dumps({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {}}).encode()
        status, payload, _ = self.call(modern_headers("initialize"), body)
        self.assertEqual(status, 400)
        self.assertEqual(payload["error"]["code"], -32022)
        self.assertEqual(payload["error"]["data"]["supported"], [PROTOCOL])

    def test_discover_and_tools_are_modern_only(self):
        status, payload, _ = self.call(modern_headers("server/discover"), rpc("server/discover"))
        self.assertEqual(status, 200)
        self.assertEqual(payload["result"]["supportedVersions"], [PROTOCOL])
        status, payload, _ = self.call(modern_headers("tools/list"), rpc("tools/list"))
        names = [tool["name"] for tool in payload["result"]["tools"]]
        self.assertEqual(names, ["tabs_list", "tab_open", "tab_close", "navigate", "page_read", "screenshot"])

    def test_password_tool_denied(self):
        status, payload, _ = self.call(
            modern_headers("tools/call", "passwords"),
            rpc("tools/call", {"name": "passwords", "arguments": {}}))
        self.assertEqual(status, 200)
        self.assertEqual(payload["result"]["structuredContent"]["status"], "denied")

    def test_page_read_login_required(self):
        self.state.login_required = True
        status, payload, _ = self.call(
            modern_headers("tools/call", "page_read"),
            rpc("tools/call", {"name": "page_read", "arguments": {"tabId": 1}}))
        self.assertEqual(payload["result"]["structuredContent"]["status"], "login_required")

    def test_stop_disconnects_client(self):
        self.state.stopped = True
        status, payload, _ = self.call(modern_headers("tools/list"), rpc("tools/list"))
        self.assertEqual(status, 401)
        self.assertIn("Stop", payload["error"]["message"])

    def test_old_protocol_rejected(self):
        headers = modern_headers("tools/list", version="2025-11-25")
        body = json.loads(rpc("tools/list"))
        body["params"]["_meta"]["io.modelcontextprotocol/protocolVersion"] = "2025-11-25"
        status, payload, _ = self.call(headers, json.dumps(body).encode())
        self.assertEqual(status, 400)
        self.assertEqual(payload["error"]["code"], -32022)


class LiveMockServerTests(unittest.TestCase):
    def test_scripted_protocol_against_mock_server(self):
        state = MockState()
        server = serve(state, 0)
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            port = server.server_address[1]
            request = urllib.request.Request(
                f"http://127.0.0.1:{port}/mcp",
                data=rpc("tools/list"),
                headers=modern_headers("tools/list"),
                method="POST",
            )
            with urllib.request.urlopen(request, timeout=5) as response:
                payload = json.loads(response.read().decode())
            self.assertEqual(payload["result"]["tools"][0]["name"], "tabs_list")
            bad = urllib.request.Request(
                f"http://127.0.0.1:{port}/mcp",
                data=rpc("tools/list"),
                headers=modern_headers("tools/list", origin="https://evil.example"),
                method="POST",
            )
            with self.assertRaises(urllib.error.HTTPError) as raised:
                urllib.request.urlopen(bad, timeout=5)
            self.assertEqual(raised.exception.code, 403)
        finally:
            server.shutdown()
            server.server_close()

    def test_key_hash_is_not_reversible_in_snapshot(self):
        self.assertNotEqual(hash_key("abc"), "abc")
        self.assertEqual(len(hash_key("abc")), 64)


class SettingsSnippetTests(unittest.TestCase):
    def test_claude_snippet_uses_runtime_install_path(self):
        source = (HERE.parent / "ui" / "settings-mcp.js").read_text(encoding="utf-8")
        self.assertNotIn("Program Files", source)
        self.assertIn("bridgePath", source)
        self.assertIn(r"AppData\\Local\\Programs\\Aruni\\aruni-mcp-bridge.exe", source)
        preview = (HERE / "mcp" / "preview" / "settings-mcp.html").read_text(encoding="utf-8")
        self.assertEqual(preview.count(">MCP<"), 1)
        self.assertIn("Сервер не запущен: MCP выключен или ключ не выпущен.", source)
        self.assertIn("revoke.disabled = !state.hasKey", source)

    def test_ai_profile_is_listed_and_not_created_hidden(self):
        handler = (HERE / "native" / "aruni_message_handler.cc").read_text(encoding="utf-8")
        host = (HERE / "native" / "aruni_mcp_host.cc").read_text(encoding="utf-8")
        self.assertNotIn("aruni.mcp.ai_profile_path\")) {\n        continue;", handler)
        self.assertIn('row.Set("name", ai_profile ? "AI-профиль"', handler)
        self.assertIn("/*is_hidden=*/false", host)
        self.assertNotIn("/*is_hidden=*/true", host)


if __name__ == "__main__":
    unittest.main()
