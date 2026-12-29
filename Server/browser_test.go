package main

import (
	"bytes"
	"net/http/httptest"
	"os"
	"os/exec"
	"path/filepath"
	"testing"
	"time"
)

// Optional end-to-end client run. Nothing in this fixture can reach a live
// release, player account or generation queue. Its worker key dies with it.
func TestBrowserPreview(t *testing.T) {
	if os.Getenv("PK_TEST_BROWSER") != "1" {
		t.Skip("set PK_TEST_BROWSER=1 with Playwright and Chrome installed")
	}
	a := testServer(t)
	a.step.Store(time.Now().Unix())
	ui := httptest.NewUnstartedServer(a.h)
	a.cfg.Origin = "http://" + ui.Listener.Addr().String()
	for _, v := range []distribution{macBuild, linuxBuild, windowsBuild} {
		b := []byte("PromptKnight local test archive")
		if v.platform == "linux" {
			b = []byte("PromptKnight local linux archive")
		} else if v.platform == "windows" {
			b = []byte("PromptKnight local windows archive")
		}
		tag := digest(b)
		a.files.Store("/release/"+tag+v.extension, b)
		if err := os.WriteFile(filepath.Join(a.cfg.State, v.manifest), encode(release{"0.7.0", tag, int64(len(b)), false}), 0600); err != nil {
			t.Fatal(err)
		}
	}
	ui.Start()
	defer ui.Close()
	py := os.Getenv("PK_TEST_PYTHON")
	if py == "" {
		py = "python3"
	}
	check := exec.Command(py, "ops/preview.py", "--fixture", "-", "--output", "WebOvernight", "--flow", "--download")
	check.Stdin = bytes.NewReader(encode(obj{"origin": ui.URL, "free": a.cfg.FreeKey}))
	report, err := check.CombinedOutput()
	if err != nil {
		t.Fatalf("%v\n%s", err, report)
	}
	t.Log(string(report))
}
