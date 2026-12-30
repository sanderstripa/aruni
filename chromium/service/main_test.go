package main

import (
	"net/http"
	"os"
	"path/filepath"
	"testing"
)

func TestGitHubRedirect(t *testing.T) {
	for _, test := range []struct {
		name, source, target string
		hops                 int
		allowed              bool
	}{
		{"renamed repository", releasesAPI, "https://api.github.com/repositories/1367247790/releases?per_page=50", 1, true},
		{"release CDN", releaseDownloads, "https://release-assets.githubusercontent.com/package", 1, true},
		{"API from download", releaseDownloads, releasesAPI, 1, false},
		{"non-HTTPS", releasesAPI, "http://api.github.com/repositories/1367247790/releases", 1, false},
		{"unrelated host", releasesAPI, "https://api.github.com.example.org/releases", 1, false},
		{"too many redirects", releasesAPI, releasesAPI, 5, false},
	} {
		t.Run(test.name, func(t *testing.T) {
			initial, err := http.NewRequest(http.MethodGet, test.source, nil)
			must(err)
			target, err := http.NewRequest(http.MethodGet, test.target, nil)
			must(err)
			via := make([]*http.Request, test.hops)
			via[0] = initial
			if err := checkGitHubRedirect(target, via); (err == nil) != test.allowed {
				t.Fatalf("checkGitHubRedirect returned %v, allowed = %v", err, test.allowed)
			}
		})
	}
}

func TestNumericVersion(t *testing.T) {
	for _, c := range []struct {
		a, b string
		want bool
	}{{"1.0.100", "1.0.94", true}, {"1.0.93", "1.0.94", false}, {"1.0.94", "1.0.94", false}, {"1.2.0", "1.10.0", false}, {"2.0.0", "1.99.99", true}} {
		if newer(c.a, c.b) != c.want {
			t.Fatal(c)
		}
	}
}
func TestDigest(t *testing.T) {
	a := asset{Size: 3, Digest: "sha256:ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"}
	file := filepath.Join(t.TempDir(), "test")
	must(os.WriteFile(file, []byte("abc"), 0600))
	verify(file, a)
	for _, s := range []string{"abd", "ab", ""} {
		if s == "" {
			must(os.Remove(file))
		} else {
			must(os.WriteFile(file, []byte(s), 0600))
		}
		func() {
			defer func() {
				if recover() == nil {
					t.Fatal("accepted corrupt or missing file")
				}
			}()
			verify(file, a)
		}()
	}
}

func TestDigestInManifest(t *testing.T) {
	const name = "Aruni-2.0.8-Preview-Release-x64.exe"
	const checksum = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
	line := checksum + " *" + name
	if digest, err := digestInManifest(line+"\r\n", name); err != nil || digest != "sha256:"+checksum {
		t.Fatalf("digest = %q, err = %v", digest, err)
	}
	for _, manifest := range []string{"", line + "\n" + line, "invalid " + name} {
		if _, err := digestInManifest(manifest, name); err == nil {
			t.Fatal("accepted invalid manifest")
		}
	}
}
