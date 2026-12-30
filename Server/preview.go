package main

import (
	"bytes"
	"golang.org/x/image/draw"
	"image"
	"image/png"
	"net/http"
)

func validStep(v string) bool {
	switch v {
	case "queue", "concept", "mesh", "rig", "samples", "reader", "video", "track", "finish", "export", "repair":
		return true
	}
	return false
}

// Only one small working thumbnail per job. Re-encode the generated artwork,
// drop metadata and discard the row with the terminal state transaction.
func (s *server) storePreview(w http.ResponseWriter, r *http.Request, lane, key, secret, kind string, raw []byte) {
	src, err := png.Decode(bytes.NewReader(raw))
	if err != nil {
		bad(w, "Unreadable preview.")
		return
	}
	width, height := src.Bounds().Dx(), src.Bounds().Dy()
	if longest := max(width, height); longest > 448 {
		width = max(1, width*448/longest)
		height = max(1, height*448/longest)
	}
	thumb := image.NewNRGBA(image.Rect(0, 0, width, height))
	draw.CatmullRom.Scale(thumb, thumb.Bounds(), src, src.Bounds(), draw.Src, nil)
	var data bytes.Buffer
	if err := png.Encode(&data, thumb); err != nil {
		internal(w, err)
		return
	}
	keyHash := digest(data.Bytes())
	result, err := s.db.Exec(`INSERT INTO previews (skin,art,digest,thumb)
        SELECT id,?,?,? FROM skins WHERE id=? AND lane=? AND lease=? AND state='working' AND expires>?
        ON CONFLICT(skin) DO UPDATE SET art=excluded.art,digest=excluded.digest,thumb=excluded.thumb`,
		kind, keyHash, data.Bytes(), key, lane, secret, s.sec())
	if err != nil {
		internal(w, err)
		return
	}
	if n, _ := result.RowsAffected(); n != 1 {
		if !s.canceledLease(w, lane, key, secret) {
			problem(w, 409, "Inactive lease.")
		}
		return
	}
	ok(w, obj{"digest": keyHash})
}

func (s *server) servePreview(w http.ResponseWriter, r *http.Request, uid, key string) {
	var sha string
	var b []byte
	err := s.db.QueryRow(`SELECT p.digest,p.thumb FROM previews p JOIN skins s ON s.id=p.skin
        WHERE s.id=? AND s.uid=? AND s.state IN ('working','queued') AND p.digest<>''`, key, uid).Scan(&sha, &b)
	if v := r.URL.Query().Get("v"); err != nil || len(b) == 0 || v != "" && v != sha {
		problem(w, 404, "Preview unavailable.")
		return
	}
	w.Header().Set("Cache-Control", "private, no-store")
	w.Header().Set("Content-Type", "image/png")
	w.Header().Set("X-Checksum-SHA256", sha)
	w.Write(b)
}
