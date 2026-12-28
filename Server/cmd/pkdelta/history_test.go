package main

import (
	"crypto/ed25519"
	"encoding/json"
	"os"
	"path/filepath"
	"strings"
	"testing"

	"promptknight/internal/pkpatch"
)

func TestDirectReceipt(t *testing.T) {
	pub, priv, _ := ed25519.GenerateKey(nil)
	file := filepath.Join(t.TempDir(), "route.json")
	hash := func(s string) string { return strings.Repeat(s, 64) }
	a := pkpatch.Manifest{Format: "PromptKnight/delta-1", Platform: "mac", From: "0.7.0", To: "0.7.1", Base: hash("1"), Target: hash("2"), SHA: hash("3"), Bytes: 10, Installed: 100}
	b := a
	b.From, b.To, b.Base, b.Target, b.Bytes, b.Installed = b.To, "0.7.2", b.Target, hash("4"), 20, 110
	direct := b
	direct.From, direct.Base, direct.Bytes = a.From, a.Base, 26
	write := func(m []pkpatch.Manifest, other bool) {
		var receipts []json.RawMessage
		for i, x := range m {
			key := priv
			if i > 0 && other {
				_, key, _ = ed25519.GenerateKey(nil)
			}
			raw, err := x.Sign(key)
			if err != nil {
				t.Fatal(err)
			}
			receipts = append(receipts, raw)
		}
		data, err := json.Marshal(receipts)
		if err != nil {
			t.Fatal(err)
		}
		if err = os.WriteFile(file, data, 0600); err != nil {
			t.Fatal(err)
		}
	}
	write([]pkpatch.Manifest{a, b}, false)
	if err := history(file, direct, pub); err != nil {
		t.Fatal(err)
	}
	for _, breakIt := range []func(*pkpatch.Manifest){
		func(m *pkpatch.Manifest) { m.Bytes = 30 },
		func(m *pkpatch.Manifest) { m.Installed-- },
		func(m *pkpatch.Manifest) { m.Platform = "linux" },
		func(m *pkpatch.Manifest) { m.Notarized = true },
		func(m *pkpatch.Manifest) { m.Base = hash("5") },
		func(m *pkpatch.Manifest) { m.Target = hash("6") },
		func(m *pkpatch.Manifest) { m.To = "0.7.3" },
	} {
		bad := direct
		breakIt(&bad)
		if history(file, bad, pub) == nil {
			t.Fatal("accepted inconsistent direct update", bad)
		}
	}
	for _, route := range [][]pkpatch.Manifest{{a}, {a, b}, {b, a}, {a, b, a, b, a}} {
		write(route, len(route) == 2 && route[0] == a)
		if history(file, direct, pub) == nil {
			t.Fatal("accepted incomplete or unrelated receipts")
		}
	}
	a.Notarized = true
	write([]pkpatch.Manifest{a, b}, false)
	if history(file, direct, pub) == nil {
		t.Fatal("notarization downgrade")
	}
}
