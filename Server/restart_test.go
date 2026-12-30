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

func TestPlannerOutagePreservesSkinAndReleasesLane(t *testing.T) {
	for _, lane := range []string{"free", "rapid"} {
		t.Run(lane, func(t *testing.T) {
			a := testServer(t)
			_, owner := a.account("Sun")
			_, second := a.account("Cloud")
			wk := a.cfg.FreeKey
			first := a.call(200, owner, "skins", obj{"request": id(16), "reference": base64.StdEncoding.EncodeToString(reference())})["id"]
			other := a.call(200, second, "skins", obj{"request": id(16), "prompt": "Red beetle"})["id"]
			if lane == "rapid" {
				wk = a.cfg.RapidKey
				if _, err := a.db.Exec("UPDATE skins SET lane='rapid' WHERE id IN (?,?)", first, other); err != nil {
					t.Fatal(err)
				}
			}
			job := a.call(200, wk, "worker/claim", obj{})["job"].(obj)
			ticket := obj{"id": first, "lease": job["lease"]}
			a.call(200, wk, "worker/tick", obj{"id": first, "lease": job["lease"], "state": "working", "step": "repair", "progress": .86})
			deferJob := obj{"id": first, "lease": job["lease"], "state": "deferred", "seconds": 601, "step": "repair"}
			a.call(400, wk, "worker/tick", deferJob)
			deferJob["seconds"] = 60
			a.call(200, wk, "worker/tick", deferJob)
			a.call(200, wk, "worker/tick", deferJob)
			if a.call(200, wk, "worker/claim", ticket)["job"] != nil {
				t.Fatal("Lost receipt allowed a new claim")
			}
			a.call(409, wk, "worker/tick", obj{"id": first, "lease": job["lease"], "state": "failed"})
			next := a.call(200, wk, "worker/claim", obj{})["job"].(obj)
			if next["id"] != other {
				t.Fatal("Repair blocked FIFO")
			}
			a.call(200, wk, "worker/tick", obj{"id": other, "lease": next["lease"], "state": "failed"})
			a.step.Add(59)
			a.cleanup()
			if a.call(200, wk, "worker/claim", obj{})["job"] != nil {
				t.Fatal("Too early")
			}
			a.step.Add(1)
			again := a.call(200, wk, "worker/claim", obj{})["job"].(obj)
			if again["id"] != first || again["lease"] == job["lease"] || again["reference"] != job["reference"] {
				t.Fatal("Repair lost work")
			}
			a.call(409, wk, "worker/tick", deferJob)
			var ok bool
			if err := a.db.QueryRow("SELECT state='working' AND progress=.86 AND finished=0 AND attempts=2 FROM skins WHERE id=?", first).Scan(&ok); err != nil || !ok {
				t.Fatal("Repair settled or lost progress", err)
			}
		})
	}
}

func TestOverdueEstimateRecoversWithoutLosingPosition(t *testing.T) {
	a := testServer(t)
	_, first := a.account("Spruce")
	_, next := a.account("Birch")
	for _, token := range []string{first, next} {
		a.call(200, token, "skins", obj{"request": id(16), "prompt": "A silver pine cone"})
	}
	w := a.cfg.FreeKey
	j := a.call(200, w, "worker/claim", obj{})["job"].(obj)
	tick := func(seconds int) {
		a.call(200, w, "worker/tick", obj{"id": j["id"], "lease": j["lease"], "progress": .22, "seconds": seconds, "state": "working"})
	}
	tick(30)
	if a.estimate("free", 0).Delayed {
		t.Fatal("a short estimate on time shouldn't be delayed")
	}
	if _, err := a.db.Exec("UPDATE skins SET began=? WHERE id=?", a.sec()-int64(a.cfg.DefaultSeconds)-301, j["id"]); err != nil {
		t.Fatal(err)
	}
	for _, s := range []int{0, 30} {
		tick(s)
		late := a.estimate("free", 0)
		if !late.Online || !late.Delayed || late.Waiting != 2 || a.estimate("rapid", 0).Delayed {
			t.Fatalf("wrong lane or queue state: %+v", late)
		}
		for i, token := range []string{first, next} {
			row := a.skinList(token)[0].(obj)
			if row["delayed"] != true || row["online"] != true || row["position"] != float64(i+1) {
				t.Fatal("customer lost position or warning")
			}
		}
		rows, err := a.adminQueue(t.Context(), map[string]timing{"free": late})
		if err != nil || len(rows) != 2 || rows[0]["seconds"] != nil || rows[1]["seconds"] != nil {
			t.Fatal("admin exposed overdue time", err)
		}
	}
	a.step.Add(91)
	if status := a.estimate("free", 0); status.Online || status.Delayed {
		t.Fatal("offline is different from delayed")
	}
	tick(520)
	for i, token := range []string{first, next} {
		row := a.skinList(token)[0].(obj)
		if row["delayed"] == true || row["seconds"] != float64(520+i*a.cfg.DefaultSeconds) || row["position"] != float64(i+1) {
			t.Fatal("forecast failed to recover")
		}
	}
}
