package main

import (
	"encoding/base64"
	"testing"
)

// A restart can happen after either upload or before the worker reads the
// final reply. Only an explicit generation failure should end a reservation.
func TestLongOutageAndLostReceipt(t *testing.T) {
	for _, lane := range []string{"free", "rapid"} {
		t.Run(lane, func(t *testing.T) {
			a := testServer(t)
			_, owner := a.account("Dawn")
			_, second := a.account("Noon")
			wk := a.cfg.FreeKey
			submit := obj{"request": id(16), "reference": base64.StdEncoding.EncodeToString(reference())}
			key := a.call(200, owner, "skins", submit)["id"].(string)
			next := a.call(200, second, "skins", obj{"request": id(16), "prompt": "A turtle"})["id"]
			if lane == "rapid" {
				wk = a.cfg.RapidKey
				if _, err := a.db.Exec("UPDATE skins SET lane='rapid' WHERE id IN (?,?)", key, next); err != nil {
					t.Fatal(err)
				}
			}
			first := a.call(200, wk, "worker/claim", obj{})["job"].(obj)
			if first["id"] != key || first["reference"] == nil {
				t.Fatal("first claim")
			}
			ticket := obj{"id": key, "lease": first["lease"]}
			start := a.sec()
			a.uploadFile(200, wk, key, first["lease"].(string), "portrait", reference())
			a.call(200, wk, "worker/tick", obj{"id": key, "lease": first["lease"], "progress": .6, "seconds": 520, "state": "working"})
			for i := 0; i < 7; i++ {
				a.step.Add(181)
				if i%2 == 0 {
					a.cleanup()
				}
				old := ticket["lease"].(string)
				a.call(409, wk, "worker/tick", obj{"id": key, "lease": old, "state": "failed"})
				body := ticket
				if i%3 == 0 {
					body = obj{}
				}
				job := a.call(200, wk, "worker/claim", body)["job"].(obj)
				if job["id"] != key || job["lease"] == old || job["reference"] != first["reference"] {
					t.Fatalf("outage %d lost input, position or lease", i)
				}
				if a.call(200, wk, "worker/claim", ticket)["job"] != nil {
					t.Fatal("stale worker reclaimed job")
				}
				if a.call(200, wk, "worker/claim", obj{})["job"] != nil {
					t.Fatal("two concurrent jobs")
				}
				ticket["lease"] = job["lease"]
				a.call(200, wk, "worker/tick", obj{"id": key, "lease": job["lease"], "progress": .1, "state": "working"})
				var ok bool
				err := a.db.QueryRow("SELECT began=? AND progress=.6 AND length(portrait)=64 AND reference IS NOT NULL AND state='working' AND attempts=? FROM skins WHERE id=?", start, i+2, key).Scan(&ok)
				if err != nil || !ok {
					t.Fatal("lost checkpoint", err)
				}
				if a.skinList(second)[0].(obj)["position"] != float64(2) {
					t.Fatal("lost FIFO")
				}
			}
			lease := ticket["lease"].(string)
			a.uploadFile(200, wk, key, lease, "skin", testBundle(key))
			a.call(200, wk, "worker/tick", obj{"id": key, "lease": lease, "state": "ready", "title": "Lark"})
			for i := 0; i < 2; i++ {
				status := a.call(200, wk, "worker/claim", ticket)
				if status["settled"] != key || status["job"] != nil {
					t.Fatal("lost acknowledgement duplicated work")
				}
			}
			if a.call(200, wk, "worker/claim", obj{"id": key, "lease": first["lease"]})["settled"] != nil {
				t.Fatal("unrelated lease confirmed cleanup")
			}
			if a.call(200, wk, "worker/claim", obj{})["job"].(obj)["id"] != next {
				t.Fatal("second did not advance")
			}
			if a.estimate(lane, 0).Typical != int64(map[string]int{"free": int(a.cfg.DefaultSeconds), "rapid": int(a.cfg.RapidSeconds)}[lane]) {
				t.Fatal("downtime corrupted queue estimates")
			}
		})
	}
}

func TestCancelDuringOutage(t *testing.T) {
	a := testServer(t)
	_, owner := a.account("Morning")
	wk := a.cfg.FreeKey
	key := a.call(200, owner, "skins", obj{"request": id(16), "prompt": "A small otter"})["id"].(string)
	lease := a.call(200, wk, "worker/claim", obj{})["job"].(obj)["lease"]
	a.step.Add(182)
	a.cleanup()
	a.call(200, owner, "skins/"+key+"/cancel", obj{})
	r := a.call(409, wk, "worker/claim", obj{"id": key, "lease": lease})
	if r["code"] != "canceled" || r["id"] != key {
		t.Fatal("lost explicit cancellation during restart")
	}
	if a.call(200, wk, "worker/claim", obj{})["job"] != nil {
		t.Fatal("canceled request revived")
	}
}
