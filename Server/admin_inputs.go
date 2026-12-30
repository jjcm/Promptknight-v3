package main

import (
	"bytes"
	"context"
	"database/sql"
	"golang.org/x/image/draw"
	"image"
	"image/jpeg"
	"net/http"
	"strconv"
)

// The comparison never needs an original file. Re-encode the worker's
// normalized pixels. Metadata and full-size photo bytes are not retained.
func adminPhoto(normal []byte) []byte {
	if len(normal) == 0 {
		return nil
	}
	cfg, err := jpeg.DecodeConfig(bytes.NewReader(normal))
	if err != nil || min(cfg.Width, cfg.Height) < 1 || max(cfg.Width, cfg.Height) > 1024 {
		return nil
	}
	src, err := jpeg.Decode(bytes.NewReader(normal))
	if err != nil {
		return nil
	}
	edge := max(448, cfg.Width, cfg.Height)
	view := image.NewRGBA(image.Rect(0, 0, max(1, cfg.Width*448/edge), max(1, cfg.Height*448/edge)))
	draw.CatmullRom.Scale(view, view.Bounds(), src, src.Bounds(), draw.Src, nil)
	var out bytes.Buffer
	if jpeg.Encode(&out, view, &jpeg.Options{Quality: 90}) != nil {
		return nil
	}
	return out.Bytes()
}

func (s *server) studioInputs(ctx context.Context, seq int64) (obj, error) {
	var text, hash, earlier string
	var attached sql.NullBool
	var hasPhoto, available, old, working, recorded bool
	err := s.db.QueryRowContext(ctx, `SELECT coalesce(i.original,k.prompt),
 coalesce(i.has_reference,CASE WHEN k.reference IS NOT NULL THEN 1 END),
 coalesce(length(i.photo),length(k.reference),0)>0,
 coalesce(length(i.sketch),0)>0 OR (coalesce(p.art,'')='concept' AND coalesce(length(p.thumb),0)>0) OR (coalesce(d.art,'')='concept' AND coalesce(length(d.thumb),0)>0),
 coalesce(i.sketch_sha,p.digest,''),
 coalesce(length(i.earlier),0)>0,coalesce(i.earlier_sha,''),
 k.state IN ('checkout','working','queued'),i.original IS NOT NULL
 FROM admin_skins k LEFT JOIN studio_inputs i ON i.skin=k.id
 LEFT JOIN previews p ON p.skin=k.id LEFT JOIN studio_reports d ON d.skin=k.id
 WHERE k.seq=?`, seq).Scan(&text, &attached, &hasPhoto, &available, &hash, &old, &earlier, &working, &recorded)
	if err != nil {
		return nil, err
	}
	if !recorded && text == imageOnlyPrompt {
		text = ""
	}
	result := obj{"prompt": text}
	prefix := "/v1/admin/studio/" + strconv.FormatInt(seq, 10) + "/"
	if hasPhoto {
		result["reference"] = prefix + "reference"
	} else if attached.Valid && attached.Bool {
		result["expired"] = true
	} else if attached.Valid || working {
		result["textOnly"] = true
	}
	if available {
		path := prefix + "sketch"
		if validID(hash, 64) {
			path += "?v=" + hash[:12]
		}
		result["sketch"] = path
	}
	if old && (earlier == "" || earlier != hash) {
		result["earlier"] = prefix + "earlier"
	}
	return result, nil
}

func (s *server) serveInput(w http.ResponseWriter, r *http.Request, seq int64, kind string) {
	var data, legacy []byte
	var err error
	mime := "image/png"
	switch kind {
	case "reference":
		mime = "image/jpeg"
		err = s.db.QueryRowContext(r.Context(), `SELECT i.photo,CASE WHEN i.photo IS NULL AND k.state IN ('queued','working','checkout') THEN k.reference END
  FROM admin_skins k LEFT JOIN studio_inputs i ON i.skin=k.id WHERE k.seq=? AND k.state!='canceled'`, seq).Scan(&data, &legacy)
		if err == nil && len(data) == 0 {
			data = adminPhoto(legacy)
		}
	case "sketch", "earlier":
		err = s.db.QueryRowContext(r.Context(), `SELECT CASE WHEN ?='earlier' THEN i.earlier ELSE coalesce(i.sketch,
  CASE WHEN p.art='concept' THEN p.thumb END,CASE WHEN d.art='concept' THEN d.thumb END) END
  FROM admin_skins k LEFT JOIN studio_inputs i ON i.skin=k.id LEFT JOIN previews p ON p.skin=k.id
  LEFT JOIN studio_reports d ON d.skin=k.id WHERE k.seq=? AND k.state IN ('working','queued','ready','failed','refunded')`, kind, seq).Scan(&data)
	default:
		err = sql.ErrNoRows
	}
	if err != nil || len(data) == 0 || http.DetectContentType(data) != mime {
		problem(w, 404, "Image unavailable.")
		return
	}
	w.Header().Set("Content-Type", mime)
	w.Header().Set("X-Content-Type-Options", "nosniff")
	w.Write(data)
}
