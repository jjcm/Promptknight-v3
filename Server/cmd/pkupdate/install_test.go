package main

import (
	"crypto/ed25519"
	"errors"
	"os"
	"path/filepath"
	"testing"

	"promptknight/internal/pkpatch"
)

func TestSwapAndRollback(t *testing.T) {
	for _, osName := range []string{"linux", "mac", "windows"} {
		for _, scenario := range []string{"success", "failed-launch", "wrote-data", "blocked", "modified", "tampered-game", "invalid", "bad-base", "cancelled"} {
			t.Run(osName+"/"+scenario, func(t *testing.T) {
				var x install
				base := t.TempDir()
				x.root = filepath.Join(base, "My game.app")
				x.Cache = t.TempDir()
				target := filepath.Join(base, "next")
				x.Platform = osName
				x.From = "0.7.0"
				for _, path := range []string{x.root, target} {
					for _, item := range []string{executable(path, x.Platform), helper(path, x.Platform)} {
						if err := os.MkdirAll(filepath.Dir(item), 0755); err != nil {
							t.Fatal(err)
						}
						if err := os.WriteFile(item, []byte(item), 0755); err != nil {
							t.Fatal(err)
						}
					}
				}
				p := filepath.Join(x.Cache, "raw")
				m, _, err := pkpatch.Build(x.root, target, p, pkpatch.Manifest{From: x.From, To: "0.7.1", Platform: x.Platform})
				if err != nil {
					t.Fatal(err)
				}
				if err = os.Rename(p, x.Delta(m)); err != nil {
					t.Fatal(err)
				}
				pub, priv, _ := ed25519.GenerateKey(nil)
				x.Key = pub
				data, _ := m.Sign(priv)
				if scenario == "invalid" {
					data[33]++
				}
				if err := pkpatch.Save(filepath.Join(x.Cache, "ready.json"), data); err != nil {
					t.Fatal(err)
				}
				broken := errors.New("simulated failure")
				x.validate = func(a, b string, m pkpatch.Manifest) error {
					if scenario == "blocked" {
						return broken
					}
					if scenario == "tampered-game" {
						if err := os.WriteFile(executable(b, x.Platform), []byte("replaced"), 0755); err != nil {
							t.Fatal(err)
						}
					}
					if scenario == "modified" {
						os.WriteFile(helper(b, x.Platform), []byte("replaced"), 0755)
					}
					return nil
				}
				x.wait = func() error {
					if scenario == "cancelled" {
						return broken
					}
					return nil
				}
				started := false
				x.start = func(m pkpatch.Manifest) error {
					started = true
					if err := pkpatch.CheckTree(x.root, m.Target); err != nil {
						t.Fatal("wrong tree on launch")
					}
					if scenario == "wrote-data" {
						if err := os.WriteFile(filepath.Join(x.root, "personal-data"), []byte("new save"), 0600); err != nil {
							t.Fatal(err)
						}
						return broken
					}
					if scenario == "failed-launch" {
						return broken
					}
					return nil
				}
				if scenario == "bad-base" {
					if err = os.WriteFile(filepath.Join(x.root, "personal-data"), []byte("test"), 0600); err != nil {
						t.Fatal(err)
					}
				}
				err = x.apply()
				if scenario == "success" {
					if err != nil || !started {
						t.Fatal(err)
					}
					if err = pkpatch.CheckTree(x.root, m.Target); err != nil {
						t.Fatal(err)
					}
				} else {
					launched := scenario == "failed-launch" || scenario == "wrote-data"
					if err == nil || started != launched {
						t.Fatal("incorrect failed update", err, started)
					}
					if launched {
						if !x.RolledBack(m) {
							t.Fatal("missing rollback marker")
						}
						for _, f := range []string{x.Delta(m), filepath.Join(x.Cache, "ready.json")} {
							if _, err := os.Lstat(f); !os.IsNotExist(err) {
								t.Fatal("failed update still staged")
							}
						}
						kept, _ := filepath.Glob(filepath.Join(base, ".PromptKnight-*"))
						if scenario == "failed-launch" && len(kept) != 0 {
							t.Fatal("unchanged failed tree left behind")
						}
						if scenario == "wrote-data" {
							if len(kept) != 1 {
								t.Fatal("missing saved directory")
							}
							b, err := os.ReadFile(filepath.Join(kept[0], "personal-data"))
							if err != nil || string(b) != "new save" {
								t.Fatal("new player data lost during restore")
							}
						}
					}
					if scenario == "bad-base" {
						if b, err := os.ReadFile(filepath.Join(x.root, "personal-data")); err != nil || string(b) != "test" {
							t.Fatal("extra data lost")
						}
					} else if err = pkpatch.CheckTree(x.root, m.Base); err != nil {
						t.Fatal("lost working game", err)
					}
				}
			})
		}
	}
}

func TestConfirm(t *testing.T) {
	var x install
	x.Cache = t.TempDir()
	x.From = "1.0.1"
	key := "aaaabbbbccccddddaaaabbbbccccdddd"
	if x.confirm(key) == nil || x.confirm("../"+key) == nil {
		t.Fatal("missing receipt accepted")
	}
	pkpatch.Save(x.receipt(key), []byte("waiting:1.0.1"))
	if err := x.confirm(key); err != nil {
		t.Fatal(err)
	}
	if x.confirm(key) == nil {
		t.Fatal("acknowledgement replay")
	}
}
