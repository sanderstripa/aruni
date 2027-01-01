package main

import (
	"encoding/base64"
	"encoding/json"
	"errors"
	"net/url"
	"strconv"
	"strings"
)

func engineConfig(link string, port int) (object, string, error) {
	if len(link) == 0 || len(link) > 16384 {
		return nil, "", errors.New("connection key is missing or too long")
	}
	if strings.HasPrefix(link, "tsudoku://") || strings.HasPrefix(link, "sudoku://") {
		return tsudokuConfig(link, port)
	}
	return xrayConfig(link, port)
}
func xrayConfig(link string, local int) (object, string, error) {
	u, e := url.Parse(link)
	if e != nil || u.Scheme != "vless" || u.User == nil || u.User.Username() == "" || u.Hostname() == "" {
		return nil, "", errors.New("a vless:// or tsudoku:// connection key is required")
	}
	port, e := strconv.Atoi(u.Port())
	if e != nil || port < 1 || port > 65535 {
		return nil, "", errors.New("connection port must be 1–65535")
	}
	q := u.Query()
	network := q.Get("type")
	if network == "" {
		network = "tcp"
	}
	if network == "splithttp" {
		network = "xhttp"
	}
	security := q.Get("security")
	if security == "" {
		security = "none"
	}
	stream := object{"network": network, "security": security}
	sni := q.Get("sni")
	if sni == "" {
		sni = u.Hostname()
	}
	switch security {
	case "none":
	case "tls":
		tls := object{"serverName": sni, "allowInsecure": false}
		if fp := q.Get("fp"); fp != "" {
			tls["fingerprint"] = fp
		}
		if alpn := q.Get("alpn"); alpn != "" {
			tls["alpn"] = strings.Split(alpn, ",")
		}
		stream["tlsSettings"] = tls
	case "reality":
		if q.Get("pbk") == "" {
			return nil, "", errors.New("Reality public key is missing")
		}
		fp := q.Get("fp")
		if fp == "" {
			fp = "chrome"
		}
		stream["realitySettings"] = object{"serverName": sni, "fingerprint": fp, "publicKey": q.Get("pbk"), "shortId": q.Get("sid"), "spiderX": q.Get("spx")}
	default:
		return nil, "", errors.New("unsupported VLESS security")
	}
	switch network {
	case "tcp", "raw":
	case "xhttp":
		mode := q.Get("mode")
		if mode == "" {
			mode = "auto"
		}
		settings := object{"mode": mode, "host": q.Get("host"), "path": q.Get("path")}
		if raw := q.Get("extra"); raw != "" {
			var extra object
			if json.Unmarshal([]byte(raw), &extra) != nil {
				return nil, "", errors.New("invalid XHTTP extra JSON")
			}
			settings["extra"] = extra
		}
		stream["xhttpSettings"] = settings
	case "ws":
		stream["wsSettings"] = object{"path": q.Get("path"), "headers": object{"Host": q.Get("host")}}
	case "grpc":
		stream["grpcSettings"] = object{"serviceName": q.Get("serviceName"), "multiMode": q.Get("mode") == "multi"}
	default:
		return nil, "", errors.New("unsupported VLESS transport")
	}
	encryption, err := normalizeVLESSEncryption(q.Get("encryption"))
	if err != nil {
		return nil, "", err
	}
	settings := object{"address": u.Hostname(), "port": port, "id": u.User.Username(), "encryption": encryption}
	if flow := q.Get("flow"); flow != "" {
		settings["flow"] = flow
	}
	out := object{"tag": "proxy", "protocol": "vless", "settings": settings, "streamSettings": stream}
	return object{"log": object{"loglevel": "warning"}, "inbounds": []any{object{"listen": "127.0.0.1", "port": local, "protocol": "socks", "settings": object{"auth": "noauth", "udp": false}}}, "outbounds": []any{out}}, "xray", nil
}

func normalizeVLESSEncryption(value string) (string, error) {
	if value == "" || value == "none" {
		return "none", nil
	}
	parts := strings.Split(value, ".")
	if len(parts) < 4 || parts[0] != "mlkem768x25519plus" {
		return "", errors.New("unsupported VLESS encryption")
	}
	if parts[1] != "native" && parts[1] != "xorpub" && parts[1] != "random" {
		return "", errors.New("unsupported VLESS encryption mode")
	}
	if parts[2] != "0rtt" && parts[2] != "1rtt" {
		return "", errors.New("unsupported VLESS encryption RTT")
	}
	firstKey := 3
	for firstKey < len(parts) && len(parts[firstKey]) < 20 {
		firstKey++
	}
	if firstKey == len(parts) {
		return "", errors.New("VLESS encryption key segment is missing")
	}
	for i := firstKey; i < len(parts); i++ {
		// Query decoding maps unescaped plus signs in standard Base64 to spaces.
		// Match Xray's Base64 decoder, then emit the canonical spelling.
		segment := strings.ReplaceAll(parts[i], " ", "+")
		var key []byte
		for _, encoding := range []*base64.Encoding{
			base64.RawURLEncoding, base64.URLEncoding, base64.RawStdEncoding, base64.StdEncoding,
		} {
			decoded, err := encoding.DecodeString(segment)
			if err == nil && (len(decoded) == 32 || len(decoded) == 1184) {
				key = decoded
				break
			}
		}
		if key == nil {
			return "", errors.New("invalid VLESS encryption key segment; import a complete connection link from its provider")
		}
		parts[i] = base64.RawURLEncoding.EncodeToString(key)
	}
	return strings.Join(parts, "."), nil
}
