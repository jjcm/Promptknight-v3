package main

import (
	"strings"
	"testing"
)

func TestFailureMessages(t *testing.T) {
	a := testServer(t)
	_, owner := a.account("Willow")
	worker := a.cfg.FreeKey
	for _, x := range []struct{ code, detail string }{
		{"swing", "hammer swing"}, {"swing_arc", "alternate takes"}, {"rig", "skeleton"}, {"eyes", "eyes"}, {"motion", "animation"},
		{"concept", "original"}, {"size", "too large"}, {"private-data", "studio"}, {"", "studio"},
	} {
		key := a.call(200, owner, "skins", obj{"request": id(16), "prompt": "A flying animal"})["id"]
		claim := a.call(200, worker, "worker/claim", obj{})["job"].(obj)
		if claim["id"] != key {
			t.Fatal("unexpected claim")
		}
		tick := obj{"id": key, "lease": claim["lease"], "state": "failed", "step": x.code, "message": "private-data"}
		a.call(200, worker, "worker/tick", tick)
		// Replaying a lost acknowledgement must leave the original reason intact.
		delete(tick, "step")
		a.call(200, worker, "worker/tick", tick)
		var label string
		if err := a.db.QueryRow("SELECT label FROM skins WHERE state='failed' AND id=?", key).Scan(&label); err != nil {
			t.Fatal(err)
		}
		if !strings.Contains(label, x.detail) || strings.Contains(label, "private-data") || cleanText(label, 155) != label {
			t.Errorf("wrong label for %q: %q", x.code, label)
		}
		if failureLabel("rapid", x.code) != "Generation failed. A refund is pending." {
			t.Error("missing rapid refund notice")
		}
		a.step.Add(86400)
	}
}
