package main

import (
	"bufio"
	"bytes"
	"encoding/json"
	"flag"
	"fmt"
	"io"
	"net/http"
	"net/url"
	"os"
	"time"
)

const protocolVersion = "2026-07-28"

type rpcMessage struct {
	JSONRPC string          `json:"jsonrpc"`
	ID      json.RawMessage `json:"id,omitempty"`
	Method  string          `json:"method,omitempty"`
	Params  json.RawMessage `json:"params,omitempty"`
	Result  json.RawMessage `json:"result,omitempty"`
	Error   json.RawMessage `json:"error,omitempty"`
}

func loopbackURL(raw string) (*url.URL, error) {
	parsed, err := url.Parse(raw)
	if err != nil {
		return nil, err
	}
	host := parsed.Hostname()
	if parsed.Scheme != "http" || (host != "127.0.0.1" && host != "localhost" && host != "::1") {
		return nil, fmt.Errorf("bridge accepts only http://127.0.0.1 MCP endpoints")
	}
	return parsed, nil
}

func injectMeta(params json.RawMessage) json.RawMessage {
	var object map[string]any
	if len(params) == 0 {
		object = map[string]any{}
	} else if err := json.Unmarshal(params, &object); err != nil {
		object = map[string]any{}
	}
	meta, _ := object["_meta"].(map[string]any)
	if meta == nil {
		meta = map[string]any{}
	}
	meta["io.modelcontextprotocol/protocolVersion"] = protocolVersion
	if _, ok := meta["io.modelcontextprotocol/clientCapabilities"]; !ok {
		meta["io.modelcontextprotocol/clientCapabilities"] = map[string]any{}
	}
	if _, ok := meta["io.modelcontextprotocol/clientInfo"]; !ok {
		meta["io.modelcontextprotocol/clientInfo"] = map[string]any{"name": "aruni-mcp-bridge", "version": "1.0.0"}
	}
	object["_meta"] = meta
	encoded, _ := json.Marshal(object)
	return encoded
}

func toolName(params json.RawMessage) string {
	var object map[string]any
	if json.Unmarshal(params, &object) != nil {
		return ""
	}
	name, _ := object["name"].(string)
	return name
}

func forward(client *http.Client, endpoint, key string, message rpcMessage) ([]byte, int, error) {
	if message.Method == "initialize" {
		// Modern-only server: answer initialize locally with -32022 so stdio
		// clients learn the supported revision without a legacy handshake.
		payload := map[string]any{
			"jsonrpc": "2.0",
			"id":      json.RawMessage(message.ID),
			"error": map[string]any{
				"code":    -32022,
				"message": "Unsupported protocol version",
				"data":    map[string]any{"supported": []string{protocolVersion}, "requested": "initialize"},
			},
		}
		encoded, _ := json.Marshal(payload)
		return encoded, 200, nil
	}
	message.Params = injectMeta(message.Params)
	body, err := json.Marshal(message)
	if err != nil {
		return nil, 0, err
	}
	req, err := http.NewRequest(http.MethodPost, endpoint, bytes.NewReader(body))
	if err != nil {
		return nil, 0, err
	}
	req.Header.Set("Content-Type", "application/json")
	req.Header.Set("Accept", "application/json, text/event-stream")
	req.Header.Set("MCP-Protocol-Version", protocolVersion)
	req.Header.Set("Mcp-Method", message.Method)
	if name := toolName(message.Params); name != "" {
		req.Header.Set("Mcp-Name", name)
	}
	if key != "" {
		req.Header.Set("Authorization", "Bearer "+key)
	}
	resp, err := client.Do(req)
	if err != nil {
		return nil, 0, err
	}
	defer resp.Body.Close()
	data, err := io.ReadAll(resp.Body)
	return data, resp.StatusCode, err
}

func main() {
	endpointFlag := flag.String("url", "", "MCP endpoint, default ARUNI_MCP_URL or http://127.0.0.1:17321/mcp")
	keyFlag := flag.String("key", "", "connection key, default ARUNI_MCP_KEY")
	flag.Parse()
	endpoint := *endpointFlag
	if endpoint == "" {
		endpoint = os.Getenv("ARUNI_MCP_URL")
	}
	if endpoint == "" {
		endpoint = "http://127.0.0.1:17321/mcp"
	}
	if _, err := loopbackURL(endpoint); err != nil {
		fmt.Fprintln(os.Stderr, err.Error())
		os.Exit(2)
	}
	key := *keyFlag
	if key == "" {
		key = os.Getenv("ARUNI_MCP_KEY")
	}
	client := &http.Client{Timeout: 60 * time.Second}
	in := bufio.NewReader(os.Stdin)
	for {
		line, err := in.ReadBytes('\n')
		if len(bytes.TrimSpace(line)) > 0 {
			var message rpcMessage
			if json.Unmarshal(bytes.TrimSpace(line), &message) != nil {
				fmt.Fprintln(os.Stderr, "malformed JSON-RPC")
			} else {
				data, status, ferr := forward(client, endpoint, key, message)
				if ferr != nil {
					fmt.Fprintln(os.Stderr, ferr.Error())
				} else if len(message.ID) > 0 {
					if status >= 400 && !bytes.Contains(data, []byte(`"jsonrpc"`)) {
						errBody, _ := json.Marshal(map[string]any{
							"jsonrpc": "2.0",
							"id":      json.RawMessage(message.ID),
							"error":   map[string]any{"code": -32000, "message": fmt.Sprintf("HTTP %d", status)},
						})
						os.Stdout.Write(append(errBody, '\n'))
					} else {
						os.Stdout.Write(append(bytes.TrimSpace(data), '\n'))
					}
				}
			}
		}
		if err != nil {
			if err != io.EOF {
				fmt.Fprintln(os.Stderr, err.Error())
			}
			return
		}
	}
}
