package main

import (
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strconv"
	"strings"
	"syscall"
	"time"
	"unsafe"
)

var product, repo, current string // set by the build; never accepted from external input.
var kernel = syscall.NewLazyDLL("kernel32.dll")
var user = syscall.NewLazyDLL("user32.dll")

func wide(s string) *uint16 { p, _ := syscall.UTF16PtrFromString(s); return p }
func closeHandle(h uintptr) { kernel.NewProc("CloseHandle").Call(h) }
func wait(h uintptr, ms uintptr) uintptr {
	r, _, _ := kernel.NewProc("WaitForSingleObject").Call(h, ms)
	return r
}
func regularPath(p string) error {
	for q := p; ; q = filepath.Dir(q) {
		i, e := os.Lstat(q)
		if e == nil {
			if i.Mode()&os.ModeSymlink != 0 {
				return errors.New("link in update path")
			}
			a, _, _ := kernel.NewProc("GetFileAttributesW").Call(uintptr(unsafe.Pointer(wide(q))))
			if a == 0xffffffff || a&0x400 != 0 {
				return errors.New("reparse point in update path")
			}
		} else if !os.IsNotExist(e) {
			return e
		}
		if filepath.Dir(q) == q {
			break
		}
	}
	return nil
}
func copyNew(src, dst string) error {
	in, e := os.Open(src)
	if e != nil {
		return e
	}
	defer in.Close()
	out, e := os.OpenFile(dst, os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	if e != nil {
		return e
	}
	_, e = io.Copy(out, in)
	if e == nil {
		e = out.Sync()
	}
	c := out.Close()
	if e != nil {
		return e
	}
	return c
}
func replace(src, dst string) error {
	return moveFile(src, dst, 9)
}

func moveFile(src, dst string, flags uintptr) error {
	r, _, e := kernel.NewProc("MoveFileExW").Call(uintptr(unsafe.Pointer(wide(src))), uintptr(unsafe.Pointer(wide(dst))), flags)
	if r == 0 {
		return e
	}
	return nil
}

type entry struct {
	Name    string
	Existed bool
}
type journal struct {
	Entries []entry
	Version string
}

func writeJournal(path string, j journal) error {
	b, err := json.Marshal(j)
	if err != nil {
		return err
	}
	tmp, err := os.CreateTemp(filepath.Dir(path), ".update-journal-")
	if err != nil {
		return err
	}
	defer os.Remove(tmp.Name())
	_, err = tmp.Write(b)
	if err == nil {
		err = tmp.Sync()
	}
	closeErr := tmp.Close()
	if err != nil {
		return err
	}
	if closeErr != nil {
		return closeErr
	}
	// Publish only a complete journal and never replace an existing marker.
	const moveWriteThrough = 8
	return moveFile(tmp.Name(), path, moveWriteThrough)
}
func restore(root, tx string, j journal) error {
	for i := len(j.Entries) - 1; i >= 0; i-- {
		x := j.Entries[i]
		if !safeName(x.Name) || (!allowed(product, x.Name) && !(product == "Aruni" && x.Name == aruniOwnershipFile)) {
			return errors.New("invalid journal")
		}
		dst := filepath.Join(root, filepath.FromSlash(x.Name))
		if e := regularPath(dst); e != nil {
			return e
		}
		if x.Existed {
			backup := filepath.Join(tx, "backup", filepath.FromSlash(x.Name))
			if e := regularPath(backup); e != nil {
				return e
			}
			tmp, e := os.CreateTemp(filepath.Dir(dst), ".update-restore-")
			if e != nil {
				return e
			}
			p := tmp.Name()
			tmp.Close()
			os.Remove(p)
			if e = copyNew(backup, p); e != nil {
				return e
			}
			if e = replace(p, dst); e != nil {
				os.Remove(p)
				return e
			}
		} else if e := os.Remove(dst); e != nil && !os.IsNotExist(e) {
			return e
		}
	}
	return nil
}
func prepare(root, tx, stage string, names []string, v string) (journal, error) {
	j := journal{Version: v}
	for _, n := range names {
		dst := filepath.Join(root, filepath.FromSlash(n))
		if e := regularPath(dst); e != nil {
			return j, e
		}
		x := entry{Name: n}
		if info, e := os.Lstat(dst); e == nil {
			if !info.Mode().IsRegular() {
				return j, errors.New("destination is not a regular file")
			}
			x.Existed = true
			backup := filepath.Join(tx, "backup", filepath.FromSlash(n))
			if e = os.MkdirAll(filepath.Dir(backup), 0700); e != nil {
				return j, e
			}
			if e = copyNew(dst, backup); e != nil {
				return j, e
			}
		} else if !os.IsNotExist(e) {
			return j, e
		}
		j.Entries = append(j.Entries, x)
	}
	return j, writeJournal(filepath.Join(tx, "journal.json"), j)
}
func apply(root, stage string, j journal) error {
	for _, x := range j.Entries {
		dst := filepath.Join(root, filepath.FromSlash(x.Name))
		if e := regularPath(dst); e != nil {
			return e
		}
		if e := os.MkdirAll(filepath.Dir(dst), 0700); e != nil {
			return e
		}
		if e := replace(filepath.Join(stage, filepath.FromSlash(x.Name)), dst); e != nil {
			return e
		}
	}
	return nil
}
func fileVersion(path string) (string, error) {
	dll := syscall.NewLazyDLL("version.dll")
	p := wide(path)
	size, _, _ := dll.NewProc("GetFileVersionInfoSizeW").Call(uintptr(unsafe.Pointer(p)), 0)
	if size == 0 || size > 1<<20 {
		return "", errors.New("missing executable version")
	}
	buf := make([]byte, size)
	ok, _, e := dll.NewProc("GetFileVersionInfoW").Call(uintptr(unsafe.Pointer(p)), 0, size, uintptr(unsafe.Pointer(&buf[0])))
	if ok == 0 {
		return "", e
	}
	var info *[13]uint32
	var n uint32
	ok, _, e = dll.NewProc("VerQueryValueW").Call(uintptr(unsafe.Pointer(&buf[0])), uintptr(unsafe.Pointer(wide(`\`))), uintptr(unsafe.Pointer(&info)), uintptr(unsafe.Pointer(&n)))
	if ok == 0 || n < 52 || info == nil || info[0] != 0xfeef04bd {
		return "", errors.New("invalid executable version")
	}
	result := fmt.Sprintf("%d.%d.%d", info[4]>>16, info[4]&65535, info[5]>>16)
	runtime.KeepAlive(buf)
	return result, nil
}

// Update states travel to the existing app window. No updater-owned UI.
const statusMessage = 0x805d
const (
	checking    = 1
	upToDate    = 2
	available   = 3
	downloading = 4
	ready       = 5
	installing  = 6
	failed      = 7
	recovery    = 9
	busy        = 10
)

func notify(hwnd uintptr, state uintptr, value uintptr) {
	user.NewProc("PostMessageW").Call(hwnd, statusMessage, state, value)
}
func packVersion(v string) uintptr {
	n, ok := version(v)
	if !ok || n[0] > 65535 || n[1] > 65535 || n[2] > 65535 {
		return 0
	}
	return uintptr(n[0]<<32 | n[1]<<16 | n[2])
}
func awaitAction(event, parent uintptr) error {
	handles := [2]uintptr{parent, event}
	r, _, _ := kernel.NewProc("WaitForMultipleObjects").Call(2, uintptr(unsafe.Pointer(&handles[0])), 0, 0xffffffff)
	if r != 1 {
		return errors.New("application closed before update confirmation")
	}
	return nil
}
func actionName(pid uint32) string {
	return fmt.Sprintf("Local\\SanderStripa.UpdateAction.%s.%d", product, pid)
}
func updateRegistration(root, v string) {
	reg := filepath.Join(os.Getenv("SystemRoot"), "System32", "reg.exe")

	registrationName := product
	if product == "Aruni" {
		registrationName = "AruniChromium"
	}
	key := `HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\` + registrationName
	query := func(name string) string {
		c := exec.Command(reg, "query", key, "/v", name)
		c.SysProcAttr = &syscall.SysProcAttr{HideWindow: true}
		b, e := c.Output()
		if e != nil {
			return ""
		}
		for _, line := range strings.Split(string(b), "\n") {
			if pos := strings.Index(line, "REG_SZ"); pos >= 0 {
				return strings.TrimSpace(line[pos+6:])
			}
		}
		return ""
	}
	if !strings.EqualFold(filepath.Clean(query("InstallLocation")), root) && !strings.EqualFold(query("DisplayIcon"), filepath.Join(root, product+".exe")) {
		return
	}
	c := exec.Command(reg, "add", key, "/v", "DisplayVersion", "/t", "REG_SZ", "/d", v, "/f")
	c.SysProcAttr = &syscall.SysProcAttr{HideWindow: true}
	_ = c.Run()
}
func processPath(h uintptr) (string, error) {
	buf := make([]uint16, 32768)
	n := uint32(len(buf))
	r, _, e := kernel.NewProc("QueryFullProcessImageNameW").Call(h, 0, uintptr(unsafe.Pointer(&buf[0])), uintptr(unsafe.Pointer(&n)))
	if r == 0 {
		return "", e
	}
	return syscall.UTF16ToString(buf[:n]), nil
}

var errBusy = errors.New("application is busy; finish current work and try again")

func stop(hwnd, h uintptr) error {
	var allowed uintptr
	r, _, e := user.NewProc("SendMessageTimeoutW").Call(hwnd, 0x805c, 0, 0, 2, 3000, uintptr(unsafe.Pointer(&allowed)))
	if r == 0 {
		return e
	}
	if allowed != 1 {
		return errBusy
	}
	if wait(h, 60000) != 0 {
		return errors.New("application did not finish safely; no files were replaced")
	}
	return nil
}
func restartCommand(exe string) *exec.Cmd {
	if product == "Aruni" {
		if profile := os.Getenv("ARUNI_UPDATE_USER_DATA_DIR"); filepath.IsAbs(profile) {
			return exec.Command(exe, "--user-data-dir="+filepath.Clean(profile))
		}
	}
	return exec.Command(exe)
}

func startOld(exe string) {
	c := restartCommand(exe)
	c.Dir = filepath.Dir(exe)
	c.Env = append(os.Environ(), "SANDER_UPDATE_FAILED=1")
	_ = c.Start()
}
func healthy(exe, token string) error {
	event, _, e := kernel.NewProc("CreateEventW").Call(0, 1, 0, uintptr(unsafe.Pointer(wide(token))))
	if event == 0 {
		return e
	}
	defer closeHandle(event)
	c := restartCommand(exe)
	c.Dir = filepath.Dir(exe)
	c.Env = append(os.Environ(), "SANDER_UPDATE_READY="+token)
	if e = c.Start(); e != nil {
		return e
	}
	done := make(chan error, 1)
	go func() { done <- c.Wait() }()
	deadline := time.Now().Add(45 * time.Second)
	for time.Now().Before(deadline) {
		select {
		case <-done:
			return errors.New("new application exited during startup")
		default:
		}
		if wait(event, 200) == 0 {
			select {
			case <-done:
				return errors.New("new application exited after startup")
			case <-time.After(750 * time.Millisecond):
				return nil
			}
		}
	}
	_ = c.Process.Kill()
	<-done
	return errors.New("updated application did not acknowledge startup")
}
func worker(pid uint32, hwnd uintptr, root string) error {
	h, _, e := kernel.NewProc("OpenProcess").Call(0x101000, 0, uintptr(pid))
	if h == 0 {
		return e
	}
	defer closeHandle(h)
	exe, e := processPath(h)
	if e != nil {
		return e
	}
	if !strings.EqualFold(filepath.Base(exe), product+".exe") || !strings.EqualFold(filepath.Dir(exe), root) {
		return errors.New("update target does not match running application")
	}
	var owner uint32
	user.NewProc("GetWindowThreadProcessId").Call(hwnd, uintptr(unsafe.Pointer(&owner)))
	if owner != pid {
		return errors.New("invalid update window")
	}
	mutex, _, me := kernel.NewProc("CreateMutexW").Call(0, 1, uintptr(unsafe.Pointer(wide("Local\\SanderStripa.UpdateCore."+product))))
	if mutex == 0 {
		return me
	}
	defer closeHandle(mutex)
	if me == syscall.Errno(183) {
		return errors.New("another update is running")
	}
	event, _, ee := kernel.NewProc("CreateEventW").Call(0, 0, 0, uintptr(unsafe.Pointer(wide(actionName(pid)))))
	if event == 0 {
		return ee
	}
	defer closeHandle(event)
	if e = regularPath(root); e != nil {
		return e
	}
	tx := filepath.Join(root, ".update-core-transaction")
	if e = regularPath(tx); e != nil {
		return e
	}
	if _, e = os.Stat(tx); e == nil {
		if _, done := os.Stat(filepath.Join(tx, "committed")); done == nil {
			if e = os.RemoveAll(tx); e != nil {
				return e
			}
		} else {
			raw, readErr := os.ReadFile(filepath.Join(tx, "journal.json"))
			if os.IsNotExist(readErr) {
				if e = os.RemoveAll(tx); e != nil {
					return e
				}
				notify(hwnd, failed, 0)
				return nil
			}
			if readErr != nil {
				return readErr
			}
			var j journal
			if e = json.Unmarshal(raw, &j); e != nil {
				return e
			}
			for {
				notify(hwnd, recovery, 0)
				if e = awaitAction(event, h); e != nil {
					return e
				}
				notify(hwnd, installing, 0)
				if e = stop(hwnd, h); e == nil {
					break
				}
				if !errors.Is(e, errBusy) {
					return e
				}
			}
			if e = restore(root, tx, j); e != nil {
				return e
			}
			if e = os.RemoveAll(tx); e != nil {
				return e
			}
			startOld(exe)
			return nil
		}
	} else if !os.IsNotExist(e) {
		return e
	}
	if installed, e := fileVersion(exe); e != nil || installed != current {
		return errors.New("installed executable version does not match updater")
	}
	v, a, e := check(repo, product, current)
	if e != nil {
		return e
	}
	if a.Name == "" {
		notify(hwnd, upToDate, 0)
		return nil
	}
	notify(hwnd, available, packVersion(v))
	if e = awaitAction(event, h); e != nil {
		return e
	}
	notify(hwnd, downloading, 0)
	work, e := os.MkdirTemp("", "update-download-")
	if e != nil {
		return e
	}
	defer os.RemoveAll(work)
	archive := filepath.Join(work, "update.zip")
	last := int64(-1)
	e = download(a, archive, func(n, total int64) {
		pct := int64(0)
		if total > 0 {
			pct = n * 100 / total
			if pct > 100 {
				pct = 100
			}
		}
		if pct != last {
			notify(hwnd, downloading, uintptr(pct))
			last = pct
		}
	})
	if e != nil {
		return e
	}
	if e = os.Mkdir(tx, 0700); e != nil {
		return e
	}
	keep := false
	defer func() {
		if !keep {
			_ = os.RemoveAll(tx)
		}
	}()
	stage := filepath.Join(tx, "stage")
	if e = os.Mkdir(stage, 0700); e != nil {
		return e
	}
	names, e := unpack(product, archive, stage)
	if e != nil {
		return e
	}
	if found, e := fileVersion(filepath.Join(stage, product+".exe")); e != nil || found != v {
		return errors.New("downloaded executable version does not match release")
	}
	if product == "Aruni" {
		if e = regularPath(filepath.Join(root, aruniOwnershipFile)); e != nil {
			return e
		}
		if e = stageAruniOwnership(root, stage, names); e != nil {
			return e
		}
		names = append(names, aruniOwnershipFile)
	}
	notify(hwnd, ready, packVersion(v))
	for {
		if e = awaitAction(event, h); e != nil {
			return e
		}
		notify(hwnd, installing, 0)
		if e = stop(hwnd, h); e == nil {
			break
		}
		if !errors.Is(e, errBusy) {
			return e
		}
		notify(hwnd, busy, packVersion(v))
	}
	j, e := prepare(root, tx, stage, names, v)
	if e != nil {
		startOld(exe)
		return e
	}
	keep = true
	failure := func(cause error) error {
		if r := restore(root, tx, j); r != nil {
			return fmt.Errorf("%v; recovery failed: %w", cause, r)
		}
		keep = false
		startOld(exe)
		return cause
	}
	if e = apply(root, stage, j); e != nil {
		return failure(e)
	}
	token := "Local\\SanderStripa.UpdateReady." + product + "." + strconv.Itoa(os.Getpid()) + "." + strconv.FormatInt(time.Now().UnixNano(), 10)
	if e = healthy(exe, token); e != nil {
		return failure(e)
	}
	if e = writeJournal(filepath.Join(tx, "committed"), j); e != nil {
		return e
	}
	updateRegistration(root, v)
	keep = false
	return nil
}
func run() error {
	if len(os.Args) == 3 && os.Args[1] == "--verify-package" {
		stage, e := os.MkdirTemp("", "update-verify-")
		if e != nil {
			return e
		}
		defer os.RemoveAll(stage)
		if _, e = unpack(product, os.Args[2], stage); e != nil {
			return e
		}
		if found, e := fileVersion(filepath.Join(stage, product+".exe")); e != nil || found != current {
			return errors.New("package version mismatch")
		}
		return nil
	}
	if product == "" || repo == "" || current == "" {
		return errors.New("invalid build")
	}
	if len(os.Args) != 4 && len(os.Args) != 6 {
		return errors.New("invalid update arguments")
	}
	pid, e := strconv.ParseUint(os.Args[1], 10, 32)
	if e != nil {
		return e
	}
	hwnd, e := strconv.ParseUint(os.Args[2], 10, 64)
	if e != nil {
		return e
	}
	if len(os.Args) == 6 {
		if os.Args[4] != "worker" {
			return errors.New("invalid update mode")
		}
		return worker(uint32(pid), uintptr(hwnd), os.Args[5])
	}
	self, e := os.Executable()
	if e != nil {
		return e
	}
	prefix := "SanderUpdate-" + product + "-"
	if list, e := os.ReadDir(os.TempDir()); e == nil {
		for _, d := range list {
			if d.IsDir() && strings.HasPrefix(d.Name(), prefix) {
				folder := filepath.Join(os.TempDir(), d.Name())
				if regularPath(folder) != nil {
					continue
				}
				if i, e := d.Info(); e == nil && time.Since(i.ModTime()) > 24*time.Hour {
					_ = os.Remove(filepath.Join(folder, "UpdateCore.exe"))
					_ = os.Remove(folder)
				}
			}
		}
	}
	temp, e := os.MkdirTemp("", prefix)
	if e != nil {
		return e
	}
	copy := filepath.Join(temp, "UpdateCore.exe")
	if e = copyNew(self, copy); e != nil {
		return e
	}
	cmd := exec.Command(copy, os.Args[1], os.Args[2], os.Args[3], "worker", filepath.Dir(self))
	return cmd.Start()
}
func main() {
	if e := run(); e != nil {
		if len(os.Args) >= 4 {
			if hwnd, err := strconv.ParseUint(os.Args[2], 10, 64); err == nil {
				notify(uintptr(hwnd), failed, 0)
			}
		}
		os.Exit(1)
	}
}
