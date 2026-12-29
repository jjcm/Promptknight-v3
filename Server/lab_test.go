package main

import (
	"encoding/json"
	"strings"
	"testing"
)

func TestLabBrowseWithoutLobbyRights(t *testing.T) {
	a := testServer(t)
	owner, game := a.account("Artist")
	artist, other := a.account("Designer")
	web, _ := a.issue(owner, "web")
	a.cfg.AdminUser = owner.ID // A website privilege alone never grants Motion Lab.
	endpoint := "/v1/lab/skins"
	a.call(401, "", "lab/skins", nil)
	a.call(403, game, "lab/skins", nil)
	a.cfg.LabUser = owner.ID
	a.call(403, other, "lab/skins", nil)
	a.call(403, web, "lab/skins", nil)
	a.web(t, game, endpoint, 403)
	a.web(t, web, endpoint, 403)
	a.call(400, game, "lab/skins?before=-1", nil)
	image, skin := []byte("only final thumbnail"), []byte("final model")
	a.files.Store("/portrait/"+digest(image)+".png", image)
	a.files.Store("/skin/"+digest(skin)+".pns", skin)
	var first, last string
	for i := 0; i < labSize+2; i++ {
		key := "p" + id(16)
		if i == 0 {
			first = key
		}
		last = key
		state, ownership := "ready", "trial"
		if i%2 == 0 {
			ownership = "kept"
		}
		if i == 1 {
			state = "failed"
		}
		if _, err := a.db.Exec(`INSERT INTO skins(id,uid,title,prompt,rig,lane,state,ownership,bundle,portrait,created,reference)
    VALUES(?,?,'Name','private words','auto','free',?,?,?,?,?,'private upload')`, key, artist.ID, state, ownership, digest(skin), digest(image), a.sec()); err != nil {
			t.Fatal(err)
		}
	}
	r := a.roundtrip("GET", endpoint, game, nil, nil)
	if r.Code != 200 || !strings.Contains(r.Header().Get("Cache-Control"), "no-store") || strings.Contains(r.Body.String(), "private") || strings.Contains(r.Body.String(), artist.ID) {
		t.Fatal("catalog scope")
	}
	var result struct {
		Skins []map[string]string
		Next  string
	}
	if json.Unmarshal(r.Body.Bytes(), &result) != nil || len(result.Skins) != labSize || result.Next == "" || result.Skins[0]["id"] != last || len(result.Skins[0]) != 4 {
		t.Fatal("catalog page")
	}
	more := a.call(200, game, "lab/skins?before="+result.Next, nil)
	rows := more["skins"].([]any)
	if len(rows) != 1 || rows[0].(obj)["id"] != first || more["next"] != "" {
		t.Fatal("catalog pagination")
	}
	for _, kind := range []string{"skin", "portrait"} {
		path := "/v1/skins/" + first + "/" + kind
		a.web(t, web, path, 404)
		if a.roundtrip("GET", path, game, nil, nil).Code != 200 || a.roundtrip("GET", path, web, nil, nil).Code != 404 {
			t.Fatal("asset authorization")
		}
	}
	if a.canEnter(owner.ID, first) || len(a.call(200, game, "locker", nil)["locker"].([]any)) != 0 {
		t.Fatal("lab rights leaked into play")
	}
	if a.roundtrip("GET", "/v1/skins/"+first+"/preview", game, nil, nil).Code == 200 {
		t.Fatal("source preview")
	}
	a.cfg.LabUser = ""
	a.call(403, game, "lab/skins", nil)
	if a.roundtrip("GET", "/v1/skins/"+first+"/skin", game, nil, nil).Code != 404 {
		t.Fatal("asset grant survived revocation")
	}
}
