package main

import (
	"golang.org/x/sys/unix"
	"promptknight/internal/pkpatch"
)

func exchange(a, b string) error {
	return unix.Renameat2(unix.AT_FDCWD, a, unix.AT_FDCWD, b, unix.RENAME_EXCHANGE)
}
func platformCheck(before, next string, m pkpatch.Manifest) error { return nil }
