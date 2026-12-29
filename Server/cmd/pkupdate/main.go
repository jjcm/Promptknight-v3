// PromptKnightUpdate is embedded in the shipping desktop tree. There are no
// flags for changing the service, install root, key, command or source version.
package main

import (
	"context"
	"crypto/sha256"
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"net/http"
	"os"
	"path/filepath"
	"runtime"
	"strings"
	"time"

	"promptknight/internal/pkpatch"
)

var version = "dev"

const site = "https://promptknight.fun"

func report(phase string, m pkpatch.Manifest, n int64) {
	_ = json.NewEncoder(os.Stdout).Encode(map[string]any{"phase": phase, "version": m.To, "done": n, "bytes": m.Bytes})
}
func local() (install, error) {
	var x install
	exe, err := os.Executable()
	if err != nil {
		return x, err
	}
	exe, err = launcherPath(exe)
	if err != nil {
		return x, err
	}
	root := filepath.Dir(exe)
	platform := "linux"
	if runtime.GOOS == "darwin" {
		root = filepath.Dir(filepath.Dir(root))
		platform = "mac"
	} else if runtime.GOOS == "windows" {
		platform = "windows"
		root = filepath.Join(root, "Game")
	}
	if !pkpatch.Version(version) || exe != helper(root, platform) || !runnable(executable(root, platform)) {
		return x, pkpatch.ErrBase
	}
	base, err := os.UserCacheDir()
	if err != nil {
		return x, err
	}
	dir := filepath.Join(base, "PromptKnight", "Updates", fmt.Sprintf("%x", sha256.Sum256([]byte(root))))
	if err = os.MkdirAll(dir, 0700); err != nil {
		return x, err
	}
	info, err := os.Lstat(dir)
	if err != nil || !info.IsDir() || (runtime.GOOS != "windows" && info.Mode().Perm()&0077 != 0) {
		return x, pkpatch.ErrBase
	}
	x.root = root
	x.Client = pkpatch.Client{Origin: site, Platform: platform, From: version, Cache: dir, Report: report, Key: pkpatch.Public(),
		Web: &http.Client{Timeout: 20 * time.Minute, CheckRedirect: func(*http.Request, []*http.Request) error { return http.ErrUseLastResponse }}}
	x.validate = platformCheck
	return x, nil
}

// Only graphics options with fixed names and bounded pixel dimensions are
// preserved. Never accept a caller-provided executable or arbitrary argv.
type displayOptions struct {
	switches map[string]*bool
	x, y     *int
}

var launchSwitches = []string{"windowed", "fullscreen", "borderless", "nosound", "nosplash", "novsync", "sm5", "sm6", "vulkan", "allowcpudevices", "dx11", "dx12", "d3d11", "d3d12"}

func displayFlags(fs *flag.FlagSet) displayOptions {
	d := displayOptions{switches: make(map[string]*bool)}
	for _, name := range launchSwitches {
		d.switches[name] = fs.Bool("keep-"+name, false, "preserve an explicit display or audio option")
	}
	d.x = fs.Int("keep-resx", 0, "explicit window width")
	d.y = fs.Int("keep-resy", 0, "explicit window height")
	return d
}

func (d displayOptions) args(platform string) []string {
	var args []string
	for _, name := range launchSwitches {
		if platform != "linux" && (name == "vulkan" || name == "allowcpudevices") {
			continue
		}
		if platform != "windows" && (strings.HasPrefix(name, "dx") || strings.HasPrefix(name, "d3d")) {
			continue
		}
		if *d.switches[name] {
			args = append(args, "-"+name)
		}
	}
	for i, v := range []int{*d.x, *d.y} {
		if v >= 320 && v <= 16384 {
			args = append(args, fmt.Sprintf("-Res%c=%d", "XY"[i], v))
		}
	}
	return args
}

func run() error {
	view := displayFlags(flag.CommandLine)
	apply := flag.Int("install", 0, "apply after the parent game exits")
	receipt := flag.String("confirm", "", "confirm lobby launch")
	show := flag.Bool("version", false, "show the embedded release version")
	flag.Parse()
	if *show {
		fmt.Println(version)
		return nil
	}
	x, err := local()
	if err != nil {
		return err
	}
	if *receipt != "" {
		return x.confirm(*receipt)
	}
	lock, err := os.OpenFile(filepath.Join(x.Cache, "lock"), os.O_RDWR|os.O_CREATE, 0600)
	if err != nil {
		return err
	}
	defer lock.Close()
	if err = takeLock(lock); err != nil {
		return err
	}
	if *apply == 0 {
		m, err := x.Stage(context.Background())
		if errors.Is(err, pkpatch.ErrRollback) {
			report("rollback", m, 0)
			return nil
		}
		if err != nil {
			return err
		}
		if m.To == "" {
			report("current", m, 0)
			return nil
		}
		report("ready", m, m.Bytes)
		return nil
	}
	if *apply < 2 || *apply != os.Getppid() {
		return pkpatch.ErrBase
	}
	x.display = view.args(x.Platform)
	x.start = x.launch
	closed := false
	x.wait = func() error {
		report("closing", pkpatch.Manifest{}, 0)
		if err := waitFor(*apply); err != nil {
			return err
		}
		closed = true
		return nil
	}
	err = x.apply()
	if err != nil && closed {
		// The UI has exited so stdout may no longer exist. Give the
		// player their still-working installation back.
		if runnable(executable(x.root, x.Platform)) {
			_, _ = x.game("")
		}
		os.Exit(1)
	}
	return err
}

func main() {
	if err := entry(); err != nil {
		phase := "error"
		if errors.Is(err, pkpatch.ErrBase) || errors.Is(err, os.ErrPermission) {
			phase = "manual"
		}
		report(phase, pkpatch.Manifest{}, 0)
		os.Exit(1)
	}
}
