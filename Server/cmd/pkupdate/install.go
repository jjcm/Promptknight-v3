package main

import (
	"crypto/rand"
	"encoding/hex"
	"errors"
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"
	"time"

	"promptknight/internal/pkpatch"
)

type install struct {
	root string
	pkpatch.Client
	validate func(string, string, pkpatch.Manifest) error
	wait     func() error
	start    func(pkpatch.Manifest) error
	display  []string
}

func executable(root, platform string) string {
	if platform == "windows" {
		return filepath.Join(root, "PromptsNight", "Binaries", "Win64", "PromptsNight-Win64-Shipping.exe")
	}
	if platform == "mac" {
		return filepath.Join(root, "Contents", "MacOS", "PromptsNight-Mac-Shipping")
	}
	return filepath.Join(root, "PromptsNight", "Binaries", "Linux", "PromptsNight-Linux-Shipping")
}
func helper(root, platform string) string {
	if platform == "windows" {
		return filepath.Join(filepath.Dir(root), "PromptKnight.exe")
	}
	if platform == "mac" {
		return filepath.Join(root, "Contents", "Helpers", "PromptKnightUpdate")
	}
	return filepath.Join(root, "PromptKnightUpdate")
}
func runnable(path string) bool {
	f, err := os.Lstat(path)
	return err == nil && f.Mode().IsRegular() && (runtime.GOOS == "windows" || f.Mode().Perm()&0100 != 0)
}

func (x install) receipt(token string) string { return filepath.Join(x.Cache, "reached-"+token) }
func (x install) confirm(token string) error {
	if b, err := hex.DecodeString(token); err != nil || len(b) != 16 {
		return pkpatch.ErrData
	}
	marker := x.receipt(token)
	raw, err := pkpatch.ReadRegular(marker, 1024)
	if err != nil || string(raw) != "waiting:"+x.From {
		return pkpatch.ErrData
	}
	return pkpatch.Save(marker, []byte("ok:"+x.From))
}
func (x install) gameCommand(token string) *exec.Cmd {
	exe := executable(x.root, x.Platform)
	args := []string{}
	if x.Platform == "linux" {
		args = append(args, "PromptsNight")
	}
	args = append(args, x.display...)
	if token != "" {
		args = append(args, "-NightUpdateReceipt="+token)
	}
	cmd := exec.Command(exe, args...)
	cmd.Dir = filepath.Dir(exe)
	return cmd
}
func (x install) game(token string) (*exec.Cmd, error) {
	cmd := x.gameCommand(token)
	return cmd, cmd.Start()
}
func (x install) launch(m pkpatch.Manifest) error {
	return x.launchWith(m, x.game)
}
func (x install) launchWith(m pkpatch.Manifest, run func(string) (*exec.Cmd, error)) error {
	var nonce [16]byte
	if _, err := rand.Read(nonce[:]); err != nil {
		return err
	}
	token := hex.EncodeToString(nonce[:])
	marker := x.receipt(token)
	if err := pkpatch.Save(marker, []byte("waiting:"+m.To)); err != nil {
		return err
	}
	defer os.Remove(marker)
	cmd, err := run(token)
	if err != nil {
		return err
	}
	exit := make(chan struct{})
	go func() { _ = cmd.Wait(); close(exit) }()
	// Keep the known-good tree until the new build reports its first
	// lobby frame. Never replace files out from under a live player.
	reached := func() bool {
		data, e := pkpatch.ReadRegular(marker, 1024)
		return e == nil && string(data) == "ok:"+m.To
	}
	for {
		select {
		case <-exit:
			if reached() {
				return nil
			}
			return errors.New("new game exited before reaching the lobby")
		case <-time.After(400 * time.Millisecond):
			if reached() {
				return nil
			}
		}
	}
}

func (x install) apply() error {
	m, err := x.Ready()
	if err != nil {
		return err
	}
	if strings.Contains(x.root, "/AppTranslocation/") {
		return errors.New("game is mounted read-only")
	}
	parent := filepath.Dir(x.root)
	pattern := ".PromptKnight-" + x.From + "-*"
	if x.Platform == "mac" {
		pattern += ".app"
	}
	stage, err := os.MkdirTemp(parent, pattern)
	if err != nil {
		return err
	}
	exchanged := false
	defer func() {
		// Only remove an uninstalled temporary tree we made ourselves.
		if !exchanged {
			_ = os.RemoveAll(stage)
		}
	}()
	if x.Report != nil {
		x.Report("prepare", m, m.Bytes)
	}
	if err = pkpatch.Restore(x.root, stage, x.Delta(m), m); err != nil {
		return err
	}
	if !runnable(executable(stage, x.Platform)) || !runnable(helper(stage, x.Platform)) {
		return pkpatch.ErrData
	}
	// The running Windows launcher cannot be swapped. It is the only
	// executable outside the signed payload, so check it separately.
	var launcherHash string
	if x.Platform == "windows" {
		launcherHash, _, err = pkpatch.FileDigest(helper(x.root, x.Platform))
		if err != nil {
			return err
		}
	}
	if err = x.validate(x.root, stage, m); err != nil {
		return err
	}
	if x.wait != nil {
		if err = x.wait(); err != nil {
			return err
		}
	}
	// Both payloads might have changed while the game was closing.
	if err = pkpatch.CheckTree(x.root, m.Base); err != nil {
		return err
	}
	if err = pkpatch.CheckTree(stage, m.Target); err != nil {
		return err
	}
	if x.Platform == "windows" {
		if h, _, e := pkpatch.FileDigest(helper(x.root, x.Platform)); e != nil || h != launcherHash {
			return pkpatch.ErrBase
		}
	}
	if err = exchange(x.root, stage); err != nil {
		return err
	}
	exchanged = true
	if err = x.start(m); err != nil {
		if verify := pkpatch.CheckTree(stage, m.Base); verify != nil {
			return fmt.Errorf("backup changed: %w", verify)
		}
		if rollback := exchange(x.root, stage); rollback != nil {
			return fmt.Errorf("restore backup %s: %w", stage, rollback)
		}
		// Keep the failure marker and avoid leaving an entire second game
		// behind. Preserve anything the failed process wrote in its folder.
		if mark := pkpatch.Save(filepath.Join(x.Cache, "failed-"+m.SHA), []byte(m.To)); mark == nil {
			_ = os.Remove(filepath.Join(x.Cache, "ready.json"))
			_ = os.Remove(x.Delta(m))
		}
		if pkpatch.CheckTree(stage, m.Target) == nil {
			_ = os.RemoveAll(stage)
		}
		return fmt.Errorf("previous game restored: %w", err)
	}
	// Failed deletions cost disk space only. A running game was confirmed
	// by its own helper, and this is the previous validated game tree.
	if pkpatch.CheckTree(stage, m.Base) == nil {
		_ = os.RemoveAll(stage)
	}
	_ = os.Remove(x.Delta(m))
	_ = os.Remove(filepath.Join(x.Cache, "ready.json"))
	return nil
}
