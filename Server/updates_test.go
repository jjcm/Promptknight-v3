package main

import (
	"bytes"
	"context"
	"crypto/ed25519"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"testing"

	"promptknight/internal/pkpatch"
)

func TestPatchDelivery(t *testing.T) {
	a := testServer(t)
	pub, secret, _ := ed25519.GenerateKey(nil)
	mux := http.NewServeMux()
	a.updates(mux, pub)
	remote := httptest.NewServer(mux)
	defer remote.Close()
	base := t.TempDir()
	to := t.TempDir()
	os.WriteFile(filepath.Join(base, "game"), bytes.Repeat([]byte("old-release"), 4096), 0755)
	os.WriteFile(filepath.Join(to, "game"), bytes.Repeat([]byte("updated-release"), 4096), 0755)
	patch := filepath.Join(t.TempDir(), "delta")
	m, _, err := pkpatch.Build(base, to, patch, pkpatch.Manifest{Platform: "linux", From: "0.7.0", To: "0.7.1"})
	if err != nil {
		t.Fatal(err)
	}
	index, _ := m.Sign(secret)
	data, _ := os.ReadFile(patch)
	a.files.Store("/release/"+m.SHA+".pkd", data)
	c := pkpatch.Client{Platform: m.Platform, From: m.From, Origin: remote.URL, Cache: t.TempDir(), Web: remote.Client(), Key: pub}
	file := filepath.Join(a.cfg.State, "delta-linux-0.7.0.json")
	write := func(path string, b []byte) {
		if err := os.WriteFile(path, b, 0600); err != nil {
			t.Fatal(err)
		}
	}
	write(file, index)
	releasePath := filepath.Join(a.cfg.State, "release-linux.json")
	serve := func(v string) { write(releasePath, encode(release{v, digest([]byte("full")), 1097, false})) }
	ctx := context.Background()
	empty := func() {
		if result, e := c.Stage(ctx); e != nil || result.To != "" {
			t.Fatal("premature advertisement", result, e)
		}
	}
	empty()
	serve("0.7.0")
	empty()
	serve("0.7.1")
	write(file, []byte("{}"))
	empty()
	write(file, index)
	write(c.Delta(m)+".part", data[:8])
	got, e := c.Stage(ctx)
	if e != nil || got != m {
		t.Fatal(got, e)
	}
	if err = pkpatch.Restore(base, t.TempDir(), c.Delta(got), got); err != nil {
		t.Fatal(err)
	}
	for _, path := range []string{"linux/0.7.0/" + digest([]byte("wrong")), "mac/0.7.0/" + m.SHA, "debug/0.7.0", "linux/bogus"} {
		r := httptest.NewRecorder()
		mux.ServeHTTP(r, httptest.NewRequest("GET", "/v1/updates/"+path, nil))
		if r.Code != 404 {
			t.Fatalf("leaked %s %d", path, r.Code)
		}
	}
}
