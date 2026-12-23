package main

import (
	"encoding/json"
	"io"
	"net/http"
	"net/http/httptest"
	"testing"
)

func TestLoopbackOnly(t *testing.T) {
	if _, err := loopbackURL("http://127.0.0.1:17321/mcp"); err != nil {
		t.Fatal(err)
	}
	if _, err := loopbackURL("https://example.com/mcp"); err == nil {
		t.Fatal("remote endpoints must be rejected")
	}
	if _, err := loopbackURL("http://10.0.0.2:17321/mcp"); err == nil {
		t.Fatal("non-loopback endpoints must be rejected")
	}
}

func TestForwardSendsModernHeadersAndKey(t *testing.T) {
	var got http.Header
	var body map[string]any
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		got = r.Header.Clone()
		data, _ := io.ReadAll(r.Body)
		_ = json.Unmarshal(data, &body)
		w.Header().Set("Content-Type", "application/json")
		_, _ = w.Write([]byte(`{"jsonrpc":"2.0","id":1,"result":{"resultType":"complete","tools":[]}}`))
	}))
	defer server.Close()
	message := rpcMessage{JSONRPC: "2.0", ID: json.RawMessage("1"), Method: "tools/list", Params: json.RawMessage(`{}`)}
	data, status, err := forward(server.Client(), server.URL, "secret-key", message)
	if err != nil || status != 200 {
		t.Fatalf("forward failed: %v %d", err, status)
	}
	if got.Get("MCP-Protocol-Version") != protocolVersion {
		t.Fatalf("missing protocol header: %v", got)
	}
	if got.Get("Mcp-Method") != "tools/list" {
		t.Fatalf("missing method header")
	}
	if got.Get("Authorization") != "Bearer secret-key" {
		t.Fatalf("missing key")
	}
	params := body["params"].(map[string]any)
	meta := params["_meta"].(map[string]any)
	if meta["io.modelcontextprotocol/protocolVersion"] != protocolVersion {
		t.Fatalf("missing _meta version")
	}
	if len(data) == 0 {
		t.Fatal("empty response")
	}
}

func TestInitializeRejectedWithoutLegacyFallback(t *testing.T) {
	message := rpcMessage{JSONRPC: "2.0", ID: json.RawMessage("1"), Method: "initialize"}
	data, _, err := forward(http.DefaultClient, "http://127.0.0.1:9/mcp", "k", message)
	if err != nil {
		t.Fatal(err)
	}
	var payload map[string]any
	if json.Unmarshal(data, &payload) != nil {
		t.Fatal("invalid json")
	}
	errObj := payload["error"].(map[string]any)
	if int(errObj["code"].(float64)) != -32022 {
		t.Fatalf("expected -32022, got %v", errObj)
	}
}
