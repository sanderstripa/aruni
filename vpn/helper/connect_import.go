package main

import (
	"encoding/json"
	"errors"
	"io"
	"net"
	"net/url"
	"os"
	"path/filepath"
	"strconv"
	"strings"
)

func importConnectProfile() (object, error) {
	root, err := os.UserConfigDir()
	if err != nil {
		return nil, errors.New("CONNECT configuration is unavailable")
	}
	file, err := os.Open(filepath.Join(root, "connect-app", "runtime", "configs", "engine.json"))
	if err != nil {
		return nil, errors.New("Connect to a VLESS server in CONNECT first")
	}
	defer file.Close()
	link, err := connectProfileLink(io.LimitReader(file, 1024*1024))
	if err != nil {
		return nil, err
	}
	return object{"ok": true, "link": link}, nil
}

func connectProfileLink(reader io.Reader) (string, error) {
	var config struct {
		Outbounds []struct {
			Protocol       string
			Settings       object
			StreamSettings object
		}
	}
	if err := json.NewDecoder(reader).Decode(&config); err != nil {
		return "", errors.New("Could not read the CONNECT configuration")
	}
	for _, outbound := range config.Outbounds {
		if outbound.Protocol != "vless" {
			continue
		}
		s, stream := outbound.Settings, outbound.StreamSettings
		host, id, port := str(s, "address"), str(s, "id"), number(s, "port")
		if host == "" || id == "" || port < 1 || port > 65535 {
			return "", errors.New("CONNECT VLESS configuration is incomplete")
		}
		q := url.Values{}
		for _, field := range []string{"encryption", "flow"} {
			if value := str(s, field); value != "" {
				q.Set(field, value)
			}
		}
		network, security := str(stream, "network"), str(stream, "security")
		q.Set("type", network)
		q.Set("security", security)
		copyFields := func(section string, fields map[string]string) {
			values, _ := stream[section].(map[string]any)
			for key, parameter := range fields {
				if value := str(values, key); value != "" {
					q.Set(parameter, value)
				}
			}
		}
		switch network {
		case "xhttp", "splithttp":
			copyFields("xhttpSettings", map[string]string{"host": "host", "path": "path", "mode": "mode"})
			settings, _ := stream["xhttpSettings"].(map[string]any)
			if extra, ok := settings["extra"].(map[string]any); ok {
				raw, err := json.Marshal(extra)
				if err != nil {
					return "", errors.New("Invalid CONNECT XHTTP settings")
				}
				q.Set("extra", string(raw))
			}
		case "ws":
			copyFields("wsSettings", map[string]string{"path": "path"})
			settings, _ := stream["wsSettings"].(map[string]any)
			headers, _ := settings["headers"].(map[string]any)
			q.Set("host", str(headers, "Host"))
		case "grpc":
			copyFields("grpcSettings", map[string]string{"serviceName": "serviceName"})
			settings, _ := stream["grpcSettings"].(map[string]any)
			if boolean(settings, "multiMode") {
				q.Set("mode", "multi")
			}
		}
		switch security {
		case "reality":
			copyFields("realitySettings", map[string]string{"publicKey": "pbk", "serverName": "sni", "fingerprint": "fp", "shortId": "sid", "spiderX": "spx"})
		case "tls":
			copyFields("tlsSettings", map[string]string{"serverName": "sni", "fingerprint": "fp"})
			settings, _ := stream["tlsSettings"].(map[string]any)
			if alpn, ok := settings["alpn"].([]any); ok {
				var protocols []string
				for _, item := range alpn {
					if value, ok := item.(string); ok {
						protocols = append(protocols, value)
					}
				}
				q.Set("alpn", strings.Join(protocols, ","))
			}
		}
		link := (&url.URL{Scheme: "vless", User: url.User(id), Host: net.JoinHostPort(host, strconv.Itoa(port)), RawQuery: q.Encode()}).String()
		if _, _, err := engineConfig(link, proxyPort); err != nil {
			return "", err
		}
		return link, nil
	}
	return "", errors.New("The current CONNECT profile does not use VLESS")
}
