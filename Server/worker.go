package main

import (
	"bytes"
	"compress/zlib"
	"database/sql"
	"encoding/binary"
	"errors"
	"image/png"
	"io"
	"math"
	"net/http"
	"strings"
	"unicode"
	"unicode/utf8"
)

type workerAction func(http.ResponseWriter, *http.Request, string)

func (s *server) worker(f workerAction) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		lane := ""
		a := r.Header.Get("Authorization")
		if len(s.cfg.FreeKey) >= 32 && equal(a, "Bearer "+s.cfg.FreeKey) {
			lane = "free"
		}
		if len(s.cfg.RapidKey) >= 32 && equal(a, "Bearer "+s.cfg.RapidKey) {
			lane = "rapid"
		}
		if lane == "" {
			problem(w, 403, "Worker authorization required.")
			return
		}
		// The key authenticates the lane. A separate protocol marker keeps
		// older, co-hosted workers from re-opening sales after a restart.
		// They can finish existing receipts without advertising capacity.
		if lane == "rapid" && !admittedRapid(r) {
			f(w, r, lane)
			return
		}
		if _, err := s.db.Exec("INSERT INTO workers(lane,seen) VALUES(?,?) ON CONFLICT(lane) DO UPDATE SET seen=excluded.seen", lane, s.sec()); err != nil {
			internal(w, err)
			return
		}
		f(w, r, lane)
	}
}

// A lost connection, wrong queue or expired lease must never stop a render.
// Only the matching free reservation can learn that its owner canceled it.
func (s *server) canceledLease(w http.ResponseWriter, lane, key, secret string) bool {
	if lane != "free" || key == "" || secret == "" {
		return false
	}
	var canceled bool
	err := s.db.QueryRow(`SELECT EXISTS(SELECT 1 FROM skins
	 WHERE id=? AND lane='free' AND state='canceled' AND lease=?)`, key, secret).Scan(&canceled)
	if err != nil {
		internal(w, err)
		return true
	}
	if canceled {
		reply(w, http.StatusConflict, obj{"code": "canceled", "id": key, "error": "Request canceled."})
	}
	return canceled
}

func admittedRapid(r *http.Request) bool {
	role := r.Header.Get("X-PK-Worker")
	return role == "dedicated-rapid" || role == "hybrid-rapid"
}

func (s *server) claim(w http.ResponseWriter, r *http.Request, lane string) {
	var q struct{ ID, Lease string }
	if !parse(w, r, &q, 512) {
		return
	}
	secret := id(32)
	var key, prompt, rig string
	var ref []byte
	now := s.sec()
	var row *sql.Row
	// A short reconnect keeps its lease. After an outage, rotate it on
	// the oldest eligible request, even before periodic cleanup runs.
	resuming := q.ID != "" && validID(q.Lease, 64)
	if lane == "rapid" && !resuming && !admittedRapid(r) {
		problem(w, http.StatusConflict, "An approved rapid studio is required.")
		return
	}
	if resuming {
		row = s.db.QueryRow(`UPDATE skins SET expires=? WHERE lane=? AND state='working'
   AND id=? AND lease=? AND expires>? RETURNING id,prompt,rig,reference`, now+180, lane, q.ID, hash(q.Lease), now)
		if e := row.Scan(&key, &prompt, &rig, &ref); e == nil {
			secret = q.Lease
		} else if !errors.Is(e, sql.ErrNoRows) {
			internal(w, e)
			return
		}
	}
	var e error
	if key == "" {
		if _, e = s.db.Exec(requeueLapsed, now); e != nil {
			internal(w, e)
			return
		}
		// Selection and transition are one statement. A journal cannot
		// claim a different job, bypass FIFO, or supersede a live worker.
		row = s.db.QueryRow(`UPDATE skins SET state='working',began=CASE WHEN began=0 THEN ? ELSE began END,
   lease=?,expires=?,touched=?,attempts=attempts+1,
   label=CASE WHEN attempts=0 THEN 'Preparing your character' ELSE 'Resuming your character' END
   WHERE seq=(SELECT seq FROM skins WHERE lane=? AND state='queued' AND expires<=? ORDER BY queued,seq LIMIT 1)
   AND NOT EXISTS (SELECT 1 FROM skins WHERE lane=? AND state='working')
   AND (? OR (id=? AND lease=?))
   RETURNING id,prompt,rig,reference`, now, hash(secret), now+180, now, lane, now, lane, !resuming, q.ID, hash(q.Lease))
		e = row.Scan(&key, &prompt, &rig, &ref)
	}
	if errors.Is(e, sql.ErrNoRows) {
		if resuming {
			if s.canceledLease(w, lane, q.ID, hash(q.Lease)) {
				return
			}
			// The final acknowledgement may have been lost. Authorize
			// local input cleanup only for the exact settled reservation.
			var settled bool
			err := s.db.QueryRow(`SELECT EXISTS(SELECT 1 FROM skins WHERE lane=? AND id=? AND lease=?
				AND state IN ('ready','failed','refunded'))`, lane, q.ID, hash(q.Lease)).Scan(&settled)
			if err != nil {
				internal(w, err)
				return
			}
			if settled {
				ok(w, obj{"job": nil, "settled": q.ID, "poll": 0})
				return
			}
		}
		ok(w, obj{"job": nil, "poll": 12})
		return
	}
	if e != nil {
		internal(w, e)
		return
	}
	job := obj{"id": key, "prompt": prompt, "rig": rig, "reference": ref, "lease": secret, "lane": lane}
	// A reviewed free retry can reuse its first generated thumbnail, even
	// after the full-size work files expire. Never substitute it for a player
	// upload or release it to a different job, the paid lane or a new request.
	if lane == "free" && len(ref) == 0 {
		var sketch []byte
		var sha string
		err := s.db.QueryRowContext(r.Context(), `SELECT i.earlier,i.earlier_sha
    FROM studio_inputs i JOIN studio_retries h ON i.skin=h.skin
    JOIN skins k ON k.id=i.skin WHERE i.skin=? AND k.lease=? AND k.state='working'
    AND k.lane='free' AND k.amount=0 AND k.reference IS NULL
    AND coalesce(json_extract(h.initial,'$.policy'),0)=0
    AND length(i.earlier) BETWEEN 32 AND 2097152`, key, hash(secret)).Scan(&sketch, &sha)
		if err == nil && digest(sketch) == sha {
			job["retrySketch"] = sketch
		}
	}
	ok(w, obj{"job": job, "poll": 12, "studio": 1})
}
func cleanText(v string, n int) string {
	v = strings.Join(strings.Fields(v), " ")
	if utf8.RuneCountInString(v) > n || strings.IndexFunc(v, unicode.IsControl) >= 0 {
		return ""
	}
	return v
}

// Only prewritten explanations cross the worker boundary. A traceback or
// private job description is never suitable text for a player-facing label.
func failureLabel(lane, step string) string {
	if lane == "rapid" {
		return "Generation failed. A refund is pending."
	}
	switch step {
	case "rig":
		return "We couldn’t fit the skeleton. Try a pose with clear space between the limbs and body."
	case "swing_arc":
		return "We couldn’t track a full hammer swing after checking the alternate takes."
	case "swing":
		return "We couldn’t fit the hammer swing to this character. A pose with more space around the tool may help."
	case "eyes":
		return "We couldn’t place the eyes. Try a clearer face or a closed helmet."
	case "concept":
		return "We couldn’t use this design. Try describing an original, fully clothed character."
	case "motion":
		return "The animation still missed a movement check after automatic repairs."
	case "size":
		return "The skin was too large for multiplayer. Try fewer accessories."
	}
	return "The studio couldn’t finish this skin. You can try again with the same prompt."
}

func (s *server) heartbeat(w http.ResponseWriter, r *http.Request, lane string) {
	var q struct {
		ID, Lease, State, Title, Message, Step string
		Grade                                  string
		AffectedAnimations                     []string
		Progress                               float64
		Seconds                                int
		Studio                                 *studioReport
	}
	if !parse(w, r, &q, 4096) {
		return
	}
	if !validID(q.Lease, 64) || q.Seconds < 0 || q.Seconds > 86400 || math.IsNaN(q.Progress) || q.Progress < 0 || q.Progress > 1 {
		bad(w, "Invalid progress.")
		return
	}
	if !validGrade(q.Grade, q.AffectedAnimations) || (q.State != "ready" && (q.Grade != "" || len(q.AffectedAnimations) != 0)) {
		bad(w, "Invalid skin grade.")
		return
	}
	now := s.sec()
	secret := hash(q.Lease)
	if q.Studio != nil && (q.State == "working" || q.State == "failed" || q.State == "ready") {
		if err := s.noteStudio(q.ID, lane, secret, now, *q.Studio); err != nil {
			internal(w, err)
			return
		}
	}
	var result sql.Result
	var e error
	switch q.State {
	case "working":
		result, e = s.db.Exec(`UPDATE skins SET progress=max(progress,?),remaining=?,label=?,touched=?,expires=?
   WHERE id=? AND lane=? AND lease=? AND state='working' AND expires>?`, q.Progress, q.Seconds, cleanText(q.Message, 155), now, now+180, q.ID, lane, secret, now)
	case "deferred":
		// Azure outages are infrastructure delays. Keep the original
		// priority, private inputs, progress and payment while letting the
		// next eligible skin work. A stale lease cannot postpone another.
		if q.Step != "repair" || q.Seconds < 1 || q.Seconds > 600 {
			bad(w, "Invalid repair delay.")
			return
		}
		result, e = s.db.Exec(`UPDATE skins SET state='queued',expires=?,remaining=0,touched=?,label='Waiting for automatic repairs'
          WHERE id=? AND lane=? AND lease=? AND state='working' AND expires>?`,
			now+int64(q.Seconds), now, q.ID, lane, secret, now)
	case "ready":
		title := cleanText(q.Title, 32)
		if title == "" {
			bad(w, "Invalid skin title.")
			return
		}
		result, e = s.completeSkin(q.ID, lane, secret, title, q.Grade, q.AffectedAnimations, now)
	case "failed":
		reason := failureLabel(lane, q.Step)
		result, e = s.db.Exec(`UPDATE skins SET state='failed',label=?,reference=NULL,finished=?
   WHERE id=? AND lane=? AND lease=? AND state='working' AND expires>?`, reason, now, q.ID, lane, secret, now)
	default:
		bad(w, "Invalid worker state.")
		return
	}
	if e != nil {
		internal(w, e)
		return
	}
	if n, _ := result.RowsAffected(); n != 1 {
		if s.canceledLease(w, lane, q.ID, secret) {
			return
		}
		var saved string
		target := q.State
		if target == "deferred" {
			target = "queued"
		}
		if s.db.QueryRow("SELECT state FROM skins WHERE id=? AND lane=? AND lease=?", q.ID, lane, secret).Scan(&saved) != nil || saved != target || q.State == "working" {
			problem(w, 409, "Inactive lease or incomplete uploads.")
			return
		}
	}
	if q.State == "working" && validStep(q.Step) {
		// The lease check covers an intervening stop, resume or cancellation.
		_, e = s.db.Exec(`INSERT INTO previews (skin,step)
			SELECT id,? FROM skins WHERE id=? AND state='working' AND lane=? AND lease=? AND expires>?
			ON CONFLICT(skin) DO UPDATE SET step=excluded.step WHERE previews.step!=excluded.step`, q.Step, q.ID, lane, secret, s.sec())
		if e != nil {
			internal(w, e)
			return
		}
	}
	ok(w, obj{"ok": true})
}

// The trusted worker uploads only the game's compressed skin format, never
// game code or arbitrary files. Unreal validates all mesh and track data again.
func validSkin(key string, raw []byte) bool {
	if len(raw) < 1024 || len(key) != 33 || (string(raw[:4]) != "PNS5" && string(raw[:4]) != "PNS6" && string(raw[:4]) != "PNS7") {
		return false
	}
	n := int64(binary.LittleEndian.Uint32(raw[4:8]))
	if n < 1024 || n > 80<<20 {
		return false
	}
	src := bytes.NewReader(raw[8:])
	z, e := zlib.NewReader(src)
	if e != nil {
		return false
	}
	defer z.Close()
	var head [37]byte
	if _, e := io.ReadFull(z, head[:]); e != nil || binary.LittleEndian.Uint32(head[:4]) != 33 || string(head[4:]) != key {
		return false
	}
	rest, e := io.Copy(io.Discard, io.LimitReader(z, n-36))
	return e == nil && rest+37 == n && src.Len() == 0
}
func (s *server) upload(w http.ResponseWriter, r *http.Request, lane string) {
	key, kind := r.PathValue("id"), r.PathValue("kind")
	cap := int64(2 << 20)
	if kind == "skin" {
		cap = 44 << 20
	} else if kind == "concept" || kind == "bind" || kind == "sketch" {
		cap = 12 << 20
	} else if kind != "portrait" && kind != "reel" {
		bad(w, "Invalid asset.")
		return
	}
	secret := hash(r.Header.Get("X-PK-Lease"))
	var one int
	if s.db.QueryRow("SELECT 1 FROM skins WHERE id=? AND lane=? AND lease=? AND state='working' AND expires>?", key, lane, secret, s.sec()).Scan(&one) != nil {
		if s.canceledLease(w, lane, key, secret) {
			return
		}
		problem(w, 409, "Inactive lease.")
		return
	}
	raw, e := io.ReadAll(http.MaxBytesReader(w, r.Body, cap))
	if e != nil {
		bad(w, "Oversized asset.")
		return
	}
	if kind == "reel" {
		s.storeReel(w, r, lane, key, secret, raw)
		return
	}
	suffix := ".png"
	if kind == "skin" {
		if !validSkin(key, raw) {
			bad(w, "Invalid game bundle.")
			return
		}
		suffix = ".pns"
	} else {
		cfg, e := png.DecodeConfig(bytes.NewReader(raw))
		if e != nil || cfg.Width > 2048 || cfg.Height > 2048 || cfg.Width < 16 || cfg.Height < 16 {
			bad(w, "Invalid portrait.")
			return
		}
		if kind == "concept" || kind == "bind" || kind == "sketch" {
			s.storePreview(w, r, lane, key, secret, kind, raw)
			return
		}
		if _, e = png.Decode(bytes.NewReader(raw)); e != nil {
			bad(w, "Unreadable portrait.")
			return
		}
	}
	sha := digest(raw)
	// Do not retire a shared portrait between its PUT and the reference write.
	s.media.Lock()
	defer s.media.Unlock()
	resp, e := s.store(r.Context(), "PUT", kind+"/"+sha+suffix, raw, "")
	if e != nil {
		problem(w, 502, "Storage unavailable.")
		return
	}
	defer resp.Body.Close()
	if resp.StatusCode != 201 {
		problem(w, 502, "Storage rejected upload.")
		return
	}
	set := "UPDATE skins SET portrait=?,expires=?"
	if kind == "skin" {
		set = "UPDATE skins SET bundle=?,expires=?"
	}
	res, e := s.db.Exec(set+" WHERE id=? AND lane=? AND lease=? AND state='working' AND expires>?", sha, s.sec()+180, key, lane, secret, s.sec())
	if e != nil {
		internal(w, e)
		return
	}
	if n, _ := res.RowsAffected(); n != 1 {
		if s.canceledLease(w, lane, key, secret) {
			return
		}
		problem(w, 409, "Inactive lease.")
		return
	}
	ok(w, obj{"digest": sha})
}
