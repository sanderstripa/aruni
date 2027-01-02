package main

import (
	"context"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"io"
	"net/http"
	"net/url"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"strings"
	"time"
)

const releaseAPI = "https://api.github.com/repos/sanderstripa/aruni/releases/latest"
const downloadBase = "https://github.com/sanderstripa/aruni/releases/download/"
const maxInstallerSize = 2 << 30

var releaseTag = regexp.MustCompile("^v[0-9]+\\.[0-9]+\\.[0-9]+$")

type installerAsset struct {
	Name   string `json:"name"`
	URL    string `json:"browser_download_url"`
	Digest string `json:"digest"`
	Size   int64  `json:"size"`
	State  string `json:"state"`
}

func releaseClient() *http.Client {
	return &http.Client{CheckRedirect: func(req *http.Request, via []*http.Request) error {
		host := req.URL.Host
		if len(via) >= 5 || req.URL.Scheme != "https" || req.URL.User != nil ||
			(host != "api.github.com" && host != "github.com" && host != "release-assets.githubusercontent.com" && host != "objects.githubusercontent.com") {
			return fmt.Errorf("unexpected GitHub redirect")
		}
		return nil
	}}
}

func get(ctx context.Context, client *http.Client, address string) (*http.Response, error) {
	req, err := http.NewRequestWithContext(ctx, http.MethodGet, address, nil)
	if err != nil {
		return nil, err
	}
	req.Header.Set("User-Agent", "Aruni-Online-Setup")
	req.Header.Set("Cache-Control", "no-cache")
	res, err := client.Do(req)
	if err != nil {
		return nil, err
	}
	if res.StatusCode != http.StatusOK {
		res.Body.Close()
		return nil, fmt.Errorf("GitHub returned HTTP %d", res.StatusCode)
	}
	return res, nil
}

func latest(ctx context.Context, client *http.Client, endpoint string) (installerAsset, error) {
	res, err := get(ctx, client, endpoint)
	if err != nil {
		return installerAsset{}, err
	}
	defer res.Body.Close()
	var release struct {
		Tag        string `json:"tag_name"`
		Draft      bool
		Prerelease bool
		Assets     []installerAsset
	}
	if err := json.NewDecoder(io.LimitReader(res.Body, 1<<20)).Decode(&release); err != nil {
		return installerAsset{}, err
	}
	if release.Draft || release.Prerelease || !releaseTag.MatchString(release.Tag) {
		return installerAsset{}, fmt.Errorf("no final Aruni release")
	}
	name := "Aruni-" + release.Tag[1:] + "-Preview-Release-x64.exe"
	for _, asset := range release.Assets {
		if asset.Name != name {
			continue
		}
		digest, digestErr := hex.DecodeString(strings.TrimPrefix(asset.Digest, "sha256:"))
		if asset.State == "uploaded" && asset.Size > 0 && asset.Size <= maxInstallerSize &&
			strings.HasPrefix(asset.Digest, "sha256:") && digestErr == nil && len(digest) == sha256.Size &&
			asset.URL == downloadBase+release.Tag+"/"+url.PathEscape(name) {
			return asset, nil
		}
	}
	return installerAsset{}, fmt.Errorf("the final release has no verified offline installer")
}

func download(ctx context.Context, client *http.Client, asset installerAsset, dest string, progress func(int)) error {
	res, err := get(ctx, client, asset.URL)
	if err != nil {
		return err
	}
	defer res.Body.Close()
	if res.ContentLength >= 0 && res.ContentLength != asset.Size {
		return fmt.Errorf("installer size differs from release metadata")
	}
	file, err := os.OpenFile(dest, os.O_WRONLY|os.O_CREATE|os.O_EXCL, 0600)
	if err != nil {
		return err
	}
	hash := sha256.New()
	var total int64
	writer := io.MultiWriter(file, hash)
	var last int
	source := io.LimitReader(res.Body, asset.Size+1)
	buffer := make([]byte, 128<<10)
	for {
		n, readErr := source.Read(buffer)
		if n > 0 {
			if _, err = writer.Write(buffer[:n]); err != nil {
				break
			}
			total += int64(n)
			percent := min(int(total*100/asset.Size), 99)
			if percent != last {
				progress(percent)
				last = percent
			}
		}
		if readErr == io.EOF {
			break
		}
		if readErr != nil {
			err = readErr
			break
		}
	}
	closeErr := file.Close()
	if err != nil {
		return err
	}
	if closeErr != nil {
		return closeErr
	}
	if total != asset.Size || !strings.EqualFold(hex.EncodeToString(hash.Sum(nil)), asset.Digest[len("sha256:"):]) {
		return fmt.Errorf("installer failed SHA-256 verification")
	}
	progress(100)
	return nil
}

func installLatest(language, theme string, progress func(string, int)) error {
	client := releaseClient()
	progress("check", 0)
	checkCtx, cancel := context.WithTimeout(context.Background(), 30*time.Second)
	asset, err := latest(checkCtx, client, releaseAPI)
	cancel()
	if err != nil {
		return fmt.Errorf("check: %w", err)
	}
	dir, err := os.MkdirTemp("", "Aruni-Online-")
	if err != nil {
		return fmt.Errorf("download: %w", err)
	}
	defer os.RemoveAll(dir)
	dest := filepath.Join(dir, asset.Name)
	progress("download", 0)
	downloadCtx, cancel := context.WithTimeout(context.Background(), time.Hour)
	err = download(downloadCtx, client, asset, dest, func(percent int) { progress("download", percent) })
	cancel()
	if err != nil {
		return fmt.Errorf("download: %w", err)
	}
	progress("install", 0)
	if err := exec.Command(dest, "--online-install", language, theme).Run(); err != nil {
		return fmt.Errorf("install: %w", err)
	}
	return nil
}
