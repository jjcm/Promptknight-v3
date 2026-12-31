package main

import (
	"context"
	"encoding/json"
	"slices"
	"testing"
)

func TestAnimationGradeContract(t *testing.T) {
	for _, good := range [][]string{{"swing"}, {"aim_pistol", "reload_smg"}, {"idle", "walk"}, {"crouch_walk", "carry_sniper"}} {
		if !validGrade("imperfect", good) {
			t.Fatal(good)
		}
		if validGrade("normal", good) || validGrade("", good) {
			t.Fatal("dropped a defect")
		}
	}
	for _, bad := range [][]string{nil, {}, {"swing", "swing"}, {"swing", "run", "left"}, {"swing_v2"}, {"aim_arch"}, {"swing\n"}, {"portrait"}, {"palm_gap_cm"}, {"reload_rifle"}, {""}} {
		if validGrade("imperfect", bad) {
			t.Fatal(bad)
		}
	}
	if validGrade("ok", nil) || !validGrade("normal", nil) || !validGrade("", nil) {
		t.Fatal("legacy or unknown grade")
	}
}

func (a *testAPI) finishGraded(token string, issues ...string) string {
	a.Helper()
	key := a.call(200, token, "skins", obj{"request": id(16), "prompt": "A sunrise crab"})["id"].(string)
	wk := a.cfg.FreeKey
	job := a.call(200, wk, "worker/claim", obj{})["job"].(obj)
	lease := job["lease"].(string)
	if job["id"] != key {
		a.Fatal("queue order")
	}
	a.uploadFile(200, wk, key, lease, "portrait", reference())
	a.uploadFile(200, wk, key, lease, "skin", testBundle(key))
	done := obj{"id": key, "lease": lease, "state": "ready", "title": "Sunny", "grade": "imperfect"}
	a.call(400, wk, "worker/tick", done)
	done["affectedAnimations"] = []string{"swing", "idle", "right"}
	a.call(400, wk, "worker/tick", done)
	grade := "normal"
	if len(issues) > 0 {
		grade = "imperfect"
	}
	done["affectedAnimations"] = issues
	done["grade"] = grade
	a.call(403, token, "worker/tick", done)
	a.call(200, wk, "worker/tick", done)
	// A duplicate acknowledgement must not silently change the grade.
	done["grade"] = "normal"
	delete(done, "affectedAnimations")
	a.call(200, wk, "worker/tick", done)
	job = a.skinList(token)[0].(obj)
	if job["grade"] != grade || job["ownership"] != "trial" {
		a.Fatal("bad grade or trial", job)
	}
	draw := a.call(200, token, "locker?draw=1", nil)
	if draw["assigned"].(obj)["grade"] != grade || draw["assigned"].(obj)["id"] != key {
		a.Fatal("not assigned")
	}
	return key
}
func outcome(uid, key string, place int) obj {
	return obj{"mode": "solo", "match": id(16), "scores": []obj{{"id": uid, "skin": key, "rank": place, "eliminations": 2}}}
}

func TestGradedDeliveriesKeepAgentAndGradeCounts(t *testing.T) {
	a := testServer(t)
	p, token := a.account("Dahlia")
	key := a.finishGraded(token, "swing")
	if _, err := a.db.Exec(`insert into studio_reports(skin,report) values(?,?)`, key,
		`{"revision":123,"phase":"recovered","astra":["swing_arc","cannot_repair"]}`); err != nil {
		t.Fatal(err)
	}
	for _, settled := range []bool{false, true} {
		if settled {
			a.call(200, token, "results", outcome(p.ID, key, 5))
		}
		r, err := a.adminRepairs(context.Background())
		if err != nil || r["eligible"] != 1 || r["handed"] != 1 || r["unresolved"] != 0 ||
			r["delivered"].(obj)["imperfect"] != 1 || r["delivered"].(obj)["normal"] != 0 {
			t.Fatal(r, err)
		}
	}
}

func TestImperfectSkinLifecycle(t *testing.T) {
	a := testServer(t)
	p, token := a.account("Coral")
	other, another := a.account("Bird")
	web, _ := a.issue(other, "web")
	a.cfg.AdminUser = other.ID
	a.cfg.LabUser = other.ID
	key := a.finishGraded(token, "swing", "fire_smg")
	gallery := a.skinList(token)[0].(obj)
	var detail obj
	if err := json.Unmarshal(a.web(t, web, "/v1/admin/studio/1", 200).Body.Bytes(), &detail); err != nil {
		t.Fatal(err)
	}
	locker := a.call(200, token, "locker?draw=1", nil)
	for _, row := range []obj{gallery, detail, locker["assigned"].(obj), locker["locker"].([]any)[0].(obj)} {
		if row["grade"] != "imperfect" || !slices.Equal(row["affectedAnimations"].([]any), []any{"fire_smg", "swing"}) {
			t.Fatal("missing grade", row)
		}
	}
	skinPath := "/v1/skins/" + key + "/skin"
	if a.roundtrip("GET", skinPath, token, nil, nil).Code != 200 {
		t.Fatal("unplayable trial")
	}
	if _, err := a.db.Exec("UPDATE skins SET ownership='blended' WHERE id=?", key); err == nil {
		t.Fatal("Blender invariant")
	}
	lost := outcome(p.ID, key, 7)
	a.call(200, token, "results", lost)
	lost["scores"].([]obj)[0]["rank"] = 1
	a.call(200, token, "results", lost)
	if len(a.skinList(token)) != 0 {
		t.Fatal("discarded skin still in gallery")
	}
	if a.canEnter(p.ID, key) || a.canEnter(other.ID, key) {
		t.Fatal("discarded skin admitted")
	}
	a.call(400, token, "results", outcome(p.ID, key, 1))
	a.web(t, web, "/v1/admin/studio/1", 404)
	for _, who := range []string{token, another} {
		for _, kind := range []string{"skin", "portrait"} {
			if a.roundtrip("GET", "/v1/skins/"+key+"/"+kind, who, nil, nil).Code != 404 {
				t.Fatal("retired asset visible")
			}
		}
		purge := a.call(200, who, "locker?history=1&draw=1&retired=1", nil)["retired"].([]any)
		if (who == token && (len(purge) != 1 || purge[0].(obj)["id"] != key)) || (who != token && len(purge) != 0) {
			t.Fatal("wrong account for cache retirement")
		}
		locker := a.call(200, who, "locker?history=1&draw=1", nil)
		if _, ok := locker["retired"]; ok {
			t.Fatal("unsolicited cache retirement")
		}
		if len(locker["locker"].([]any)) != 0 || slices.ContainsFunc(locker["records"].([]any), func(v any) bool { return v.(obj)["id"] == key }) || locker["return"] != nil || locker["assigned"].(obj)["id"] == key {
			t.Fatal("recovery or draw leaked", locker)
		}
	}
	stats := a.call(200, token, "stats", nil)
	if stats["matches"] != float64(1) || stats["averagePlace"] != float64(7) || stats["wins"] != float64(0) {
		t.Fatal("result lost", stats)
	}
	var ownership, bundle, portrait string
	if err := a.db.QueryRow("SELECT ownership,bundle,portrait FROM skins WHERE id=?", key).Scan(&ownership, &bundle, &portrait); err != nil || ownership != "discarded" || bundle != "" || portrait != "" {
		t.Fatal("not retired")
	}
	ctx := context.Background()
	for _, kind := range []string{"skin", "portrait"} {
		sha, ext := gallery["digest"].(string), ".pns"
		if kind == "portrait" {
			sha, ext = gallery["portrait"].(string), ".png"
		}
		path := "/" + kind + "/" + sha + ext
		if _, ok := a.files.Load(path); !ok {
			t.Fatal("fixture missing")
		}
		secret := a.cfg.StoreKey
		a.cfg.StoreKey = "stale"
		if err := a.retireMedia(ctx, kind, sha); err == nil {
			t.Fatal("storage error lost")
		}
		a.cfg.StoreKey = secret
		if err := a.retireMedia(ctx, kind, sha); err != nil {
			t.Fatal(err)
		}
		if _, ok := a.files.Load(path); ok {
			t.Fatal("object was not removed on retry")
		}
		if err := a.retireMedia(ctx, kind, sha); err != nil {
			t.Fatal(err)
		}
	}
}

func TestImperfectWinStaysKeptAndSharedPortraitSurvives(t *testing.T) {
	a := testServer(t)
	p, token := a.account("Coral")
	q, rival := a.account("Cloud")
	kept := a.finishGraded(token, "swing")
	a.call(200, token, "results", outcome(p.ID, kept, 1))
	a.call(200, token, "results", outcome(p.ID, kept, 9))
	if len(a.call(200, token, "locker?retired=1", nil)["retired"].([]any)) != 0 {
		t.Fatal("kept trial marked for removal")
	}
	if !a.canEnter(p.ID, kept) || a.canEnter(q.ID, kept) || a.skinList(token)[0].(obj)["ownership"] != "kept" {
		t.Fatal("lost a winner")
	}
	gone := a.finishGraded(rival, "crouch")
	removed := a.skinList(rival)[0].(obj)
	a.call(200, rival, "results", outcome(q.ID, gone, 6))
	if err := a.retireMedia(context.Background(), "portrait", removed["portrait"].(string)); err != nil {
		t.Fatal(err)
	}
	if a.roundtrip("GET", "/v1/skins/"+kept+"/portrait", token, nil, nil).Code != 200 {
		t.Fatal("shared portrait lost")
	}
	if err := a.retireMedia(context.Background(), "release", id(32)); err == nil {
		t.Fatal("non-skin retirement")
	}
	normal := a.finishGraded(rival)
	a.call(200, rival, "results", outcome(q.ID, normal, 8))
	row := a.skinList(rival)[0].(obj)
	if row["ownership"] != "blended" || row["grade"] != "normal" || row["affectedAnimations"] != nil {
		t.Fatal("normal Blender path")
	}
	if a.roundtrip("GET", "/v1/skins/"+normal+"/skin", token, nil, nil).Code != 200 {
		t.Fatal("ordinary Blender access")
	}
}
