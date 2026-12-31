package pkpatch

import (
	"bytes"
	"context"
	"crypto/ed25519"
	"crypto/rand"
	"encoding/json"
	"fmt"
	randv2 "math/rand/v2"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func put(t *testing.T, path string, b []byte) {
	t.Helper()
	if err := os.MkdirAll(filepath.Dir(path), 0755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(path, b, 0755); err != nil {
		t.Fatal(err)
	}
}
func fixture(t *testing.T) (string, string, string, Manifest) {
	t.Helper()
	a, b := t.TempDir(), t.TempDir()
	raw := make([]byte, 1<<20)
	var seed [32]byte
	randv2.NewChaCha8(seed).Read(raw)
	put(t, a+"/Data.pak", raw)
	next := bytes.Clone(raw)
	for i := 0; i < 26000; i += 24 {
		next[i]++
	}
	next = append(append(append([]byte("unusual alignment"), next[38016:]...), next[:32768]...), []byte("more")...)
	put(t, b+"/Data.pak", next)
	for i := 0; i < 129; i++ {
		idx := fmt.Sprintf("/Contents/Resources/piece%d", i)
		put(t, a+idx, raw[:i])
		put(t, b+idx, raw[:i/2])
	}
	put(t, a+"/retired", raw[:147])
	put(t, b+"/new", raw[:5652])
	put(t, a+"/same", raw[:7021])
	put(t, b+"/same", raw[:7021])
	if err := os.Chmod(b+"/same", 0644); err != nil {
		t.Fatal(err)
	}
	p := t.TempDir() + "/delta"
	m, s, err := Build(a, b, p, Manifest{Platform: "mac", From: "0.7.1", To: "0.8.0"})
	if err != nil {
		t.Fatal(err)
	}
	if s.Copied < 930000 || s.Residual == 0 || s.Literal == 0 || m.Bytes > 96000 {
		t.Fatalf("ineffective binary diff %+v (%d)", s, m.Bytes)
	}
	return a, b, p, m
}
func TestDirectPatchUsesExistingRestoreFormat(t *testing.T) {
	a, b, _, original := fixture(t)
	path := t.TempDir() + "/direct"
	direct, _, err := BuildDirect(a, b, path, Manifest{Platform: original.Platform, From: original.From, To: original.To})
	if err != nil {
		t.Fatal(err)
	}
	if direct.Base != original.Base || direct.Target != original.Target || direct.Installed != original.Installed {
		t.Fatal("Direct patch changed the installation identity")
	}
	dest := t.TempDir()
	if err := Restore(a, dest, path, direct); err != nil {
		t.Fatal(err)
	}
	if err := CheckTree(dest, original.Target); err != nil {
		t.Fatal(err)
	}
}

func TestRestore(t *testing.T) {
	a, b, p, m := fixture(t)
	dest := t.TempDir()
	if err := Restore(a, dest, p, m); err != nil {
		t.Fatal(err)
	}
	if err := CheckTree(b, m.Target); err != nil {
		t.Fatal(err)
	}
	if err := Restore(a, dest, p, m); err == nil {
		t.Fatal("overwrote an occupied tree")
	}
	raw, _ := os.ReadFile(p)
	for _, n := range []int{len(raw) / 2, len(raw) - 1} {
		bad := t.TempDir() + "/bad"
		put(t, bad, raw[:n])
		short := m
		short.SHA, short.Bytes, _ = FileDigest(bad)
		if Restore(a, t.TempDir(), bad, short) == nil {
			t.Fatal("accepted incomplete payload")
		}
	}
	if err := os.Symlink(b, a+"/link"); err != nil {
		t.Fatal(err)
	}
	if Restore(a, t.TempDir(), p, m) == nil {
		t.Fatal("accepted a symlink")
	}
	os.Remove(a + "/link")
	put(t, a+"/Data.pak", []byte("modified"))
	if Restore(a, t.TempDir(), p, m) == nil {
		t.Fatal("accepted a modified installation")
	}
}
func TestManifest(t *testing.T) {
	_, _, _, m := fixture(t)
	pub, priv, _ := ed25519.GenerateKey(rand.Reader)
	data, err := m.Sign(priv)
	if err != nil {
		t.Fatal(err)
	}
	if _, err := VerifyWith(data, m.Platform, m.From, pub); err != nil {
		t.Fatal(err)
	}
	var envelope Signed
	json.Unmarshal(data, &envelope)
	envelope.Release.To = "99.0.0"
	bad, _ := json.Marshal(envelope)
	if _, err = VerifyWith(bad, m.Platform, m.From, pub); err == nil {
		t.Fatal("accepted unsigned target")
	}
	if _, err = VerifyWith(data, "linux", m.From, pub); err == nil {
		t.Fatal("wrong platform")
	}
	if _, err = VerifyWith(data, m.Platform, "0.6.1", pub); err == nil {
		t.Fatal("wrong base version")
	}
	if _, err = Verify(data, m.Platform, m.From); err == nil {
		t.Fatal("development signer accepted on release channel")
	}
	m.To = "0.7.0"
	if _, err = m.Sign(priv); err == nil {
		t.Fatal("downgrade")
	}
	for _, bad := range []string{"", ".", "..", "../a", "/bin/sh", "X/../B", "a//b", "a\\b", "x:\\test", "Saved/user.cfg", "x/.env", "x/hidden\x00"} {
		if clean(bad) {
			t.Errorf("allowed %q", bad)
		}
	}
	if !Newer("0.10.1", "0.9.4") || Newer("0.9.4", "0.10.0") || Version("1.002.3") {
		t.Fatal("bad semver order")
	}
}
func TestResume(t *testing.T) {
	_, _, p, m := fixture(t)
	pub, priv, _ := ed25519.GenerateKey(rand.Reader)
	raw, _ := os.ReadFile(p)
	index, _ := m.Sign(priv)
	for _, scenario := range []string{"range", "restart", "damaged", "misaligned", "interrupted", "no-update", "bad-index", "rollback"} {
		t.Run(scenario, func(t *testing.T) {
			cache := t.TempDir()
			const split = 173
			server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
				if !strings.HasSuffix(r.URL.Path, m.SHA) {
					if scenario == "no-update" {
						w.WriteHeader(204)
						return
					}
					if scenario == "bad-index" {
						w.Write(index[1:])
						return
					}
					w.Write(index)
					return
				}
				if scenario == "bad-index" || scenario == "no-update" {
					t.Error("unexpected download")
				}
				if r.Header.Get("Range") != "bytes=173-" || r.Header.Get("If-Range") != "\""+m.SHA+"\"" {
					t.Error("missing resume headers")
				}
				if scenario == "restart" {
					w.Write(raw)
					return
				}
				start := split
				if scenario == "misaligned" {
					start++
				}
				w.Header().Set("Content-Range", fmt.Sprintf("bytes %d-%d/%d", start, len(raw)-1, len(raw)))
				w.Header().Set("Content-Length", fmt.Sprint(len(raw)-start))
				w.WriteHeader(206)
				if scenario == "interrupted" {
					w.Write(raw[start : start+151])
					return
				}
				w.Write(raw[start:])
			}))
			defer server.Close()
			c := Client{Origin: server.URL, Platform: m.Platform, From: m.From, Key: pub, Cache: cache, Web: server.Client()}
			part := c.Delta(m) + ".part"
			prefix := bytes.Clone(raw[:split])
			if scenario == "damaged" {
				prefix[1]++
			}
			if err := os.WriteFile(part, prefix, 0600); err != nil {
				t.Fatal(err)
			}
			if scenario == "rollback" {
				put(t, filepath.Join(cache, "failed-"+m.SHA), []byte(m.To))
				put(t, filepath.Join(cache, "ready.json"), index)
				if _, e := c.Ready(); e != ErrRollback {
					t.Fatal("stale ready accepted", e)
				}
			}
			got, e := c.Stage(context.Background())
			switch scenario {
			case "range", "restart":
				if e != nil || got != m {
					t.Fatal(e, got)
				}
				if _, err := c.Ready(); err != nil {
					t.Fatal(err)
				}
			case "rollback":
				if got != m || e != ErrRollback {
					t.Fatal("failed patch offered again", got, e)
				}
				b, err := os.ReadFile(part)
				if err != nil || !bytes.Equal(prefix, b) {
					t.Fatal("another download started")
				}
			case "no-update":
				if e != nil || got.To != "" {
					t.Fatal("wanted clean no-op")
				}
			default:
				if e == nil {
					t.Fatal("needed rejection")
				}
				if _, e = c.Ready(); e == nil {
					t.Fatal("corrupt patch exposed")
				}
				if scenario == "damaged" {
					if _, err := os.Stat(part); !os.IsNotExist(err) {
						t.Fatal("corrupt prefix left behind")
					}
				}
			}
		})
	}
}
