package main

import (
	"bytes"
	"database/sql"
	"encoding/base64"
	"errors"
	"image"
	"image/color"
	"image/jpeg"
	_ "image/png"
	"net/http"
	"strings"
	"unicode"
	"unicode/utf8"

	"golang.org/x/image/draw"
	_ "golang.org/x/image/webp"
)

const maxReference = 6 << 20
const imageOnlyPrompt = "Create an original playable character inspired by this reference."

const automaticRig = "auto"

func normalizeImage(src string) ([]byte, error) {
	invalid := errors.New("Select a JPEG, PNG or WebP image under 6 MB and 16 megapixels.")
	if len(src) > base64.StdEncoding.EncodedLen(maxReference) {
		return nil, invalid
	}
	data, err := base64.StdEncoding.DecodeString(src)
	if err != nil || len(data) > maxReference {
		return nil, invalid
	}
	cfg, format, err := image.DecodeConfig(bytes.NewReader(data))
	if err != nil || cfg.Width < 32 || cfg.Height < 32 || cfg.Width > 8192 || cfg.Height > 8192 || cfg.Width*cfg.Height > 16000000 {
		return nil, invalid
	}
	img, f, err := image.Decode(bytes.NewReader(data))
	if err != nil || f != format || img.Bounds().Dx() != cfg.Width || img.Bounds().Dy() != cfg.Height {
		return nil, invalid
	}
	edge := max(cfg.Width, cfg.Height, 1024)
	thumb := image.NewRGBA(image.Rect(0, 0, max(1, 1024*cfg.Width/edge), max(1, 1024*cfg.Height/edge)))
	draw.Draw(thumb, thumb.Bounds(), image.NewUniform(color.White), image.Point{}, draw.Src)
	draw.CatmullRom.Scale(thumb, thumb.Bounds(), img, img.Bounds(), draw.Over, nil)
	var buf bytes.Buffer
	if e := jpeg.Encode(&buf, thumb, &jpeg.Options{Quality: 90}); e != nil {
		return nil, invalid
	}
	return buf.Bytes(), nil
}
func (s *server) studio(m *http.ServeMux) {
	m.HandleFunc("GET /v1/skins", s.signed(s.gallery))
	m.HandleFunc("POST /v1/skins", s.signed(s.requestSkin))
	m.HandleFunc("POST /v1/skins/{id}/cancel", s.signed(s.cancelSkin))
	m.HandleFunc("POST /v1/worker/claim", s.worker(s.claim))
	m.HandleFunc("POST /v1/worker/tick", s.worker(s.heartbeat))
	m.HandleFunc("PUT /v1/worker/store/{id}/{kind}", s.worker(s.upload))
	m.HandleFunc("GET /v1/queue", func(w http.ResponseWriter, r *http.Request) { ok(w, s.forecast("")) })
}
func (s *server) requestSkin(w http.ResponseWriter, r *http.Request, p player) {
	if s.limit(w, "draw/"+p.ID, 30, 3600) || s.limit(w, "draws/"+addr(r), 60, 3600) {
		return
	}
	select {
	case s.imgSlots <- struct{}{}:
		defer func() { <-s.imgSlots }()
	default:
		problem(w, 503, "Please try again in a moment.")
		return
	}
	// Keep accepting the old client field so a cached form or older game can
	// still submit. Only the studio may select a skeleton for a new request.
	var q struct{ Request, Prompt, Rig, Lane, Reference, Offer string }
	if !parse(w, r, &q, base64Limit()) {
		return
	}
	original := q.Prompt
	q.Prompt = strings.Join(strings.Fields(q.Prompt), " ")
	if q.Prompt == "" {
		original = ""
	} else if len(original) > 4096 {
		original = q.Prompt
	}
	if q.Lane == "" {
		q.Lane = "free"
	}
	if q.Prompt == "" && q.Reference != "" {
		q.Prompt = imageOnlyPrompt
	}
	if utf8.RuneCountInString(q.Prompt) < 3 || utf8.RuneCountInString(q.Prompt) > 240 || strings.IndexFunc(q.Prompt, unicode.IsControl) >= 0 || !validID(q.Request, 32) || (q.Lane != "rapid" && q.Lane != "free") {
		bad(w, "Use a short character description (3–240 characters) or add a reference.")
		return
	}
	key := "p" + hash(p.ID + "/" + q.Request)[:32]
	var lane string
	if err := s.db.QueryRow("SELECT lane FROM skins WHERE id=? AND uid=?", key, p.ID).Scan(&lane); err == nil {
		s.skinReceipt(w, r, p, key)
		return
	} else if !errors.Is(err, sql.ErrNoRows) {
		internal(w, err)
		return
	}
	if q.Lane == "rapid" && !s.onSale(p.ID) {
		problem(w, 409, "Rapid generation is unavailable right now. You can still join the free queue.")
		return
	}
	if q.Lane == "rapid" && q.Offer != s.offer() {
		problem(w, 409, "The rapid offer changed. Refresh the studio to see the current price.")
		return
	}
	var ref []byte
	var err error
	if q.Reference != "" {
		ref, err = normalizeImage(q.Reference)
		if err != nil {
			bad(w, err.Error())
			return
		}
	}
	state, amount, queued := "queued", 0, s.sec()
	if q.Lane == "rapid" {
		state = "checkout"
		amount = s.cfg.Price
		queued = 0
	}
	photo := adminPhoto(ref)
	tx, err := s.db.BeginTx(r.Context(), nil)
	if err != nil {
		internal(w, err)
		return
	}
	defer tx.Rollback()
	res, err := tx.Exec(`INSERT INTO skins(id,uid,prompt,rig,lane,state,reference,created,queued,amount,price)
 SELECT ?,?,?,?,?,?,?,?,?,?,? WHERE
 (SELECT count(*) FROM skins WHERE state IN ('checkout','queued','working'))<500
 ON CONFLICT DO NOTHING`, key, p.ID, q.Prompt, automaticRig, q.Lane, state, ref, s.sec(), queued, amount, s.cfg.PriceID)
	if err != nil {
		internal(w, err)
		return
	}
	n, err := res.RowsAffected()
	if err == nil && n == 1 {
		_, err = tx.Exec(`INSERT INTO studio_inputs(skin,original,has_reference,photo) VALUES(?,?,?,?)`,
			key, original, len(ref) > 0, photo)
	}
	if err == nil {
		err = tx.Commit()
	}
	if err != nil {
		internal(w, err)
		return
	}
	if n == 0 {
		if s.db.QueryRow("SELECT lane FROM skins WHERE id=? AND uid=?", key, p.ID).Scan(&lane) != nil {
			var busy bool
			if s.db.QueryRow("SELECT EXISTS(SELECT 1 FROM skins WHERE uid=? AND state IN ('checkout','queued','working'))", p.ID).Scan(&busy) == nil && busy {
				problem(w, 409, "Finish or cancel your current request first.")
			} else {
				problem(w, 503, "The studio is at capacity. Please try again later.")
			}
			return
		}
	}
	s.skinReceipt(w, r, p, key)
}
func base64Limit() int64 { return int64(base64.StdEncoding.EncodedLen(maxReference) + 8192) }
func (s *server) skinReceipt(w http.ResponseWriter, r *http.Request, p player, key string) {
	var state string
	if e := s.db.QueryRow("SELECT state FROM skins WHERE id=? AND uid=?", key, p.ID).Scan(&state); e != nil {
		problem(w, 404, "Skin unavailable.")
		return
	}
	resp := obj{"id": key, "state": state}
	if state == "checkout" {
		redirect, e := s.checkout(r.Context(), p.ID, key)
		if e != nil {
			problem(w, 503, "Couldn’t reach checkout. Reopen your pending request to try again.")
			return
		}
		if redirect != "" {
			resp["url"] = redirect
		} else {
			// Stripe may have settled before a webhook reached the server.
			if e := s.db.QueryRow("SELECT state FROM skins WHERE id=? AND uid=?", key, p.ID).Scan(&state); e != nil {
				internal(w, e)
				return
			}
			resp["state"] = state
		}
	}
	ok(w, resp)
}
func (s *server) cancelSkin(w http.ResponseWriter, r *http.Request, p player) {
	key := r.PathValue("id")
	var lane, state string
	if e := s.db.QueryRow("SELECT lane,state FROM skins WHERE id=? AND uid=?", key, p.ID).Scan(&lane, &state); e != nil {
		problem(w, 404, "Job not found.")
		return
	}
	if state == "checkout" {
		if e := s.expirePayment(r.Context(), p.ID, key); e != nil {
			problem(w, 409, "Couldn’t confirm cancellation. Refresh to check the payment.")
			return
		}
		ok(w, obj{"ok": true})
		return
	}
	if state == "canceled" {
		ok(w, obj{"ok": true})
		return
	}
	if lane != "free" || (state != "queued" && state != "working") {
		problem(w, 409, "This request can no longer be canceled.")
		return
	}
	// Atomic with the worker’s claim and final delivery. Keep only the hash
	// of an existing lease so the exact worker can confirm a stop on retry.
	result, e := s.db.Exec(`UPDATE skins SET state='canceled',reference=NULL,finished=?,expires=0,
	 remaining=0,progress=0,label='',bundle='',portrait=''
	 WHERE id=? AND uid=? AND lane='free' AND state IN ('queued','working')`, s.sec(), key, p.ID)
	if e != nil {
		internal(w, e)
		return
	}
	if n, _ := result.RowsAffected(); n == 0 {
		problem(w, 409, "Your request has changed. Refresh to see it.")
		return
	}
	ok(w, obj{"ok": true})
}

type timing struct {
	Seconds int64 `json:"seconds"`
	Waiting int   `json:"waiting"`
	Online  bool  `json:"online"`
	Typical int64 `json:"typical"`
	Delayed bool  `json:"delayed,omitempty"`
}

func (s *server) estimate(lane string, ahead int64) timing {
	now := s.sec()
	base := int64(s.cfg.DefaultSeconds)
	if lane == "rapid" {
		base = int64(s.cfg.RapidSeconds)
	}
	var seen int64
	s.db.QueryRow("SELECT seen FROM workers WHERE lane=?", lane).Scan(&seen)
	var t timing
	t.Online = seen > 0 && now-seen <= 90
	t.Typical = base
	s.db.QueryRow(`SELECT CAST(COALESCE(avg(duration),?) AS INTEGER) FROM
  (SELECT finished-began AS duration FROM skins WHERE lane=? AND state='ready' AND attempts<=1 AND began>0 AND finished>=began+60 ORDER BY finished DESC LIMIT 12)`, base, lane).Scan(&t.Typical)
	t.Typical = max(60, t.Typical)
	t.Seconds = t.Typical
	var began, remaining, touched, seq int64
	if s.db.QueryRow("SELECT began,remaining,touched,seq FROM skins WHERE lane=? AND state='working' LIMIT 1", lane).Scan(&began, &remaining, &touched, &seq) == nil {
		left := max(60, t.Typical-(now-began))
		if remaining > 0 {
			left = max(30, remaining-(now-touched))
		}
		// A heartbeat renews the lease even when the renderer is stuck.
		// At the worker's 30 s floor (or no estimate) stop promising a
		// finish time for everyone behind an overdue job. Keep positions
		// and the numeric fields for older clients. A fresh estimate clears
		// the warning immediately, without touching the lease or progress.
		t.Delayed = t.Online && began > 0 && now-began >= t.Typical+300 && (remaining == 0 || left <= 30)
		if ahead == seq {
			t.Seconds = left
			return t
		}
		t.Seconds += left
		t.Waiting++
	}
	var n int
	s.db.QueryRow(`SELECT count(*) FROM skins WHERE lane=? AND state='queued'
 AND (?=0 OR (queued,seq)<(SELECT queued,seq FROM skins WHERE seq=?))`, lane, ahead, ahead).Scan(&n)
	t.Waiting += n
	t.Seconds += int64(n) * t.Typical
	return t
}
func (s *server) forecast(uid string) obj {
	return obj{"free": s.estimate("free", 0), "rapid": s.estimate("rapid", 0), "canPay": s.onSale(uid), "price": s.cfg.Price, "test": s.testMode(), "offer": s.offer()}
}
func (s *server) gallery(w http.ResponseWriter, r *http.Request, p player) {
	rows, e := s.db.Query(`SELECT seq,id,prompt,rig,lane,state,label,progress,title,bundle,portrait,created,ownership,reference IS NOT NULL,coalesce(g.grade,''),coalesce(g.animations,'')
 FROM skins s LEFT JOIN skin_grades g ON g.skin=s.id WHERE uid=? AND state!='canceled' AND ownership!='discarded' ORDER BY seq DESC LIMIT 80`, p.ID)
	if e != nil {
		internal(w, e)
		return
	}
	list := []obj{}
	var active int64
	var job obj
	for rows.Next() {
		var key, prompt, rig, lane, state, label, title, bundle, portrait, owned, grade, animations string
		var seq, created int64
		var progress float64
		var hasRef bool
		if e = rows.Scan(&seq, &key, &prompt, &rig, &lane, &state, &label, &progress, &title, &bundle, &portrait, &created, &owned, &hasRef, &grade, &animations); e != nil {
			break
		}
		v := obj{"id": key, "prompt": prompt, "rig": rig, "lane": lane, "state": state, "message": label, "progress": progress, "title": title, "digest": bundle, "portrait": portrait, "created": created, "ownership": owned, "hasReference": hasRef}
		if state == "ready" {
			showGrade(v, grade, animations)
		}
		if state == "checkout" && label == awaitingPayment {
			v["processing"] = true
		}
		list = append(list, v)
		if state == "queued" || state == "working" {
			active = seq
			job = v
		}
	}
	rows.Close()
	if e != nil {
		internal(w, e)
		return
	}
	if rows.Err() != nil {
		internal(w, rows.Err())
		return
	}
	if active > 0 {
		t := s.estimate(job["lane"].(string), active)
		job["position"] = t.Waiting + 1
		job["seconds"] = t.Seconds
		job["eta"] = s.sec() + t.Seconds
		job["online"] = t.Online
		if t.Delayed {
			job["delayed"] = true
		}
		var step, art, sha string
		if err := s.db.QueryRow("SELECT step,art,digest FROM previews WHERE skin=?", job["id"]).Scan(&step, &art, &sha); err == nil {
			job["step"] = step
			if sha != "" {
				job["art"] = art
				job["preview"] = sha
			}
		}
	}
	ok(w, obj{"skins": list, "queue": s.forecast(p.ID)})
}
