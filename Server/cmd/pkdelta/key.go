//go:build ignore

// Bootstrap the offline publisher once. This file is never built into the player.
// go run cmd/pkdelta/key.go          (or set PK_RELEASE_KEY to an offline path)
package main

import (
	"crypto/ed25519"
	"crypto/rand"
	"encoding/base64"
	"fmt"
	"os"
	"path/filepath"
)

func main() {
	name := os.Getenv("PK_RELEASE_KEY")
	if name == "" {
		home, err := os.UserHomeDir()
		if err != nil {
			panic(err)
		}
		name = filepath.Join(home, ".config", "promptknight", "release.ed25519")
	}
	if err := os.MkdirAll(filepath.Dir(name), 0700); err != nil {
		panic(err)
	}
	pub, priv, err := ed25519.GenerateKey(rand.Reader)
	if err != nil {
		panic(err)
	}
	f, err := os.OpenFile(name, os.O_WRONLY|os.O_CREATE|os.O_EXCL, 0600)
	if err != nil {
		panic(err)
	}
	if _, err = f.Write(priv.Seed()); err != nil {
		panic(err)
	}
	if err = f.Sync(); err != nil {
		panic(err)
	}
	if err = f.Close(); err != nil {
		panic(err)
	}
	fmt.Printf("// Public release verification key. Never ship or commit the signing seed.\npackage pkpatch\n\nconst trustedKey = %q\n", base64.StdEncoding.EncodeToString(pub))
}
