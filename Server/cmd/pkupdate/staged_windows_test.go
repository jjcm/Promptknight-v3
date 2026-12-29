package main

import (
	"encoding/json"
	"os"
	"os/exec"
	"path/filepath"
	"strconv"
	"testing"
)

// TestWindowsExitHandshake stands in for the exiting game in the isolated
// Wine fixture. The *archived* launcher must restore the real payload, wait
// for this parent, restart Unreal and receive the new lobby's confirmation.
func TestWindowsExitHandshake(t *testing.T) {
	if os.Getenv("PK_TEST_WINE_INSTALL") != "1" {
		t.Skip("only run in the disposable Tools/Windows/update.py prefix")
	}
	root := os.Getenv("PK_TEST_BEFORE")
	if root != `C:\Extracted Game\PromptKnight\Game` || filepath.Clean(root) != root {
		t.Fatal("expected disposable installation")
	}
	cmd := exec.Command(helper(root, "windows"), "-pk-update", "-install", strconv.Itoa(os.Getpid()),
		"-keep-dx11", "-keep-sm5", "-keep-nosound", "-keep-nosplash", "-keep-windowed",
		"-keep-resx=960", "-keep-resy=540")
	stream, err := cmd.StdoutPipe()
	if err != nil {
		t.Fatal(err)
	}
	if err = cmd.Start(); err != nil {
		t.Fatal(err)
	}
	defer cmd.Process.Release()
	decoder := json.NewDecoder(stream)
	for _, phase := range []string{"prepare", "closing"} {
		var event struct{ Phase string }
		if err = decoder.Decode(&event); err != nil {
			t.Fatal(phase, err)
		}
		if event.Phase != phase {
			t.Fatalf("got %q while expecting %q", event.Phase, phase)
		}
	}
	// Do not Wait. The updater has validated our PID and is waiting for
	// this exact process to exit before it can swap the installation.
}
