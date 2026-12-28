package main

import (
	"bytes"
	"image"
	"image/png"
	"strings"
	"testing"
)

func TestPrivateArtwork(t *testing.T) {
	a := testServer(t)
	_, owner := a.account("Daybreak")
	_, peer := a.account("Sunset")
	worker := a.cfg.FreeKey
	key := a.call(200, owner, "skins", obj{"request": id(16), "prompt": "A nutcracker in brass"})["id"].(string)
	job := a.call(200, worker, "worker/claim", obj{})["job"].(obj)
	lease := job["lease"].(string)
	get := func(code int, user, version string) []byte {
		res := a.roundtrip("GET", "/v1/skins/"+key+"/preview?v="+version, user, nil, nil)
		if res.Code != code {
			t.Fatalf("GET artwork got %d want %d", res.Code, code)
		}
		data := res.Body.Bytes()
		if code == 200 && (digest(data) != version || res.Header().Get("Content-Type") != "image/png" ||
			!strings.Contains(res.Header().Get("Cache-Control"), "no-store")) {
			t.Fatal("Unexpected response to private request")
		}
		return data
	}
	get(404, owner, "")
	a.uploadFile(409, worker, key, id(32), "concept", reference())
	a.uploadFile(400, worker, key, lease, "concept", []byte("invalid"))
	var plate bytes.Buffer
	if err := png.Encode(&plate, image.NewRGBA(image.Rect(0, 0, 820, 410))); err != nil {
		t.Fatal(err)
	}
	plate.WriteString("metadata")
	a.uploadFile(200, worker, key, lease, "concept", plate.Bytes())
	a.call(200, worker, "worker/tick", obj{"id": key, "lease": lease, "progress": .12, "state": "working", "step": "mesh"})
	row := a.skinList(owner)[0].(obj)
	if row["art"] != "concept" || row["step"] != "mesh" || row["portrait"] != "" {
		t.Fatal("Missing or incorrect stage")
	}
	sha := row["preview"].(string)
	get(404, peer, sha)
	get(401, "", sha)
	data := get(200, owner, sha)
	cfg, err := png.DecodeConfig(bytes.NewReader(data))
	if err != nil || cfg.Width != 448 || cfg.Height != 224 || bytes.Contains(data, []byte("metadata")) {
		t.Fatal("thumbnail transform")
	}
	if len(a.skinList(peer)) != 0 {
		t.Fatal("Shared a preview with another account")
	}
	a.uploadFile(200, worker, key, lease, "bind", reference())
	get(404, owner, sha)
	row = a.skinList(owner)[0].(obj)
	if row["art"] != "bind" || row["step"] != "mesh" {
		t.Fatal("missing model")
	}
	get(200, owner, row["preview"].(string))
	a.step.Add(181)
	a.cleanup()
	get(200, owner, row["preview"].(string))
	a.uploadFile(409, worker, key, lease, "concept", reference())
	a.call(200, owner, "skins/"+key+"/cancel", obj{})
	get(404, owner, "")
	var n int
	if a.db.QueryRow("SELECT count(*) FROM previews").Scan(&n) != nil || n != 0 {
		t.Fatal("working sketch survived cancellation")
	}
}
