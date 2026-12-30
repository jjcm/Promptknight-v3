package main

import (
	"bytes"
	"encoding/base64"
	"encoding/json"
	"fmt"
	"image"
	"image/jpeg"
	"image/png"
	"strings"
	"testing"
)

func TestAdminComparison(t *testing.T) {
	a := testServer(t)
	admin, game := a.account("Captain")
	a.cfg.AdminUser = admin.ID
	web, _ := a.issue(admin, "web")
	p, token := a.account("Designer")
	ordinary, _ := a.issue(p, "web")
	img := image.NewRGBA(image.Rect(0, 0, 980, 590))
	raw := bytes.Buffer{}
	if err := png.Encode(&raw, img); err != nil {
		t.Fatal(err)
	}
	raw.WriteString("do not expose this")
	req := id(16)
	original := "A  glass\n  owl <img onerror=bad>"
	job := a.call(200, token, "skins", obj{"request": req, "prompt": original, "reference": base64.StdEncoding.EncodeToString(raw.Bytes())})["id"].(string)
	a.call(200, token, "skins", obj{"request": req, "prompt": "Duplicate"})
	var seq int
	if e := a.db.QueryRow("SELECT seq FROM skins WHERE id=?", job).Scan(&seq); e != nil {
		t.Fatal(e)
	}
	path := fmt.Sprintf("/v1/admin/studio/%d", seq)
	inputs := func() obj {
		t.Helper()
		var v obj
		if e := json.Unmarshal(a.web(t, web, path, 200).Body.Bytes(), &v); e != nil {
			t.Fatal(e)
		}
		return v["inputs"].(obj)
	}
	for _, kind := range []string{"reference", "sketch", "earlier"} {
		route := path + "/" + kind
		a.web(t, "", route, 401)
		a.web(t, ordinary, route, 403)
		if a.roundtrip("GET", route, game, nil, nil).Code == 200 {
			t.Fatal("game client read studio comparison")
		}
	}
	row := inputs()
	if row["prompt"] != original || row["reference"] != path+"/reference" || row["sketch"] != nil {
		t.Fatal(row)
	}
	photo := a.web(t, web, path+"/reference", 200)
	cfg, e := jpeg.DecodeConfig(bytes.NewReader(photo.Body.Bytes()))
	if e != nil || cfg.Width != 448 || photo.Header().Get("Content-Type") != "image/jpeg" || bytes.Contains(photo.Body.Bytes(), []byte("do not expose this")) {
		t.Fatal("unsafe reference preview")
	}
	a.web(t, web, path+"/sketch", 404)
	a.web(t, web, path+"/earlier", 404)
	a.web(t, web, path+"/raw", 404)
	queue := func() obj {
		t.Helper()
		var v struct {
			Rows []obj `json:"rows"`
		}
		raw := a.web(t, web, "/v1/admin?view=queue", 200).Body.Bytes()
		if e := json.Unmarshal(raw, &v); e != nil || len(v.Rows) != 1 || bytes.Contains(raw, []byte("/reference")) || bytes.Contains(raw, []byte("do not expose this")) {
			t.Fatal("invalid queue metadata")
		}
		return v.Rows[0]
	}
	if row := queue(); row["description"] != original || row["hasPhoto"] != true || row["sketchTag"] != "" {
		t.Fatal("wrong inputs in queue summary")
	}
	w := a.cfg.FreeKey
	claim := a.call(200, w, "worker/claim", obj{})["job"].(obj)
	if claim["prompt"] != "A glass owl <img onerror=bad>" {
		t.Fatal("changed worker prompt")
	}
	lease := claim["lease"].(string)
	a.uploadFile(409, w, job, id(32), "concept", reference())
	a.web(t, web, path+"/sketch", 404)
	a.uploadFile(200, w, job, lease, "concept", reference())
	before := inputs()["sketch"].(string)
	a.uploadFile(200, w, job, lease, "concept", raw.Bytes())
	latest := inputs()["sketch"].(string)
	if tag, _ := queue()["sketchTag"].(string); len(tag) != 12 || !strings.HasSuffix(latest, tag) {
		t.Fatal("stale queue sketch")
	}
	if before == latest {
		t.Fatal("sketch change missed")
	}
	a.uploadFile(200, w, job, lease, "bind", reference())
	a.uploadFile(409, w, job, id(32), "sketch", reference())
	if inputs()["sketch"] != latest {
		t.Fatal("stale lease edited sketch")
	}
	a.uploadFile(200, w, job, lease, "sketch", reference())
	if inputs()["sketch"] != before {
		t.Fatal("selected sketch not recorded")
	}
	a.uploadFile(200, w, job, lease, "sketch", raw.Bytes())
	sketch := a.web(t, web, latest, 200)
	if bytes.Equal(sketch.Body.Bytes(), a.web(t, web, path+"/preview", 200).Body.Bytes()) || sketch.Header().Get("Content-Type") != "image/png" {
		t.Fatal("wrong art")
	}
	change := func(state string) {
		t.Helper()
		if _, e := a.db.Exec("UPDATE skins SET state=?,reference=NULL,finished=? WHERE id=?", state, a.sec(), job); e != nil {
			t.Fatal(e)
		}
	}
	change("failed")
	if inputs()["sketch"] != latest {
		t.Fatal("lost selected sketch on failure")
	}
	change("queued")
	if inputs()["sketch"] != nil || inputs()["earlier"] == nil {
		t.Fatal("presented last attempt as this attempt")
	}
	if !bytes.Equal(a.web(t, web, path+"/earlier", 200).Body.Bytes(), sketch.Body.Bytes()) {
		t.Fatal("wrong earlier image")
	}
	change("working")
	if _, e := a.db.Exec("INSERT INTO previews(skin,art,digest,thumb) VALUES(?,'concept',?,?)", job, digest(reference()), reference()); e != nil {
		t.Fatal(e)
	}
	change("ready")
	if inputs()["earlier"] == nil || inputs()["sketch"] == nil || inputs()["reference"] == nil {
		t.Fatal("comparison missing")
	}
	a.web(t, web, path+"/preview", 404)
	a.web(t, web, path+"/reference", 200)
	a.web(t, web, path+"/sketch", 200)
	a.web(t, web, path+"/earlier", 200)
	change("canceled")
	for _, kind := range []string{"reference", "sketch", "earlier"} {
		a.web(t, web, path+"/"+kind, 404)
	}
}

func TestAdminImageOnlyAndRetention(t *testing.T) {
	a := testServer(t)
	admin, _ := a.account("Chief")
	a.cfg.AdminUser = admin.ID
	web, _ := a.issue(admin, "web")
	_, token := a.account("Designer")
	submit := func(state string, withPhoto bool) string {
		t.Helper()
		src := obj{"request": id(16)}
		if withPhoto {
			src["reference"] = base64.StdEncoding.EncodeToString(reference())
		} else {
			src["prompt"] = "A wooden bird"
		}
		key := a.call(200, token, "skins", src)["id"].(string)
		var seq int
		if e := a.db.QueryRow("SELECT seq FROM skins WHERE id=?", key).Scan(&seq); e != nil {
			t.Fatal(e)
		}
		if _, e := a.db.Exec("UPDATE skins SET state=?,finished=?,reference=NULL WHERE id=?", state, a.sec(), key); e != nil {
			t.Fatal(e)
		}
		return fmt.Sprintf("/v1/admin/studio/%d", seq)
	}
	first := submit("ready", true)
	failed := submit("failed", true)
	for i := 0; i < 2; i++ {
		submit("ready", true)
		submit("failed", true)
	}
	for _, p := range []string{first, failed} {
		a.web(t, web, p+"/reference", 200)
		if !strings.Contains(a.web(t, web, p, 200).Body.String(), `"prompt":""`) {
			t.Fatal("misleading generated prompt")
		}
	}
	submit("ready", false)
	a.web(t, web, first+"/reference", 404)
	if !strings.Contains(a.web(t, web, first, 200).Body.String(), `"expired":true`) {
		t.Fatal("not marked expired")
	}
	a.web(t, web, failed+"/reference", 200)
	submit("failed", false)
	a.web(t, web, failed+"/reference", 404)
	if raw := adminPhoto([]byte("not an image")); raw != nil {
		t.Fatal("returned untrusted data")
	}
}
