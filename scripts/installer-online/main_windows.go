//go:build windows

package main

import (
	"embed"
	"fmt"
	"sync/atomic"

	"connect-installer.local/core/core"
	"connect-installer.local/core/products"
	"golang.org/x/sys/windows"
)

//go:embed ribbon.png
var ribbon embed.FS

type onlineSetup struct{ progress atomic.Pointer[core.Progress] }

func (a *onlineSetup) Install(opts core.Options) error {
	return installLatest(opts.Language, opts.Theme, func(stage string, percent int) {
		a.progress.Store(&core.Progress{Stage: stage, Percent: percent, Indeterminate: stage != "download"})
	})
}
func (a *onlineSetup) Progress() core.Progress {
	if p := a.progress.Load(); p != nil {
		return *p
	}
	return core.Progress{Stage: "check", Indeterminate: true}
}
func (*onlineSetup) Remove() error                      { return fmt.Errorf("invalid operation") }
func (*onlineSetup) Open() error                        { return fmt.Errorf("invalid operation") }
func (*onlineSetup) Action(string, []byte) (any, error) { return nil, fmt.Errorf("invalid operation") }

func main() {
	config := products.Configure("aruni", "", ribbon)
	config.ID = "aruni-online"
	config.WebviewUserData = "Aruni Online Setup"
	lang, _, _ := windows.NewLazySystemDLL("kernel32.dll").NewProc("GetUserDefaultUILanguage").Call()
	config.SystemLanguage = "en"
	if lang&0x3ff == 0x19 {
		config.SystemLanguage = "ru"
	}
	if err := core.Run(config, &onlineSetup{}); err != nil {
		panic(err)
	}
}
