package main

import (
	"encoding/base64"
	"encoding/json"
	"testing"
)

func TestFreeCancellationAfterClaim(t *testing.T) {
	a := testServer(t)
	_, owner := a.account("Lantern")
	_, next := a.account("Tidepool")
	wk := a.cfg.FreeKey
	key := a.call(200, owner, "skins", obj{"request": id(16), "reference": base64.StdEncoding.EncodeToString(reference())})["id"].(string)
	second := a.call(200, next, "skins", obj{"request": id(16), "prompt": "A striped otter"})["id"].(string)
	job := a.call(200, wk, "worker/claim", obj{})["job"].(obj)
	lease := job["lease"].(string)
	path := "skins/" + key + "/cancel"
	a.call(404, next, path, obj{})
	a.call(200, wk, "worker/tick", obj{"id": key, "lease": lease, "state": "working", "seconds": 450})
	a.uploadFile(200, wk, key, lease, "portrait", reference())
	a.call(200, owner, path, obj{})
	a.call(200, owner, path, obj{})
	var clean bool
	if err := a.db.QueryRow("SELECT state='canceled' AND reference IS NULL AND expires=0 AND finished>0 AND portrait='' AND bundle='' FROM skins WHERE id=?", key).Scan(&clean); err != nil || !clean {
		t.Fatal("partial delivery or reference survived cancellation", err)
	}
	if len(a.skinList(owner)) != 0 || a.skinList(next)[0].(obj)["position"] != float64(1) {
		t.Fatal("canceled job still counts in queue")
	}
	assertCanceled := func(msg obj) {
		t.Helper()
		if msg["code"] != "canceled" || msg["id"] != key {
			t.Fatal("expected explicit cancellation")
		}
	}
	assertCanceled(a.call(409, wk, "worker/claim", obj{"id": key, "lease": lease}))
	for _, state := range []string{"working", "failed", "ready"} {
		assertCanceled(a.call(409, wk, "worker/tick", obj{"id": key, "lease": lease, "state": state, "title": "Poppy"}))
	}
	for _, item := range []string{"portrait", "skin"} {
		r := a.roundtrip("PUT", "/v1/worker/store/"+key+"/"+item, wk, []byte("unused"), map[string]string{"X-PK-Lease": lease})
		var msg obj
		if r.Code != 409 || json.Unmarshal(r.Body.Bytes(), &msg) != nil {
			t.Fatal("upload should reject canceled job")
		}
		assertCanceled(msg)
	}
	for _, attempt := range []struct{ worker, token string }{{a.cfg.RapidKey, lease}, {wk, id(32)}} {
		if a.call(409, attempt.worker, "worker/tick", obj{"id": key, "lease": attempt.token, "state": "working"})["code"] != nil {
			t.Fatal("wrong worker or stale reservation received stop instruction")
		}
	}
	// Canceled jobs can never be requeued by the timeout sweep.
	a.step.Add(380)
	a.cleanup()
	replacement := a.call(200, owner, "skins", obj{"request": id(16), "prompt": "A new knight"})["id"].(string)
	if replacement == key {
		t.Fatal("new request reuses canceled identifier")
	}
	claimed := a.call(200, wk, "worker/claim", obj{})["job"].(obj)
	if claimed["id"] != second {
		t.Fatal("next person lost their place")
	}
	// A delayed repeat cancel for the old request is independent of both new jobs.
	a.call(200, owner, path, obj{})
	a.call(200, wk, "worker/tick", obj{"id": second, "lease": claimed["lease"], "state": "working"})
	if a.skinList(owner)[0].(obj)["id"] != replacement {
		t.Fatal("delayed cancellation targeted the wrong request")
	}
}

func TestReadySkinCannotBeCanceled(t *testing.T) {
	a := testServer(t)
	_, owner := a.account("Finch")
	wk := a.cfg.FreeKey
	key := a.call(200, owner, "skins", obj{"request": id(16), "prompt": "A clockwork bird"})["id"].(string)
	lease := a.call(200, wk, "worker/claim", obj{})["job"].(obj)["lease"].(string)
	a.uploadFile(200, wk, key, lease, "portrait", reference())
	a.uploadFile(200, wk, key, lease, "skin", testBundle(key))
	a.call(200, wk, "worker/tick", obj{"id": key, "lease": lease, "state": "ready", "title": "Clockwork"})
	a.call(409, owner, "skins/"+key+"/cancel", obj{})
	if a.skinList(owner)[0].(obj)["state"] != "ready" {
		t.Fatal("ready item disappeared")
	}
}
