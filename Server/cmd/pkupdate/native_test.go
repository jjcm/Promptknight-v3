package main

import (
	"context"
	"crypto/ed25519"
	"crypto/sha256"
	"fmt"
	"net/http"
	"net/http/httptest"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"
	"testing"
	"time"

	"promptknight/internal/pkpatch"
)

// Opt-in release check for an installed game. Default to an ephemeral
// loopback release. PK_TEST_PUBLISHED=1 uses the archived game's original
// helper and the public HTTPS download. Both run in a disposable profile.
// Use an extracted old build and an extracted candidate, never the workspace.
func TestNativeGame(t *testing.T) {
	before, after := os.Getenv("PK_TEST_BEFORE"), os.Getenv("PK_TEST_AFTER")
	if before == "" && after == "" {
		t.Skip("requires an extracted game pair")
	}
	if !filepath.IsAbs(before) || !filepath.IsAbs(after) {
		t.Fatal("use absolute game paths")
	}
	dir, err := filepath.EvalSymlinks(t.TempDir())
	if err != nil {
		t.Fatal(err)
	}
	home := filepath.Join(dir, "profile")
	if err = os.Mkdir(home, 0700); err != nil {
		t.Fatal(err)
	}
	t.Setenv("HOME", home)
	t.Setenv("XDG_CONFIG_HOME", filepath.Join(home, ".config"))
	t.Setenv("XDG_DATA_HOME", filepath.Join(home, ".local/share"))
	t.Setenv("XDG_CACHE_HOME", filepath.Join(home, ".cache"))
	var x install
	folder := "Game Copy"
	x.Platform = "linux"
	if runtime.GOOS == "darwin" {
		folder += ".app"
		x.Platform = "mac"
	}
	x.root = filepath.Join(dir, folder)
	cache, err := os.UserCacheDir()
	if err != nil {
		t.Fatal(err)
	}
	x.Cache = filepath.Join(cache, "PromptKnight", "Updates", fmt.Sprintf("%x", sha256.Sum256([]byte(x.root))))
	x.From = os.Getenv("PK_TEST_FROM")
	if !pkpatch.Version(x.From) {
		t.Fatal("set PK_TEST_FROM to the old release number")
	}
	if !runnable(executable(before, x.Platform)) || !runnable(executable(after, x.Platform)) {
		t.Fatal("missing game")
	}
	data, err := exec.Command(helper(after, x.Platform), "-version").Output()
	if err != nil {
		t.Fatal(err)
	}
	to := strings.TrimSpace(string(data))
	if !pkpatch.Newer(to, x.From) {
		t.Fatal("expected a newer candidate")
	}
	if err = os.CopyFS(x.root, os.DirFS(before)); err != nil {
		t.Fatal(err)
	}
	m := stageForGame(t, &x, dir, after, to)
	if err = pkpatch.CheckTree(after, m.Target); err != nil {
		t.Fatal("the update does not match the supplied target", err)
	}
	runUpdatedGame(t, x, m, home)
}

func stageForGame(t *testing.T, x *install, dir, after, to string) pkpatch.Manifest {
	t.Helper()
	if os.Getenv("PK_TEST_PUBLISHED") == "1" {
		// Keep the original desktop binary and its embedded URL and key.
		// This detects stale builds, wrong pins and CDN delivery errors.
		x.Key = pkpatch.Public()
		ctx, cancel := context.WithTimeout(context.Background(), 5*time.Minute)
		defer cancel()
		out, err := exec.CommandContext(ctx, helper(x.root, x.Platform)).Output()
		if err != nil || !strings.Contains(string(out), `"phase":"ready"`) {
			t.Fatalf("published helper did not stage the patch: %v", err)
		}
		m, err := x.Ready()
		if err != nil || m.To != to {
			t.Fatalf("expected %s, staged %s: %v", to, m.To, err)
		}
		t.Logf("original %s %s helper verified the signed public update to %s, %d bytes", x.Platform, x.From, to, m.Bytes)
		return m
	}
	pub, priv, err := ed25519.GenerateKey(nil)
	if err != nil {
		t.Fatal(err)
	}
	x.Key = pub
	started := time.Now()
	dest := filepath.Join(dir, "object")
	m, _, err := pkpatch.Build(x.root, after, dest, pkpatch.Manifest{
		From: x.From, To: to, Platform: x.Platform, Notarized: os.Getenv("PK_TEST_NOTARIZED") == "1"})
	if err != nil {
		t.Fatal(err)
	}
	t.Logf("%s %s -> %s, %d bytes from %d installed, generated in %s", x.Platform, x.From, to, m.Bytes, m.Installed, time.Since(started).Round(time.Millisecond))
	raw, err := m.Sign(priv)
	if err != nil {
		t.Fatal(err)
	}
	route := "/v1/updates/" + x.Platform + "/" + x.From
	svc := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		switch r.URL.Path {
		case route:
			_, _ = w.Write(raw)
		case route + "/" + m.SHA:
			w.Header().Set("ETag", fmt.Sprintf("%q", m.SHA))
			http.ServeFile(w, r, dest)
		default:
			http.NotFound(w, r)
		}
	}))
	defer svc.Close()
	x.Origin = svc.URL
	x.Web = svc.Client()
	if _, err = x.Stage(context.Background()); err != nil {
		t.Fatal(err)
	}
	return m
}

func runUpdatedGame(t *testing.T, x install, m pkpatch.Manifest, home string) {
	t.Helper()
	x.validate = platformCheck
	var child *exec.Cmd
	defer func() {
		if child != nil && child.Process != nil {
			_ = child.Process.Kill()
		}
	}()
	x.start = func(m pkpatch.Manifest) error {
		return x.launchWith(m, func(token string) (*exec.Cmd, error) {
			child = x.gameCommand(token)
			child.Args = append(child.Args, "-RenderOffscreen", "-NoFocus", "-NoCrashReports", "-NoSplash", "-windowed", "-unattended", "-NoSound", "-ResX=1024", "-ResY=576", "-UserDir="+home, "-NightProfile=patchcheck")
			if x.Platform == "linux" && os.Getenv("PK_TEST_LVP") != "" {
				t.Setenv("VK_DRIVER_FILES", os.Getenv("PK_TEST_LVP"))
				t.Setenv("VK_ICD_FILENAMES", os.Getenv("PK_TEST_LVP"))
				t.Setenv("LP_NUM_THREADS", "4")
				child.Env = os.Environ()
				child.Args = append(child.Args, "-vulkan", "-sm5", "-AllowCPUDevices")
			}
			child.Stderr = os.Stderr
			if e := child.Start(); e != nil {
				return child, e
			}
			timer := time.AfterFunc(160*time.Second, func() { _ = child.Process.Kill() })
			t.Cleanup(func() { timer.Stop() })
			return child, nil
		})
	}
	started := time.Now()
	if err := x.apply(); err != nil {
		t.Fatal(err)
	}
	if err := pkpatch.CheckTree(x.root, m.Target); err != nil {
		t.Fatal(err)
	}
	if _, err := os.Lstat(x.Delta(m)); !os.IsNotExist(err) {
		t.Fatal("delta still present")
	}
	t.Logf("native signature and content validated, game acknowledged the new lobby in %s", time.Since(started).Round(time.Millisecond))
}
