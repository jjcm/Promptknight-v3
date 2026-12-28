package main

import (
	"net"
	"net/http"
	"os"
	"path/filepath"
	"testing"
	"time"
)

// The UI test runs against a disposable SQLite database, fake credentials,
// an in-memory object store and no GPU or real checkout access.
func TestBrowserPreview(t *testing.T) {
	file := os.Getenv("PK_PREVIEW_MARKER")
	if file == "" {
		t.Skip("web preview not requested")
	}
	ln, e := net.Listen("tcp4", "127.0.0.1:0")
	if e != nil {
		t.Fatal(e)
	}
	a := testServer(t)
	a.now = time.Now
	a.cfg.Origin = "http://" + ln.Addr().String()
	dir := filepath.Dir(file)
	for _, k := range []string{"free", "rapid"} {
		_, e = a.db.Exec("INSERT INTO workers VALUES(?,?)", k, time.Now().Unix())
		if e != nil {
			t.Fatal(e)
		}
	}
	// Simulate both release targets for the download control.
	payload := []byte("PromptKnight local test archive")
	tag := digest(payload)
	a.files.Store("/release/"+tag+".zip", payload)
	if e = os.WriteFile(filepath.Join(a.cfg.State, "release.json"), encode(release{"0.4.0", tag, int64(len(payload)), false}), 0600); e != nil {
		t.Fatal(e)
	}
	payload = []byte("PromptKnight local linux archive")
	tag = digest(payload)
	a.files.Store("/release/"+tag+".tar.gz", payload)
	if e = os.WriteFile(filepath.Join(a.cfg.State, "release-linux.json"), encode(release{"0.5.0", tag, int64(len(payload)), false}), 0600); e != nil {
		t.Fatal(e)
	}
	if e = os.MkdirAll(dir, 0700); e != nil {
		t.Fatal(e)
	}
	if e = os.WriteFile(file, encode(obj{"origin": a.cfg.Origin, "free": a.cfg.FreeKey}), 0600); e != nil {
		t.Fatal(e)
	}
	defer os.Remove(file)
	srv := &http.Server{ReadHeaderTimeout: 5 * time.Second, Handler: a.h}
	go srv.Serve(ln)
	defer srv.Close()
	limit := time.Now().Add(45 * time.Minute)
	for time.Now().Before(limit) {
		if _, e = os.Stat(file); os.IsNotExist(e) {
			return
		}
		time.Sleep(250 * time.Millisecond)
	}
}
