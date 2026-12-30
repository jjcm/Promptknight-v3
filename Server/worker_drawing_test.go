package main

import (
	"bytes"
	"encoding/base64"
	"testing"
)

// Only the authenticated worker processing this specific failed design can
// receive its generated drawing. An ordinary resume is not a new design.
func TestWorkerRetryDrawing(t *testing.T) {
	for _, scenario := range []string{"guided", "first", "paid", "refusal", "corrupt", "upload"} {
		t.Run(scenario, func(t *testing.T) {
			a := testServer(t)
			p, _ := a.account("Studio")
			exec := func(stmt string, args ...any) {
				t.Helper()
				if _, err := a.db.Exec(stmt, args...); err != nil {
					t.Fatal(err)
				}
			}
			lane, w := "free", a.cfg.FreeKey
			if scenario == "paid" {
				lane, w = "rapid", a.cfg.RapidKey
			}
			job := "p" + id(16)
			exec(`INSERT INTO skins(id,uid,prompt,rig,lane,state,created)
    VALUES(?,?,'Paper airship','auto',?,'failed',?)`, job, p.ID, lane, a.sec())
			png := reference()
			hash := digest(png)
			if scenario == "corrupt" {
				hash = id(32)
			}
			exec("INSERT INTO studio_inputs(skin,sketch,sketch_sha) VALUES(?,?,?)", job, png, hash)
			if scenario == "refusal" {
				exec(`INSERT INTO studio_reports(skin,report) VALUES(?,'{"policy":true}')`, job)
			}
			exec("UPDATE skins SET state='queued',queued=? WHERE id=?", a.sec(), job)
			if scenario == "first" {
				exec("DELETE FROM studio_retries WHERE skin=?", job)
			}
			if scenario == "upload" {
				exec("UPDATE skins SET reference=? WHERE id=?", []byte("retained upload"), job)
			}
			result := a.call(200, w, "worker/claim", obj{})["job"].(obj)
			for i := 0; i < 2; i++ {
				if result["id"] != job {
					t.Fatal("wrong worker or request")
				}
				data, ok := result["retrySketch"].(string)
				if ok != (scenario == "guided") {
					t.Fatal("unexpected drawing access", ok)
				}
				if ok {
					image, err := base64.StdEncoding.DecodeString(data)
					if err != nil || !bytes.Equal(image, png) || result["reference"] != nil {
						t.Fatal("drawing differs or mimics an upload")
					}
				}
				result = a.call(200, w, "worker/claim", obj{"id": job, "lease": result["lease"]})["job"].(obj)
			}
		})
	}
}
