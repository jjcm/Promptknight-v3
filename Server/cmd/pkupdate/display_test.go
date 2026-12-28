package main

import (
	"flag"
	"io"
	"reflect"
	"strings"
	"testing"
)

func TestPreserveLaunch(t *testing.T) {
	s := flag.NewFlagSet("fixture", flag.ContinueOnError)
	s.SetOutput(io.Discard)
	d := displayFlags(s)
	if err := s.Parse([]string{"-keep-allowcpudevices", "-keep-vulkan", "-keep-windowed", "-keep-sm5", "-keep-resx=960", "-keep-resy=540"}); err != nil {
		t.Fatal(err)
	}
	want := []string{"-windowed", "-sm5", "-vulkan", "-allowcpudevices", "-ResX=960", "-ResY=540"}
	if !reflect.DeepEqual(d.args("linux"), want) {
		t.Fatal(d.args("linux"))
	}
	var x install
	x.Platform = "linux"
	x.root = "/dummy/linux game"
	x.display = d.args(x.Platform)
	args := x.gameCommand("receipt").Args
	if args[1] != "PromptsNight" || !reflect.DeepEqual(args[2:len(args)-1], want) || args[len(args)-1] != "-NightUpdateReceipt=receipt" {
		t.Fatal(args)
	}
	if strings.Contains(strings.Join(d.args("mac"), " "), "vulkan") {
		t.Error("unexpected Linux option")
	}
	*d.x = -15
	*d.y = 9999999
	if len(d.args("linux")) != 4 {
		t.Error("invalid size passed to game")
	}
	if err := s.Parse([]string{"-keep-userdir=/tmp"}); err == nil {
		t.Error("unexpected option accepted")
	}
}
