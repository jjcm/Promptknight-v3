package main

import (
	"debug/pe"
	"errors"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"time"

	"golang.org/x/sys/windows"
	"promptknight/internal/pkpatch"
)

// Double-clicking the launcher starts Epic's prerequisite checker. Only the
// game's private updater calls use -pk-update. The launcher is deliberately
// outside Game; Windows locks the running image until the process exits.
func entry() error {
	update := len(os.Args) > 1 && os.Args[1] == "-pk-update"
	if err := windowsEntry(update); err != nil {
		if !update {
			title, _ := windows.UTF16PtrFromString("PromptKnight")
			text, _ := windows.UTF16PtrFromString("Couldn’t open the game. Extract the entire ZIP into a writable folder and keep PromptKnight.exe next to the Game folder.")
			_, _ = windows.MessageBox(0, text, title, windows.MB_OK|windows.MB_ICONERROR)
		}
		return err
	}
	return nil
}

// Wine can return ERROR_PATH_NOT_FOUND for EvalSymlinks on a mounted
// directory. Validate every component of the actual GetModuleFileName path
// and refuse junctions and symbolic links before modifying an installation.
func launcherPath(path string) (string, error) {
	if !filepath.IsAbs(path) {
		return "", pkpatch.ErrBase
	}
	path = filepath.Clean(path)
	for item := path; item != filepath.Dir(item); item = filepath.Dir(item) {
		name, err := windows.UTF16PtrFromString(item)
		if err != nil {
			return "", err
		}
		attrs, err := windows.GetFileAttributes(name)
		if err != nil {
			return "", err
		}
		if attrs&windows.FILE_ATTRIBUTE_REPARSE_POINT != 0 {
			return "", pkpatch.ErrBase
		}
	}
	return path, nil
}

func windowsEntry(update bool) error {
	self, err := os.Executable()
	if err != nil {
		return err
	}
	parent := filepath.Dir(self)
	if err = os.Chdir(parent); err != nil {
		return err
	}
	root := filepath.Join(parent, "Game")
	if !update {
		if err = recoverMissing(root); err != nil {
			return err
		}
		if _, err = payloadVersion(root); err != nil {
			return err
		}
		cmd := exec.Command(filepath.Join(root, "PromptsNight.exe"), os.Args[1:]...)
		cmd.Dir = root
		return cmd.Start()
	}
	version, err = payloadVersion(root)
	if err != nil {
		return err
	}
	os.Args = append(os.Args[:1], os.Args[2:]...)
	return run()
}

func payloadVersion(root string) (string, error) {
	info, err := os.Lstat(root)
	if err != nil || !info.IsDir() || info.Mode()&os.ModeSymlink != 0 {
		return "", pkpatch.ErrBase
	}
	raw, err := pkpatch.ReadRegular(filepath.Join(root, "Version.txt"), 64)
	v := strings.TrimSpace(string(raw))
	if err != nil || !pkpatch.Version(v) {
		return "", pkpatch.ErrBase
	}
	for _, path := range []string{filepath.Join(root, "PromptsNight.exe"), executable(root, "windows")} {
		if !runnable(path) {
			return "", pkpatch.ErrBase
		}
		binary, e := pe.Open(path)
		if e != nil {
			return "", e
		}
		valid := binary.Machine == pe.IMAGE_FILE_MACHINE_AMD64 && binary.Characteristics&pe.IMAGE_FILE_DLL == 0 && binary.Characteristics&pe.IMAGE_FILE_EXECUTABLE_IMAGE != 0
		binary.Close()
		if !valid {
			return "", pkpatch.ErrData
		}
	}
	return v, nil
}

func platformCheck(before, next string, m pkpatch.Manifest) error {
	if v, err := payloadVersion(before); err != nil || v != m.From {
		return pkpatch.ErrBase
	}
	if v, err := payloadVersion(next); err != nil || v != m.To {
		return pkpatch.ErrData
	}
	return nil
}

func takeLock(f *os.File) error {
	return windows.LockFileEx(windows.Handle(f.Fd()), windows.LOCKFILE_EXCLUSIVE_LOCK|windows.LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &windows.Overlapped{})
}

func waitFor(pid int) error {
	h, err := windows.OpenProcess(windows.SYNCHRONIZE, false, uint32(pid))
	if errors.Is(err, windows.ERROR_INVALID_PARAMETER) {
		return nil
	}
	if err != nil {
		return err
	}
	defer windows.CloseHandle(h)
	rc, err := windows.WaitForSingleObject(h, 120000)
	if err != nil {
		return err
	}
	if rc != windows.WAIT_OBJECT_0 {
		return errors.New("game still running")
	}
	return nil
}

// MoveFile never replaces a preexisting path. The UE bootstrap and virus
// scanner can briefly retain handles after the game signals its exit.
func moveDir(a, b string) error {
	src, err := windows.UTF16PtrFromString(a)
	if err != nil {
		return err
	}
	dst, err := windows.UTF16PtrFromString(b)
	if err != nil {
		return err
	}
	for tries := 0; ; tries++ {
		err = windows.MoveFile(src, dst)
		if tries >= 60 || (!errors.Is(err, windows.ERROR_ACCESS_DENIED) && !errors.Is(err, windows.ERROR_SHARING_VIOLATION)) {
			return err
		}
		time.Sleep(100 * time.Millisecond)
	}
}

func recoverMissing(root string) error {
	if _, err := os.Lstat(root); !os.IsNotExist(err) {
		return err
	}
	old := root + ".previous"
	if _, err := payloadVersion(old); err != nil {
		return err
	}
	return moveDir(old, root)
}

// A fixed backup name keeps the game recoverable if power is lost during
// the only interval when the installation has no Game directory.
func exchange(a, b string) error {
	old := a + ".previous"
	if err := moveDir(a, old); err != nil {
		return err
	}
	if err := moveDir(b, a); err != nil {
		return errors.Join(err, moveDir(old, a))
	}
	if err := moveDir(old, b); err != nil {
		if undo := moveDir(a, b); undo != nil {
			return errors.Join(err, undo)
		}
		return errors.Join(err, moveDir(old, a))
	}
	return nil
}
