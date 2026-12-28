package main

import (
	"errors"
	"os/exec"
	"strings"

	"golang.org/x/sys/unix"
	"promptknight/internal/pkpatch"
)

func exchange(a, b string) error { return unix.RenamexNp(a, b, unix.RENAME_SWAP) }

func platformCheck(before, next string, m pkpatch.Manifest) error {
	if strings.Contains(before, "/AppTranslocation/") {
		return errors.New("move PromptKnight to Applications before updating")
	}
	if err := exec.Command("/usr/bin/codesign", "--verify", "--deep", "--strict", next).Run(); err != nil {
		return errors.New("macOS application signature check failed")
	}
	// Preserve the Developer ID distribution lane. An ad-hoc target can
	// upgrade to a notarized build, never the reverse.
	assess := func(app string) bool {
		return exec.Command("/usr/sbin/spctl", "--assess", "--type", "execute", app).Run() == nil
	}
	if m.Notarized && !assess(next) || !m.Notarized && assess(before) {
		return errors.New("macOS distribution check failed")
	}
	return nil
}
