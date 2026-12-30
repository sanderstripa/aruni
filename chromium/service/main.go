package main

import (
	"crypto/sha256"
	"encoding/json"
	"fmt"
	"io"
	"net/http"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"runtime"
	"strconv"
	"strings"
	"syscall"
	"time"
	"unsafe"
)

type M = map[string]any

func must(err error) {
	if err != nil {
		panic(err)
	}
}
func emit(v any) { json.NewEncoder(os.Stdout).Encode(v) }

var kernel = syscall.NewLazyDLL("kernel32.dll")

type counters struct {
	Size, Faults                                                                                            uint32
	Peak, Working, PeakPaged, Paged, PeakNon, Non, Page, PeakPage, Private, PrivateWorkingSet, SharedCommit uintptr
}

func metrics(pid uint32) {
	snap, e := syscall.CreateToolhelp32Snapshot(syscall.TH32CS_SNAPPROCESS, 0)
	must(e)
	defer syscall.CloseHandle(snap)
	var p syscall.ProcessEntry32
	p.Size = uint32(unsafe.Sizeof(p))
	tree := map[uint32][]uint32{}
	for e = syscall.Process32First(snap, &p); e == nil; e = syscall.Process32Next(snap, &p) {
		tree[p.ParentProcessID] = append(tree[p.ParentProcessID], p.ProcessID)
	}
	var ram uintptr
	times := map[uint32]uint64{}
	exe := ""
	var walk func(uint32)
	walk = func(id uint32) {
		h, e := syscall.OpenProcess(0x1000, false, id)
		if e != nil {
			return
		}
		defer syscall.CloseHandle(h)
		var path [32768]uint16
		n := uint32(len(path))
		ok, _, _ := kernel.NewProc("QueryFullProcessImageNameW").Call(uintptr(h), 0, uintptr(unsafe.Pointer(&path[0])), uintptr(unsafe.Pointer(&n)))
		if ok == 0 {
			return
		}
		file := syscall.UTF16ToString(path[:n])
		if id == pid {
			exe = file
		}
		if !strings.EqualFold(file, exe) {
			return
		}
		var start, end, k, u syscall.Filetime
		if syscall.GetProcessTimes(h, &start, &end, &k, &u) == nil {
			times[id] = (uint64(k.HighDateTime) << 32) + uint64(k.LowDateTime) + (uint64(u.HighDateTime) << 32) + uint64(u.LowDateTime)
		}
		var c counters
		c.Size = uint32(unsafe.Sizeof(c))
		ok, _, _ = kernel.NewProc("K32GetProcessMemoryInfo").Call(uintptr(h), uintptr(unsafe.Pointer(&c)), uintptr(c.Size))
		if ok != 0 {
			if c.PrivateWorkingSet > 0 {
				ram += c.PrivateWorkingSet
			} else {
				ram += c.Private
			}
		}
		children := tree[id]
		delete(tree, id)
		for _, child := range children {
			walk(child)
		}
	}
	walk(pid)
	if ram == 0 || len(times) == 0 {
		panic("metrics")
	}
	emit(M{"ram": ram, "times": times, "cores": runtime.NumCPU(), "at": time.Now().UnixMilli()})
}

const (
	releasesAPI      = "https://api.github.com/repos/sanderstripa/aruni/releases?per_page=50"
	releaseDownloads = "https://github.com/sanderstripa/aruni/releases/download/"
)

type asset struct {
	Name, Digest string
	URL          string `json:"browser_download_url"`
	Size         int64
}
type release struct {
	Tag     string `json:"tag_name"`
	Draft   bool
	Preview bool `json:"prerelease"`
	Assets  []asset
}

func checkGitHubRedirect(r *http.Request, via []*http.Request) error {
	host := r.URL.Hostname()
	apiRedirect := host == "api.github.com" && via[0].URL.Hostname() == "api.github.com"
	downloadRedirect := host == "github.com" || strings.HasSuffix(host, ".githubusercontent.com")
	if len(via) > 4 || r.URL.Scheme != "https" || (!apiRedirect && !downloadRedirect) {
		return fmt.Errorf("blocked GitHub redirect to %s (%s)", host, r.URL.Scheme)
	}
	return nil
}

func get(url string, timeout time.Duration) *http.Response {
	client := http.Client{Timeout: timeout, CheckRedirect: checkGitHubRedirect}
	req, e := http.NewRequest(http.MethodGet, url, nil)
	must(e)
	req.Header.Set("User-Agent", "Aruni-Preview-Updater")
	// Release metadata and signed CDN redirects must be fresh.
	req.Header.Set("Cache-Control", "no-cache")
	r, e := client.Do(req)
	if e != nil {
		panic(fmt.Errorf("request to %s: %w", req.URL.Hostname(), e))
	}
	if r.StatusCode != 200 {
		r.Body.Close()
		panic(fmt.Errorf("%s returned HTTP %s", r.Request.URL.Hostname(), r.Status))
	}
	return r
}
func newer(a, b string) bool {
	parts := strings.Split(b, ".")
	for i, s := range strings.Split(a, ".") {
		x, e := strconv.ParseUint(s, 10, 32)
		must(e)
		y, e := strconv.ParseUint(parts[i], 10, 32)
		must(e)
		if x != y {
			return x > y
		}
	}
	return false
}
func latestFromAPI(current string) (string, asset) {
	r := get(releasesAPI, 30*time.Second)
	defer r.Body.Close()
	var list []release
	must(json.NewDecoder(io.LimitReader(r.Body, 8<<20)).Decode(&list))
	re := regexp.MustCompile("^(?:Aruni|Sonect)-([0-9]+[.][0-9]+[.][0-9]+)-Preview-Release-x64[.]exe$")
	var best asset
	found := false
	for _, rel := range list {
		if rel.Draft || rel.Preview {
			continue
		}
		for _, a := range rel.Assets {
			m := re.FindStringSubmatch(a.Name)
			if m == nil || a.URL != releaseDownloads+rel.Tag+"/"+a.Name || rel.Tag != "v"+m[1] {
				continue
			}
			found = true
			if newer(m[1], current) {
				current = m[1]
				best = a
			}
		}
	}
	if !found {
		panic("no compatible releases")
	}
	return current, best
}

const latestReleaseURL = "https://github.com/sanderstripa/aruni/releases/latest"
const maxUpdateInstallerSize = 1 << 30

func latest(current string) (version string, installer asset) {
	defer func() {
		if recover() != nil {
			version, installer = latestDirect(current)
		}
	}()
	return latestFromAPI(current)
}

func digestInManifest(manifest, filename string) (string, error) {
	var digest string
	validDigest := regexp.MustCompile("^[0-9a-fA-F]{64}$")
	for _, line := range strings.Split(manifest, "\n") {
		fields := strings.Fields(line)
		if len(fields) != 2 || strings.TrimPrefix(fields[1], "*") != filename {
			continue
		}
		if digest != "" || !validDigest.MatchString(fields[0]) {
			return "", fmt.Errorf("invalid or duplicate checksum for %s", filename)
		}
		digest = "sha256:" + strings.ToLower(fields[0])
	}
	if digest == "" {
		return "", fmt.Errorf("checksum missing for %s", filename)
	}
	return digest, nil
}

func latestDirect(current string) (string, asset) {
	client := http.Client{Timeout: 30 * time.Second, CheckRedirect: func(_ *http.Request, _ []*http.Request) error {
		return http.ErrUseLastResponse
	}}
	response, err := client.Get(latestReleaseURL)
	must(err)
	response.Body.Close()
	if response.StatusCode < 300 || response.StatusCode >= 400 {
		panic("GitHub did not redirect to a stable Aruni release")
	}
	target, err := response.Location()
	must(err)
	const prefix = "https://github.com/sanderstripa/aruni/releases/tag/v"
	targetURL := target.String()
	if !strings.HasPrefix(targetURL, prefix) {
		panic("unexpected GitHub release redirect")
	}
	version := strings.TrimPrefix(targetURL, prefix)
	if !regexp.MustCompile("^[0-9]{1,9}[.][0-9]{1,9}[.][0-9]{1,9}$").MatchString(version) {
		panic("invalid stable Aruni release tag")
	}
	if !newer(version, current) {
		return current, asset{}
	}
	name := "Aruni-" + version + "-Preview-Release-x64.exe"
	releaseURL := releaseDownloads + "v" + version + "/"
	sums := get(releaseURL+"SHA256SUMS.txt", 30*time.Second)
	defer sums.Body.Close()
	const maxManifestSize = 128 << 10
	manifest, err := io.ReadAll(io.LimitReader(sums.Body, maxManifestSize+1))
	must(err)
	if len(manifest) > maxManifestSize {
		panic("Aruni checksum manifest is too large")
	}
	digest, err := digestInManifest(string(manifest), name)
	must(err)
	client.CheckRedirect = checkGitHubRedirect
	info, err := client.Head(releaseURL + name)
	must(err)
	info.Body.Close()
	if info.StatusCode != http.StatusOK || info.ContentLength <= 0 ||
		info.ContentLength > maxUpdateInstallerSize {
		panic("Aruni installer has no valid content length")
	}
	return version, asset{Name: name, URL: releaseURL + name, Digest: digest, Size: info.ContentLength}
}

func validInstaller(a asset) bool {
	return a.Size > 0 && a.Size <= maxUpdateInstallerSize &&
		regexp.MustCompile(`^(?:Aruni|Sonect)-[0-9]+[.][0-9]+[.][0-9]+-Preview-Release-x64[.]exe$`).MatchString(a.Name) &&
		regexp.MustCompile(`^sha256:[0-9a-f]{64}$`).MatchString(a.Digest)
}

func verify(file string, a asset) {
	f, e := os.Open(file)
	must(e)
	defer f.Close()
	hash := sha256.New()
	size, e := io.Copy(hash, f)
	must(e)
	if size != a.Size {
		panic(fmt.Errorf("installer size mismatch: received %d bytes, expected %d", size, a.Size))
	}
	if fmt.Sprintf("sha256:%x", hash.Sum(nil)) != a.Digest {
		panic("installer failed SHA-256 verification")
	}
}
func main() {
	defer func() {
		if err := recover(); err != nil {
			if len(os.Args) > 1 && os.Args[1] == "wait" {
				title, _ := syscall.UTF16PtrFromString("Aruni Preview")
				msg, _ := syscall.UTF16PtrFromString("Не удалось установить обновление / Update failed: " + fmt.Sprint(err))
				syscall.NewLazyDLL("user32.dll").NewProc("MessageBoxW").Call(0, uintptr(unsafe.Pointer(msg)), uintptr(unsafe.Pointer(title)), 16)
			} else {
				emit(M{"error": fmt.Sprint(err)})
			}
		}
	}()
	args := os.Args
	op := args[1]
	id, e := strconv.Atoi(args[2])
	must(e)
	switch op {
	case "metrics":
		metrics(uint32(id))
		return
	case "disk":
		var total int64
		must(filepath.WalkDir(args[4], func(path string, d os.DirEntry, e error) error {
			if e != nil {
				if os.IsNotExist(e) {
					return nil
				}
				return e
			}
			i, e := d.Info()
			if e != nil {
				return nil
			}
			if i.Sys().(*syscall.Win32FileAttributeData).FileAttributes&syscall.FILE_ATTRIBUTE_REPARSE_POINT != 0 {
				if d.IsDir() {
					return filepath.SkipDir
				}
				return nil
			}
			if i.Mode().IsRegular() {
				total += i.Size()
			}
			return nil
		}))
		emit(M{"disk": total})
		return
	}
	root, e := os.UserCacheDir()
	must(e)
	dir := filepath.Join(root, "AruniUpdate")
	must(os.MkdirAll(dir, 0700))
	if op == "progress" {
		i, e := os.Stat(filepath.Join(dir, "preview.part"))
		if e == nil {
			emit(M{"bytes": i.Size()})
		} else {
			progress, _ := os.ReadFile(filepath.Join(dir, "prepare.progress"))
			size, _ := strconv.ParseUint(string(progress), 10, 63)
			emit(M{"bytes": size})
		}
		return
	}
	if op == "wait" {
		h, e := syscall.OpenProcess(0x100000, false, uint32(id))
		if e == nil {
			state, e := syscall.WaitForSingleObject(h, 120000)
			syscall.CloseHandle(h)
			must(e)
			if state != 0 {
				panic("timeout")
			}
		} else if e != syscall.Errno(87) {
			panic(e)
		}
		name, digest := args[4], args[5]
		size, err := strconv.ParseInt(args[6], 10, 64)
		must(err)
		a := asset{Name: name, Digest: digest, Size: size}
		if !validInstaller(a) {
			panic("invalid update handoff")
		}
		file := filepath.Join(dir, a.Name)
		browser := args[7]
		profile := args[8]
		defer func() {
			if failure := recover(); failure != nil {
				_ = exec.Command(browser, "--user-data-dir="+profile).Start()
				panic(failure)
			}
		}()
		runUpdateInstaller(file, a, "--aruni-apply-update", browser, profile)
		return
	}
	v, a := latest(args[3])
	if op == "check" {
		if a.Name != "" && !validInstaller(a) {
			panic("GitHub release is missing a valid installer size or SHA-256 digest")
		}
		entries, _ := os.ReadDir(dir)
		for _, entry := range entries {
			if entry.IsDir() && strings.HasPrefix(entry.Name(), "handoff-") {
				folder := filepath.Join(dir, entry.Name())
				if os.Remove(filepath.Join(folder, "handoff.exe")) == nil {
					os.Remove(folder)
				}
			}
		}
		emit(M{"version": v, "size": a.Size})
		return
	}
	if a.Name == "" {
		panic("no newer Aruni installer is available")
	}
	if !validInstaller(a) {
		panic("GitHub release is missing a valid installer size or SHA-256 digest")
	}
	file := filepath.Join(dir, a.Name)
	if op == "download" {
		lockPath, e := syscall.UTF16PtrFromString(filepath.Join(dir, "download.lock"))
		must(e)
		lock, e := syscall.CreateFile(lockPath, syscall.GENERIC_WRITE, 0, nil,
			syscall.OPEN_ALWAYS, syscall.FILE_ATTRIBUTE_NORMAL, 0)
		if e != nil {
			panic(fmt.Errorf("cannot lock the update cache at %s: %w", dir, e))
		}
		defer syscall.CloseHandle(lock)
		progressFile := filepath.Join(dir, "prepare.progress")
		_ = os.Remove(progressFile)
		r := get(a.URL, 15*time.Minute)
		defer r.Body.Close()
		part := filepath.Join(dir, "preview.part")
		f, e := os.Create(part)
		must(e)
		defer os.Remove(part)
		defer f.Close()
		_, e = io.Copy(f, io.LimitReader(r.Body, a.Size+1))
		must(e)
		must(f.Close())
		verify(part, a)
		must(os.WriteFile(progressFile, []byte(strconv.FormatInt(a.Size, 10)), 0600))
		defer os.Remove(progressFile)
		must(os.Rename(part, file))
		self, err := os.Executable()
		must(err)
		runUpdateInstaller(file, a, "--aruni-prepare-update", filepath.Join(filepath.Dir(self), "Aruni.exe"))
		emit(M{"version": v})
		return
	}
	if op != "install" {
		panic("operation")
	}
	verify(file, a)
	if info, err := os.Stat(file + ".prepared"); err != nil || !info.IsDir() {
		panic("the downloaded update has not been prepared")
	}
	self, e := os.Executable()
	must(e)
	// The installed helper must be unlocked when the installer replaces it.
	stage, e := os.MkdirTemp(dir, "handoff-")
	must(e)
	worker := filepath.Join(stage, "handoff.exe")
	binary, e := os.ReadFile(self)
	must(e)
	must(os.WriteFile(worker, binary, 0700))
	browser := filepath.Join(filepath.Dir(self), "Aruni.exe")
	cmd := exec.Command(worker, "wait", args[2], args[3], a.Name, a.Digest,
		strconv.FormatInt(a.Size, 10), browser, args[4])
	cmd.SysProcAttr = &syscall.SysProcAttr{HideWindow: true}
	must(cmd.Start())
	emit(M{"launched": true})
}

func runUpdateInstaller(file string, a asset, arguments ...string) {
	// Keep the verified bytes immutable until the child finishes reading them.
	path, err := syscall.UTF16PtrFromString(file)
	must(err)
	handle, err := syscall.CreateFile(path, syscall.GENERIC_READ, syscall.FILE_SHARE_READ,
		nil, syscall.OPEN_EXISTING, syscall.FILE_ATTRIBUTE_NORMAL, 0)
	must(err)
	defer syscall.CloseHandle(handle)
	verify(file, a)
	command := exec.Command(file, arguments...)
	command.SysProcAttr = &syscall.SysProcAttr{HideWindow: true}
	output, err := command.CombinedOutput()
	if err != nil {
		panic(fmt.Errorf("installer: %w %s", err, strings.TrimSpace(string(output))))
	}
}
