package main

import (
	"bytes"
	"context"
	"crypto/ed25519"
	"fmt"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"testing"

	"promptknight/internal/pkpatch"
)

// A live 0.7.0 client can be halfway through its 0.7.1 download at the
// instant 0.7.2 becomes public. Both the old and the new hash must work.
func TestDirectDelivery(t *testing.T) {
	for _, platform := range []string{"linux", "mac"} {
		t.Run(platform, func(t *testing.T) {
			a := testServer(t)
			pub, secret, _ := ed25519.GenerateKey(nil)
			mux := http.NewServeMux()
			a.updates(mux, pub)
			remote := httptest.NewServer(mux)
			defer remote.Close()
			write := func(path string, raw []byte) {
				if err := os.WriteFile(path, raw, 0600); err != nil {
					t.Fatal(err)
				}
			}
			version := func(i int) string { return fmt.Sprintf("0.7.%d", i) }
			trees := make([]string, pkpatch.MaxSteps+2)
			for i := range trees {
				trees[i] = t.TempDir()
			}
			for i, name := range trees {
				content := bytes.Repeat([]byte("old game and assets"), 4096)
				content[len(content)/2] += byte(i * i)
				write(filepath.Join(name, "game"), content)
			}
			place := func(m pkpatch.Manifest, bytes []byte) string {
				name := "delta-" + platform + "-" + m.From + ".json"
				if m.From == "0.7.0" && m.To != "0.7.1" {
					name = "direct-" + platform + "-" + m.From + "-to-" + m.To + ".json"
				}
				path := filepath.Join(a.cfg.State, name)
				write(path, bytes)
				return path
			}
			save := func(m pkpatch.Manifest) string {
				raw, err := m.Sign(secret)
				if err != nil {
					t.Fatal(err)
				}
				return place(m, raw)
			}
			contents := map[string][]byte{}
			add := func(i, j int) pkpatch.Manifest {
				patch := filepath.Join(t.TempDir(), "update")
				m, _, err := pkpatch.Build(trees[i], trees[j], patch, pkpatch.Manifest{Platform: platform, From: version(i), To: version(j), Notarized: platform == "mac"})
				if err != nil {
					t.Fatal(err)
				}
				data, e := os.ReadFile(patch)
				if e != nil {
					t.Fatal(e)
				}
				contents[m.SHA] = data
				a.files.Store("/release/"+m.SHA+".pkd", data)
				save(m)
				return m
			}
			one, two, three := add(0, 1), add(1, 2), add(2, 3)
			direct, all := add(0, 2), add(0, 3)
			name := "release-linux.json"
			if platform == "mac" {
				name = "release.json"
			}
			point := func(v int) {
				write(filepath.Join(a.cfg.State, name), encode(release{version(v), digest([]byte("zip")), 43210, platform == "mac"}))
			}
			c := pkpatch.Client{Platform: platform, From: one.From, Origin: remote.URL, Cache: t.TempDir(), Web: remote.Client(), Key: pub}
			step := func(want pkpatch.Manifest) {
				t.Helper()
				got, err := c.Stage(context.Background())
				if err != nil || got != want {
					t.Fatalf("got %q, want %q, err %v", got.To, want.To, err)
				}
				if got.To != "" {
					staged, err := c.Ready()
					if err != nil || staged != got {
						t.Fatalf("wrong cached step %q (%v)", staged.To, err)
					}
					if err = pkpatch.Restore(trees[0], t.TempDir(), c.Delta(got), got); err != nil {
						t.Fatal(err)
					}
				}
			}
			object := func(m pkpatch.Manifest, status int) {
				t.Helper()
				rsp := httptest.NewRecorder()
				mux.ServeHTTP(rsp, httptest.NewRequest("GET", "/v1/updates/"+platform+"/0.7.0/"+m.SHA, nil))
				if rsp.Code != status || (status == 200 && !bytes.Equal(rsp.Body.Bytes(), contents[m.SHA])) {
					t.Fatalf("object %s returned %d (wanted %d)", m.To, rsp.Code, status)
				}
			}
			point(0)
			step(pkpatch.Manifest{})
			point(1)
			step(one)
			object(direct, 404)
			point(2)
			object(one, 200)
			object(all, 404)
			// The ready download behind an already-visible restart button
			// stays usable until the player explicitly checks again.
			if old, err := c.Ready(); err != nil || old != one {
				t.Errorf("old ready step lost: %v", err)
			}
			write(c.Delta(direct)+".part", contents[direct.SHA][:7])
			step(direct)
			place(direct, []byte("{}"))
			step(one)
			bad := direct
			bad.Base = digest([]byte("other base"))
			save(bad)
			step(one)
			bad = direct
			bad.Target = digest([]byte("other result"))
			save(bad)
			step(one)
			bad = direct
			bad.Bytes = one.Bytes + two.Bytes
			save(bad)
			step(one)
			bad = direct
			bad.Installed++
			save(bad)
			step(one)
			if platform == "mac" {
				bad = direct
				bad.Notarized = false
				save(bad)
				step(one)
			}
			save(direct)
			bad = two
			bad.Base = digest([]byte("stale middle"))
			save(bad)
			step(one)
			object(direct, 404)
			save(two)
			point(3)
			step(all)
			object(direct, 200)
			object(one, 200)
			if three.SHA == all.SHA {
				// Identical patch bytes can be shared by independent source
				// versions. Only their signed envelopes specify the base.
				object(three, 200)
			} else {
				object(three, 404)
			}
			place(all, []byte("not signed"))
			object(three, 404)
			step(direct)
			// Old clients need one verified update past the fourth release.
			// Check the entire supported history and the first release beyond
			// the bound. The server can still offer a shorter, valid prefix.
			var last pkpatch.Manifest
			for next := 4; next < len(trees); next++ {
				add(next-1, next)
				candidate := add(0, next)
				point(next)
				if next <= pkpatch.MaxSteps {
					last = candidate
				} else {
					object(candidate, http.StatusNotFound)
				}
				step(last)
				object(direct, http.StatusOK)
			}
			place(two, nil)
			step(one)
			object(last, http.StatusNotFound)
		})
	}
}
