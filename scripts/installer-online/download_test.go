package main

import (
	"bytes"
	"context"
	"crypto/sha256"
	"encoding/json"
	"fmt"
	"io"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

type fixtureTransport func(*http.Request) (*http.Response, error)

func (f fixtureTransport) RoundTrip(req *http.Request) (*http.Response, error) { return f(req) }

func TestLatestReleaseAndDownload(t *testing.T) {
	var version = "2.1.7"
	data := []byte("fixture installer")
	var requests int
	client := &http.Client{Transport: fixtureTransport(func(req *http.Request) (*http.Response, error) {
		name := "Aruni-" + version + "-Preview-Release-x64.exe"
		address := downloadBase + "v" + version + "/" + name
		var body []byte
		switch req.URL.String() {
		case releaseAPI:
			requests++
			body, _ = json.Marshal(map[string]any{"tag_name": "v" + version, "assets": []installerAsset{
				{Name: name, URL: address, Digest: fmt.Sprintf("sha256:%x", sha256.Sum256(data)), Size: int64(len(data)), State: "uploaded"},
			}})
		case address:
			body = data
		default:
			return nil, fmt.Errorf("unexpected request %s", req.URL)
		}
		return &http.Response{StatusCode: 200, ContentLength: int64(len(body)), Body: io.NopCloser(bytes.NewReader(body))}, nil
	})}
	ctx := context.Background()
	first, err := latest(ctx, client, releaseAPI)
	if err != nil || !strings.Contains(first.Name, "2.1.7") {
		t.Fatalf("first run selected %v: %v", first, err)
	}
	version = "2.1.8"
	next, err := latest(ctx, client, releaseAPI)
	if err != nil || !strings.Contains(next.Name, "2.1.8") || requests != 2 {
		t.Fatalf("second run selected %v: %v (%d lookups)", next, err, requests)
	}
	dir := t.TempDir()
	dest := filepath.Join(dir, next.Name)
	var last int
	if err := download(ctx, client, next, dest, func(p int) { last = p }); err != nil {
		t.Fatal(err)
	}
	got, err := os.ReadFile(dest)
	if err != nil || last != 100 || !bytes.Equal(got, data) {
		t.Fatalf("download invalid: %d %v", last, err)
	}
	next.Digest = "sha256:" + strings.Repeat("0", 64)
	if err := download(ctx, client, next, filepath.Join(dir, "bad.exe"), func(int) {}); err == nil {
		t.Fatal("accepted content with a different digest")
	}
}

func TestPublicLatestRelease(t *testing.T) {
	expected := os.Getenv("ARUNI_TEST_PUBLIC_RELEASE")
	if expected == "" {
		t.Skip("public release not requested")
	}
	ctx, cancel := context.WithTimeout(context.Background(), 12*time.Minute)
	defer cancel()
	client := releaseClient()
	asset, err := latest(ctx, client, releaseAPI)
	if err != nil {
		t.Fatal(err)
	}
	if asset.Name != "Aruni-"+expected+"-Preview-Release-x64.exe" {
		t.Fatalf("got %s", asset.Name)
	}
	if os.Getenv("ARUNI_TEST_PUBLIC_DOWNLOAD") == "1" {
		if err := download(ctx, client, asset, filepath.Join(t.TempDir(), asset.Name), func(int) {}); err != nil {
			t.Fatal(err)
		}
	}
}
