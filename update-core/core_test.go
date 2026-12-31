package main

import (
	"archive/zip"
	"crypto/sha256"
	"fmt"
	"io"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestVersion(t *testing.T) {
	if !newer("v1.10.0", "1.9.9") || newer("1.9.9", "1.10.0") || newer("1.0.0-rc", "1.0.0") {
		t.Fatal("version")
	}
}
func TestRelease(t *testing.T) {
	a := asset{Name: "Screenshot-2.0.2-Update-x64.zip", Size: 12, Digest: "sha256:" + strings.Repeat("a", 64), URL: "https://github.com/sanderstripa/screenshot/releases/download/v2.0.2/Screenshot-2.0.2-Update-x64.zip"}
	v, got, e := selectAsset([]release{{Tag: "v2.0.2", Assets: []asset{a}}}, "screenshot", "Screenshot", "2.0.1")
	if e != nil || v != "2.0.2" || got != a {
		t.Fatal(v, got, e)
	}
	a.Digest = ""
	_, got, _ = selectAsset([]release{{Tag: "v2.0.2", Assets: []asset{a}}}, "screenshot", "Screenshot", "2.0.1")
	if got.Name != "" {
		t.Fatal("unverified asset")
	}
}
func TestPayload(t *testing.T) {
	for _, bad := range []string{"../outside", "C:/outside", "assets/../file", "assets/CON.txt", "assets/name. "} {
		if safeName(bad) {
			t.Fatal(bad)
		}
	}
	d := t.TempDir()
	p := filepath.Join(d, "p.zip")
	f, _ := os.Create(p)
	z := zip.NewWriter(f)
	for _, n := range []string{"Screenshot.exe", "UpdateCore.exe", "../wrong"} {
		w, _ := z.Create(n)
		w.Write([]byte("test"))
	}
	z.Close()
	f.Close()
	if _, e := unpack("Screenshot", p, filepath.Join(d, "stage")); e == nil {
		t.Fatal("unsafe payload")
	}
}

type testTransport func(*http.Request) (*http.Response, error)

func (f testTransport) RoundTrip(r *http.Request) (*http.Response, error) { return f(r) }

func response(r *http.Request, code int, body string) *http.Response {
	return &http.Response{StatusCode: code, Header: make(http.Header), Body: io.NopCloser(strings.NewReader(body)), ContentLength: int64(len(body)), Request: r}
}

func TestRateLimitedFallback(t *testing.T) {
	for _, product := range []string{"Screenshot", "Torrent", "Screencast", "Aruni"} {
		t.Run(product, func(t *testing.T) {
			repo := strings.ToLower(product)
			base := "https://github.com/sanderstripa/" + repo + "/releases/"
			name := product + "-2.0.5-Update-x64.zip"
			hash := strings.Repeat("a", 64)
			for _, status := range []int{403, 429} {
				c := &http.Client{Transport: testTransport(func(r *http.Request) (*http.Response, error) {
					switch r.URL.String() {
					case "https://api.github.com/repos/sanderstripa/" + repo + "/releases?per_page=30":
						return response(r, status, "rate limit exceeded"), nil
					case base + "latest":
						res := response(r, 302, "")
						res.Header.Set("Location", base+"tag/v2.0.5")
						return res, nil
					case base + "download/v2.0.5/SHA256SUMS.txt":
						return response(r, 200, hash+"  "+name+"\r\n"), nil
					default:
						t.Fatalf("unexpected request: %s", r.URL)
						return nil, nil
					}
				})}
				v, a, e := checkWithClient(c, repo, product, "2.0.4")
				if e != nil || v != "2.0.5" || a.Name != name || a.Digest != "sha256:"+hash || a.URL != base+"download/v2.0.5/"+name || a.Size != 0 {
					t.Fatalf("fallback: %s %+v %v", v, a, e)
				}
				v, a, e = checkWithClient(c, repo, product, "2.0.5")
				if e != nil || v != "2.0.5" || a.Name != "" {
					t.Fatalf("up-to-date fallback: %s %+v %v", v, a, e)
				}
			}
		})
	}
}

func TestUntrustedReleaseRedirect(t *testing.T) {
	for _, location := range []string{
		"https://evil.example/releases/tag/v2.0.5",
		"https://github.com/sanderstripa/other/releases/tag/v2.0.5",
		"https://github.com/sanderstripa/screenshot/releases/tag/v2.0.5-rc",
		"https://github.com/sanderstripa/screenshot/releases/tag/v2.0.5?x=y",
	} {
		c := &http.Client{Transport: testTransport(func(r *http.Request) (*http.Response, error) {
			res := response(r, 302, "")
			res.Header.Set("Location", location)
			return res, nil
		})}
		if _, _, e := checkDirect(c, "screenshot", "Screenshot", "2.0.4"); e == nil {
			t.Fatalf("accepted unsafe redirect: %s", location)
		}
	}
}

func TestManifestDigest(t *testing.T) {
	name := "Screenshot-2.0.5-Update-x64.zip"
	hash := strings.Repeat("a", 64)
	for _, bad := range []string{
		"", hash + "  other.zip", "invalid  " + name,
		hash + "  " + name + "\n" + hash + "  " + name,
	} {
		if _, e := manifestDigest(bad, name); e == nil {
			t.Fatalf("accepted unsafe manifest: %q", bad)
		}
	}
	if got, e := manifestDigest(strings.ToUpper(hash)+"  *"+name+"\r\n", name); e != nil || got != "sha256:"+hash {
		t.Fatal(got, e)
	}
}

func TestFallbackDownload(t *testing.T) {
	const payload = "verified archive contents"
	for _, size := range []int64{int64(len(payload)), -1} {
		c := &http.Client{Transport: testTransport(func(r *http.Request) (*http.Response, error) {
			res := response(r, 200, payload)
			res.ContentLength = size
			return res, nil
		})}
		a := asset{URL: "https://github.com/test.zip", Digest: fmt.Sprintf("sha256:%x", sha256.Sum256([]byte(payload)))}
		var n, total int64
		path := filepath.Join(t.TempDir(), "update.zip")
		e := downloadWithClient(c, a, path, func(got, expected int64) { n, total = got, expected })
		if e != nil || n != int64(len(payload)) || total != n {
			t.Fatalf("download: %v, %d/%d", e, n, total)
		}
		a.Digest = "sha256:" + strings.Repeat("a", 64)
		if e = downloadWithClient(c, a, filepath.Join(t.TempDir(), "tampered.zip"), nil); e == nil {
			t.Fatal("accepted incorrect checksum")
		}
	}
}

func TestAruniMissingAPIDigestFallsBackToManifest(t *testing.T) {
	const domain = "https://github.com/sanderstripa/aruni/releases/"
	const name = "Aruni-2.0.9-Update-x64.zip"
	hash := strings.Repeat("b", 64)
	c := &http.Client{Transport: testTransport(func(req *http.Request) (*http.Response, error) {
		switch req.URL.String() {
		case "https://api.github.com/repos/sanderstripa/aruni/releases?per_page=30":
			manifest := "[{\"tag_name\":\"v2.0.9\",\"assets\":[{\"name\":\"" + name +
				"\",\"size\":1000,\"browser_download_url\":\"" + domain + "download/v2.0.9/" + name + "\"}]}]"
			return response(req, 200, manifest), nil
		case domain + "latest":
			res := response(req, 302, "")
			res.Header.Set("Location", domain+"tag/v2.0.9")
			return res, nil
		case domain + "download/v2.0.9/SHA256SUMS.txt":
			return response(req, 200, hash+"  "+name+"\n"), nil
		default:
			t.Fatalf("unexpected request: %s", req.URL)
			return nil, nil
		}
	})}
	version, candidate, err := checkWithClient(c, "aruni", "Aruni", "2.0.8")
	if err != nil || version != "2.0.9" || candidate.Name != name || candidate.Digest != "sha256:"+hash {
		t.Fatalf("expected the tag-specific checksum fallback: %s %+v %v", version, candidate, err)
	}
}
