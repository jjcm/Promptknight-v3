package main

import (
	"crypto/ed25519"
	"crypto/rand"
	"encoding/base64"
	"encoding/json"
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"testing"

	"promptknight/internal/pkpatch"
)

// TestLinuxLobbyFixture builds a disposable updater and a private test delta.
// A local game in a private X server must drive the rest of the test, including
// the Restart button, the parent PID handshake and the second game's receipt.
// The only build-time substitutions are the origin and ephemeral public key.
// With PK_LOBBY_ABORT=1 the candidate in a second test copy exits before it
// acknowledges launch. No files in the supplied application are changed.
func TestLinuxLobbyFixture(t *testing.T) {
	input, dir := os.Getenv("PK_LOBBY_GAME"), os.Getenv("PK_LOBBY_FIXTURE")
	if input == "" && dir == "" {
		t.Skip("requires a Linux game and a new fixture directory")
	}
	if !filepath.IsAbs(input) || !filepath.IsAbs(dir) || !runnable(helper(input, "linux")) ||
		!runnable(executable(input, "linux")) {
		t.Fatal("need absolute paths to the inputs")
	}
	if err := os.Mkdir(dir, 0700); err != nil {
		t.Fatal(err)
	}
	work := t.TempDir()
	pkg, err := os.Getwd()
	if err != nil {
		t.Fatal(err)
	}
	pub, priv, err := ed25519.GenerateKey(rand.Reader)
	if err != nil {
		t.Fatal(err)
	}
	write := func(name string, data []byte) {
		f, err := os.OpenFile(name, os.O_EXCL|os.O_CREATE|os.O_WRONLY, 0600)
		if err != nil {
			t.Fatal(err)
		}
		if _, err = f.Write(data); err != nil {
			t.Fatal(err)
		}
		if err = f.Close(); err != nil {
			t.Fatal(err)
		}
	}
	core := filepath.Join(pkg, "main.go")
	source, err := os.ReadFile(core)
	if err != nil {
		t.Fatal(err)
	}
	cue := fmt.Sprintf("const site = %q", site)
	if strings.Count(string(source), cue) != 1 {
		t.Fatal("origin declaration changed")
	}
	local := strings.Replace(string(source), cue, "const site = \"http://127.0.0.1:18483\"", 1)
	write(filepath.Join(work, "entry.go"), []byte(local))
	key := fmt.Sprintf("package pkpatch\nconst trustedKey=%q\n", base64.StdEncoding.EncodeToString(pub))
	write(filepath.Join(work, "pub.go"), []byte(key))
	overlay, err := json.Marshal(map[string]any{"Replace": map[string]string{
		core: filepath.Join(work, "entry.go"),
		filepath.Clean(filepath.Join(pkg, "../../internal/pkpatch/public_key.go")): filepath.Join(work, "pub.go"),
	}})
	if err != nil {
		t.Fatal(err)
	}
	opts := filepath.Join(work, "overlay.json")
	write(opts, overlay)

	before := filepath.Join(work, "starter")
	if err = os.CopyFS(before, os.DirFS(input)); err != nil {
		t.Fatal(err)
	}
	// Use a private, lower build number for the helper in the first copy.
	// Only the helper file will differ from the real Shipping installation.
	m := pkpatch.Manifest{Platform: "linux", From: "0.0.1", To: os.Getenv("PK_LOBBY_TO")}
	if !pkpatch.Newer(m.To, m.From) {
		t.Fatal("set PK_LOBBY_TO to the shipping helper version")
	}
	probe := filepath.Join(dir, "lobby-probe")
	build := exec.Command("go", "build", "-buildvcs=false", "-trimpath", "-overlay="+opts,
		"-ldflags=-s -w -X main.version="+m.From, "-o", probe, ".")
	build.Env = append(os.Environ(), "GOOS=linux", "GOARCH=amd64", "CGO_ENABLED=0")
	if output, err := build.CombinedOutput(); err != nil {
		t.Fatalf("test helper build %v %s", err, output)
	}
	data, err := os.ReadFile(probe)
	if err != nil {
		t.Fatal(err)
	}
	if err = os.WriteFile(helper(before, "linux"), data, 0755); err != nil {
		t.Fatal(err)
	}
	out := filepath.Join(dir, "lobby.pkd")
	target := input
	if os.Getenv("PK_LOBBY_ABORT") == "1" {
		target = filepath.Join(work, "decline")
		if err := os.CopyFS(target, os.DirFS(input)); err != nil {
			t.Fatal(err)
		}
		// Stand in for a crashed game. Ensure the test has time to observe
		// the pending receipt. The real previous game must return on its own.
		if err := os.WriteFile(executable(target, "linux"), []byte("#!/bin/sh\nsleep 2\nexit 78\n"), 0755); err != nil {
			t.Fatal(err)
		}
		write(filepath.Join(dir, "rollback"), []byte("exit 78"))
	}
	manifest, _, err := pkpatch.Build(before, target, out, m)
	if err != nil {
		t.Fatal(err)
	}
	body, err := manifest.Sign(priv)
	if err != nil {
		t.Fatal(err)
	}
	if _, err = pkpatch.VerifyWith(body, "linux", m.From, pub); err != nil {
		t.Fatal(err)
	}
	if _, err = pkpatch.VerifyWith(body, "linux", m.From, pkpatch.Public()); err == nil {
		t.Fatal("test key accepted as a real update")
	}
	write(out+".json", body)
	verify := filepath.Join(work, "check")
	if err = os.Mkdir(verify, 0700); err != nil {
		t.Fatal(err)
	}
	if err = pkpatch.Restore(before, verify, out, manifest); err != nil {
		t.Fatal(err)
	}
	t.Logf("Loopback-only Linux fixture for %s, %d bytes", m.To, manifest.Bytes)
}
