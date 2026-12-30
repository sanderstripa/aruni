package main

import (
	"encoding/base64"
	"encoding/json"
	"errors"
	"net"
	"net/url"
	"strconv"
)

func tsudokuConfig(link string, localPort int) (object, string, error) {
	address, err := url.Parse(link)
	if err != nil || address.User == nil ||
		(address.Scheme != "tsudoku" && address.Scheme != "sudoku") {
		return nil, "", errors.New("TSudoku 2.0 requires a new compatible connection link")
	}
	port, err := strconv.Atoi(address.Port())
	if err != nil || port < 1 || port > 65535 || address.Hostname() == "" {
		return nil, "", errors.New("invalid TSudoku server address")
	}
	privateKey, _ := address.User.Password()
	publicKey := address.User.Username()
	for _, key := range []string{publicKey, privateKey} {
		raw, err := base64.RawURLEncoding.DecodeString(key)
		if err != nil || len(raw) != 32 {
			return nil, "", errors.New("invalid TSudoku connection key")
		}
	}
	query, err := url.ParseQuery(address.RawQuery)
	if err != nil {
		return nil, "", errors.New("invalid TSudoku connection options")
	}
	config := object{
		"server":      net.JoinHostPort(address.Hostname(), strconv.Itoa(port)),
		"server-key":  publicKey,
		"private-key": privateKey,
		"listen":      net.JoinHostPort("127.0.0.1", strconv.Itoa(localPort)),
	}
	for name, values := range query {
		if len(values) != 1 {
			return nil, "", errors.New("duplicate TSudoku connection option")
		}
		switch name {
		case "udp", "httpht", "conns", "mode", "rules", "dns", "padding-rate", "low-entropy", "log":
			var value any
			if json.Unmarshal([]byte(values[0]), &value) != nil {
				value = values[0]
			}
			config[name] = value
		case "listen":
			// Aruni owns the loopback listener.
		default:
			return nil, "", errors.New("unsupported TSudoku connection option")
		}
	}
	return config, "tsudoku", nil
}
