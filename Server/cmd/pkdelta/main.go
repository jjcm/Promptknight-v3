// Command pkdelta runs only on the release operator's machine.
package main

import (
	"crypto/ed25519"
	"crypto/rand"
	"flag"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"time"

	"promptknight/internal/pkpatch"
)

func secret() (ed25519.PrivateKey, error) {
	path := os.Getenv("PK_RELEASE_KEY")
	if path == "" {
		home, err := os.UserHomeDir()
		if err != nil {
			return nil, err
		}
		path = filepath.Join(home, ".config", "promptknight", "release.ed25519")
	}
	info, err := os.Lstat(path)
	if err != nil {
		return nil, err
	}
	if !info.Mode().IsRegular() || info.Mode().Perm()&0077 != 0 || info.Size() != ed25519.SeedSize {
		return nil, fmt.Errorf("expected a private signing seed with 0600 permissions")
	}
	b, err := os.ReadFile(path)
	if err != nil {
		return nil, err
	}
	key := ed25519.NewKeyFromSeed(b)
	if !key.Public().(ed25519.PublicKey).Equal(pkpatch.Public()) {
		return nil, fmt.Errorf("wrong release key")
	}
	return key, nil
}
func run() error {
	var m pkpatch.Manifest
	flag.StringVar(&m.Platform, "platform", "", "mac, linux or windows")
	flag.StringVar(&m.From, "from", "", "source game version")
	flag.StringVar(&m.To, "to", "", "new game version")
	flag.BoolVar(&m.Notarized, "notarized", false, "target has a stapled Developer ID ticket")
	before := flag.String("before", "", "source application directory")
	after := flag.String("after", "", "tested target application directory")
	output := flag.String("out", "", "delta filename, also writes a .json sidecar")
	prior := flag.String("history", "", "signed adjacent release manifests for a direct update")
	test := flag.Bool("test", false, "use a disposable key to measure an unpublished delta")
	pin := flag.Bool("keycheck", false, "check the offline key against the embedded verifier")
	verify := flag.Bool("verify", false, "verify a signed update manifest from stdin using only the player public key")
	flag.Parse()
	if *verify {
		if *test || *pin || *before != "" || *after != "" || *output != "" || *prior != "" {
			return fmt.Errorf("verification cannot build or sign a patch")
		}
		body, err := io.ReadAll(io.LimitReader(os.Stdin, pkpatch.MaxIndex+1))
		if err != nil {
			return err
		}
		existing, err := pkpatch.Verify(body, m.Platform, m.From)
		if err != nil {
			return err
		}
		if existing.To != m.To || existing.Notarized != m.Notarized {
			return fmt.Errorf("unexpected update destination or notarization")
		}
		return nil
	}
	var priv ed25519.PrivateKey
	var err error
	if *test {
		_, priv, err = ed25519.GenerateKey(rand.Reader)
	} else {
		priv, err = secret()
	}
	if err != nil {
		return err
	}
	if *pin {
		return nil
	}
	if !pkpatch.Platform(m.Platform) || !pkpatch.Newer(m.To, m.From) || *before == "" || *after == "" || *output == "" {
		return fmt.Errorf("provide platform, before, after, from, to, out")
	}
	t := time.Now()
	builder := pkpatch.Build
	if *prior != "" {
		builder = pkpatch.BuildDirect
	}
	manifest, stats, err := builder(*before, *after, *output, m)
	if err != nil {
		return err
	}
	fmt.Printf("%s %s->%s file bytes %d, cached copy %d, residual %d, literal %d, compressed download %d in %v\n",
		m.Platform, m.From, m.To, manifest.Installed, stats.Copied, stats.Residual, stats.Literal, manifest.Bytes, time.Since(t).Round(time.Millisecond))
	path, err := os.MkdirTemp(filepath.Dir(*output), ".verify-*")
	if err != nil {
		return err
	}
	defer os.RemoveAll(path)
	t = time.Now()
	if err = pkpatch.Restore(*before, path, *output, manifest); err != nil {
		return err
	}
	fmt.Printf("Rebuilt and checked every file and executable bit in %v\n", time.Since(t).Round(time.Millisecond))
	if *prior != "" {
		if err = history(*prior, manifest, pkpatch.Public()); err != nil {
			return err
		}
	}
	body, err := manifest.Sign(priv)
	if err != nil {
		return err
	}
	if _, err = pkpatch.VerifyWith(body, m.Platform, m.From, priv.Public().(ed25519.PublicKey)); err != nil {
		return err
	}
	f, err := os.OpenFile(*output+".json", os.O_WRONLY|os.O_CREATE|os.O_EXCL, 0600)
	if err != nil {
		return err
	}
	if _, err = f.Write(body); err != nil {
		f.Close()
		return err
	}
	return f.Close()
}

func main() {
	if err := run(); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
