package main

import (
	"bytes"
	"errors"
	"io"
	"os"
	"path/filepath"
	"runtime"
	"testing"

	"promptknight/internal/pkpatch"
)

// Exercise the exact signed download before release. Restore real files,
// validate the new platform signature, fail the launch, then require the
// complete old installation to survive. Only a temporary copy is swapped.
func TestStagedRollback(t *testing.T) {
	file := os.Getenv("PK_TEST_DELTA")
	if file == "" {
		t.Skip("requires signed download and original installation")
	}
	old := os.Getenv("PK_TEST_BEFORE")
	if !filepath.IsAbs(old) || !filepath.IsAbs(file) {
		t.Fatal("use absolute installation and patch paths")
	}
	var x install
	x.Cache = t.TempDir()
	x.Platform = "linux"
	name := "PromptKnight"
	if runtime.GOOS == "darwin" {
		x.Platform = "mac"
		name += ".app"
	}
	if runtime.GOOS == "windows" {
		x.Platform = "windows"
		name = "Game"
	}
	x.root = filepath.Join(t.TempDir(), name)
	x.Key = pkpatch.Public()
	x.From = os.Getenv("PK_TEST_FROM")
	raw, err := pkpatch.ReadRegular(file+".json", pkpatch.MaxIndex)
	if err != nil {
		t.Fatal(err)
	}
	m, err := pkpatch.VerifyWith(raw, x.Platform, x.From, x.Key)
	if err != nil {
		t.Fatal(err)
	}
	if err = m.Check(file); err != nil {
		t.Fatal(err)
	}
	if err = pkpatch.CheckTree(old, m.Base); err != nil {
		t.Fatal(err)
	}
	if x.Platform == "windows" {
		// The immutable launcher is a sibling of the payload. Include it
		// in the temporary install and require it to survive both swaps.
		launcher, e := pkpatch.ReadRegular(helper(old, x.Platform), 64<<20)
		if e != nil {
			t.Fatal(e)
		}
		launcherCopy := helper(x.root, x.Platform)
		if e = os.WriteFile(launcherCopy, launcher, 0755); e != nil {
			t.Fatal(e)
		}
		defer func() {
			data, e := os.ReadFile(launcherCopy)
			if e != nil || !bytes.Equal(launcher, data) {
				t.Error("Windows launcher changed during rollback")
			}
		}()
	}
	if err = os.CopyFS(x.root, os.DirFS(old)); err != nil {
		t.Fatal(err)
	}
	// Use a separate cache object. No hard links to release assets.
	input, err := os.Open(file)
	if err != nil {
		t.Fatal(err)
	}
	defer input.Close()
	output, err := os.OpenFile(x.Delta(m), os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	if err != nil {
		t.Fatal(err)
	}
	_, copyErr := io.CopyN(output, input, m.Bytes)
	if err = errors.Join(copyErr, output.Close()); err != nil {
		t.Fatal(err)
	}
	if err = pkpatch.Save(filepath.Join(x.Cache, "ready.json"), raw); err != nil {
		t.Fatal(err)
	}
	failed := errors.New("simulated startup failure after swap")
	x.validate = platformCheck
	x.start = func(m pkpatch.Manifest) error {
		if err := pkpatch.CheckTree(x.root, m.Target); err != nil {
			return err
		}
		return failed
	}
	if err = x.apply(); !errors.Is(err, failed) || !x.RolledBack(m) {
		t.Fatal("missing expected rollback", err)
	}
	if err = pkpatch.CheckTree(x.root, m.Base); err != nil {
		t.Fatal(err)
	}
	if err = pkpatch.CheckTree(old, m.Base); err != nil {
		t.Fatal(err)
	}
	if _, err = x.Ready(); err == nil {
		t.Fatal("failed candidate is still being offered")
	}
	t.Logf("%s %s → %s restored %s after simulated launch failure (%d bytes)", m.Platform, m.From, m.To, m.From, m.Bytes)
}
