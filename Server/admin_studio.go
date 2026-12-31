package main

import (
	"bytes"
	"context"
	"encoding/json"
	"image/jpeg"
	"net/http"
	"slices"
	"strconv"
	"strings"
)

// These are measurements, not arbitrary text from the artist, worker logs,
// filenames or the repair model. Discard unrecognized values on both paths.
type studioReport struct {
	Policy   bool     `json:"policy,omitempty"`
	Step     string   `json:"step,omitempty"`
	Rig      string   `json:"rig,omitempty"`
	Failure  string   `json:"failure,omitempty"`
	Revision int      `json:"revision,omitempty"`
	Meshes   int      `json:"meshes,omitempty"`
	Films    int      `json:"films,omitempty"`
	Planned  int      `json:"planned,omitempty"`
	Tracked  int      `json:"tracked,omitempty"`
	Phase    string   `json:"phase,omitempty"`
	Local    []string `json:"local,omitempty"`
	Astra    []string `json:"astra,omitempty"`
	Checks   []string `json:"checks,omitempty"`
}

const interventions = "retry_saved wider_view spaced_view new_sculpt open_pose clear_face forward_hold low_hold fold_margin swing_side swing_arc texture_budget cannot_repair"

func onlyStudio(v, options string) string {
	if slices.Contains(strings.Fields(options), v) {
		return v
	}
	return ""
}
func studioLabels(in []string, set string) []string {
	var out []string
	for _, k := range in {
		if onlyStudio(k, set) != "" && !slices.Contains(out, k) {
			out = append(out, k)
		}
		if len(out) >= 8 {
			break
		}
	}
	return out
}
func (v studioReport) clean() studioReport {
	v.Step = onlyStudio(v.Step, "queue setup concept mesh rig samples reader camera video film face track finish review repair export ready")
	v.Rig = onlyStudio(v.Rig, "biped radial ray quadruped crawler hover serpent")
	v.Failure = onlyStudio(v.Failure, "rig eyes swing swing_arc motion concept size tool unknown")
	v.Phase = onlyStudio(v.Phase, "assess running exhausted recovered")
	v.Revision = max(0, min(v.Revision, 99999))
	v.Meshes = max(0, min(v.Meshes, 32))
	v.Films = max(0, min(v.Films, 256))
	v.Planned = max(0, min(v.Planned, 256))
	v.Tracked = max(0, min(v.Tracked, 256))
	v.Local = studioLabels(v.Local, interventions)
	v.Astra = studioLabels(v.Astra, interventions)
	v.Checks = studioLabels(v.Checks, "frame_cut feet_fused split_subject no_subject head endpoint socket skeleton weights length floor surface seams stretch shaft_clearance head_clearance impact elbow grip hand tracking contact arc joint_step_deg joint_speed_deg_s rear_grip_cm skin_clearance_cm gun_face_cm slip torso travel loop wraps shoulder step free_hand clearance pose samples fk_error_cm compressed_edge_p01 stretched_edge_p99 loop_join_deg lowest_cm foot_slide_cm foot_step_cm foot_gap_cm gun_floor_cm gun_accel_cm_per_60hz_step2 front_grip_cm gaze_offset_deg palm_gap_cm palm_depth_cm eye_coverage")
	return v
}

func (s *server) noteStudio(key, lane, secret string, now int64, v studioReport) error {
	buf, err := json.Marshal(v.clean())
	if err != nil {
		return err
	}
	_, err = s.db.Exec(`INSERT INTO studio_reports(skin,report) SELECT id,? FROM skins
        WHERE id=? AND lane=? AND lease=? AND state='working' AND expires>?
        ON CONFLICT(skin) DO UPDATE SET report=excluded.report WHERE report!=excluded.report`,
		string(buf), key, lane, secret, now)
	return err
}

// An optional 5 x 4 contact sheet from fitted bone tracks. The admin player
// advances frames on a canvas. No raw video, character binary or uploaded photo.
func (s *server) storeReel(w http.ResponseWriter, r *http.Request, lane, key, secret string, raw []byte) {
	clip := onlyStudio(r.Header.Get("X-PK-Clip"), "idle walk run sprint swing down reload jump")
	cfg, err := jpeg.DecodeConfig(bytes.NewReader(raw))
	if clip == "" || err != nil || cfg.Width != 1280 || cfg.Height != 1024 {
		bad(w, "Invalid review sheet.")
		return
	}
	im, err := jpeg.Decode(bytes.NewReader(raw))
	if err != nil {
		bad(w, "Invalid review sheet.")
		return
	}
	var buf bytes.Buffer
	if err = jpeg.Encode(&buf, im, &jpeg.Options{Quality: 90}); err != nil {
		internal(w, err)
		return
	}
	res, err := s.db.Exec(`INSERT INTO studio_reports(skin,reel,clip) SELECT id,?,? FROM skins
        WHERE id=? AND lane=? AND lease=? AND state='working' AND expires>?
        ON CONFLICT(skin) DO UPDATE SET reel=excluded.reel,clip=excluded.clip`,
		buf.Bytes(), clip, key, lane, secret, s.sec())
	if err != nil {
		internal(w, err)
		return
	}
	if n, _ := res.RowsAffected(); n != 1 {
		problem(w, 409, "Inactive lease.")
		return
	}
	ok(w, obj{"ok": true})
}

func (s *server) adminStudio(w http.ResponseWriter, r *http.Request) {
	seq, err := strconv.ParseInt(r.PathValue("seq"), 10, 64)
	if err != nil || seq <= 0 {
		problem(w, 404, "No such request.")
		return
	}
	var name, title, prompt, lane, state, label, owned, raw, phase, art, clip, grade, animations string
	var created, queued, started, finished, touched int64
	var progress float64
	var remaining, attempts int
	var portrait, thumb, reel bool
	e := s.db.QueryRowContext(r.Context(), `SELECT u.username,k.title,k.prompt,k.lane,k.state,k.label,k.ownership,
        k.created,k.queued,k.began,k.finished,k.touched,k.progress,k.remaining,k.attempts,length(k.portrait)=64,
        coalesce(d.report,'{}'),coalesce(p.step,d.step,''),coalesce(p.art,d.art,''),
        coalesce(length(p.thumb),length(d.thumb),0)>0, coalesce(length(d.reel),0)>0,coalesce(d.clip,''),coalesce(g.grade,''),coalesce(g.animations,'')
        FROM admin_skins k LEFT JOIN skin_grades g ON g.skin=k.id JOIN users u ON u.id=k.uid LEFT JOIN studio_reports d ON d.skin=k.id
        LEFT JOIN previews p ON p.skin=k.id WHERE k.ownership!='discarded' AND k.seq=?`, seq).Scan(&name, &title, &prompt, &lane, &state, &label, &owned,
		&created, &queued, &started, &finished, &touched, &progress, &remaining, &attempts, &portrait, &raw, &phase, &art, &thumb, &reel, &clip, &grade, &animations)
	if e != nil {
		problem(w, 404, "No such request.")
		return
	}
	v := studioReport{}
	if json.Unmarshal([]byte(raw), &v) != nil {
		v = studioReport{}
	}
	if v.Step == "" {
		v.Step = phase
	}
	data := obj{"seq": seq, "name": name, "title": title, "description": prompt, "lane": lane, "state": state,
		"stage": label, "created": created, "queued": queued, "began": started, "finished": finished, "touched": touched,
		"progress": progress, "remaining": remaining, "attempts": attempts, "report": v.clean(), "asOf": s.sec()}
	id := strconv.FormatInt(seq, 10)
	if state != "canceled" {
		inputs, err := s.studioInputs(r.Context(), seq)
		if err != nil {
			internal(w, err)
			return
		}
		data["inputs"] = inputs
	}
	if state == "ready" {
		data["ownership"] = owned
		showGrade(data, grade, animations)
		if portrait {
			data["image"] = "/v1/admin/portrait/" + id
		}
	} else if thumb && state != "canceled" {
		data["image"] = "/v1/admin/studio/" + id + "/preview?v=" + strconv.FormatInt(touched, 10)
		data["art"] = onlyStudio(art, "concept bind")
	}
	if reel && state != "canceled" {
		data["reel"] = "/v1/admin/studio/" + id + "/reel"
		data["clip"] = onlyStudio(clip, "idle walk run sprint swing down reload jump")
	}
	ok(w, data)
}

func (s *server) adminArt(w http.ResponseWriter, r *http.Request) {
	seq, err := strconv.ParseInt(r.PathValue("seq"), 10, 64)
	kind := r.PathValue("art")
	if err == nil && seq > 0 && (kind == "reference" || kind == "sketch" || kind == "earlier") {
		s.serveInput(w, r, seq, kind)
		return
	}
	if err != nil || seq <= 0 || (kind != "preview" && kind != "reel") {
		problem(w, 404, "Preview unavailable.")
		return
	}
	var img []byte
	if s.db.QueryRowContext(r.Context(), `SELECT CASE WHEN ?='reel' THEN d.reel ELSE coalesce(p.thumb,d.thumb) END
       FROM admin_skins k LEFT JOIN studio_reports d ON d.skin=k.id LEFT JOIN previews p ON p.skin=k.id
       WHERE k.seq=? AND k.state IN ('working','queued','ready','failed','refunded')`, kind, seq).Scan(&img) != nil || len(img) == 0 {
		problem(w, 404, "Preview unavailable.")
		return
	}
	mime := "image/png"
	if kind == "reel" {
		mime = "image/jpeg"
	}
	w.Header().Set("Content-Type", mime)
	w.Header().Set("X-Content-Type-Options", "nosniff")
	w.Write(img)
}

// Count the most recently requested 100 designs with an initial outcome.
// A manual retry keeps its original slot even while the new attempt is in
// flight. The latest retry outcome is measured separately, once per design.
func (s *server) adminRepairs(ctx context.Context) (obj, error) {
	rows, err := s.db.QueryContext(ctx, `SELECT k.state,r.skin IS NOT NULL,coalesce(r.initial,d.report,'{}'),coalesce(g.grade,'')
      FROM admin_skins k LEFT JOIN studio_retries r ON k.id=r.skin
      LEFT JOIN studio_reports d ON k.id=d.skin AND r.skin IS NULL
      LEFT JOIN skin_grades g ON g.skin=k.id
      WHERE k.state IN ('ready','failed','refunded') OR r.skin IS NOT NULL
      ORDER BY k.seq DESC LIMIT 100`)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	var seen, eligible, local, handed, unresolved int
	var rescued, retriedFailed, pending, canceled, normal, imperfect int
	for rows.Next() {
		var state, raw, grade string
		var retried bool
		if err := rows.Scan(&state, &retried, &raw, &grade); err != nil {
			return nil, err
		}
		seen++
		// Lifetime trial results do not change the grade of the delivery.
		// A later successful retry counts here but stays failed in the first pass.
		if state == "ready" {
			if grade == "imperfect" {
				imperfect++
			} else {
				normal++
			}
		}
		if retried {
			switch state {
			case "ready":
				rescued++
			case "failed", "refunded":
				retriedFailed++
			case "canceled":
				canceled++
			default:
				pending++
			}
			state = "failed"
		}
		var r studioReport
		if json.Unmarshal([]byte(raw), &r) != nil || r.Revision < 89 || r.Policy {
			continue
		}
		r = r.clean()
		if state == "ready" {
			if r.Phase == "" && len(r.Local) == 0 && len(r.Astra) == 0 {
				eligible++
				continue
			}
			if r.Phase != "recovered" {
				continue
			}
			if slices.Contains(r.Astra, "cannot_repair") && (r.Revision < 123 || grade == "" ||
				r.Astra[len(r.Astra)-1] != "cannot_repair") {
				continue
			}
			if len(r.Astra) > 0 {
				handed++
			} else if len(r.Local) > 0 {
				local++
			} else {
				continue
			}
		} else {
			if r.Phase != "exhausted" || len(r.Astra) == 0 || r.Astra[len(r.Astra)-1] != "cannot_repair" {
				continue
			}
			unresolved++
			handed++
		}
		eligible++
	}
	return obj{"seen": seen, "eligible": eligible, "local": local, "handed": handed, "unresolved": unresolved,
		"delivered": obj{"normal": normal, "imperfect": imperfect},
		"retries":   obj{"recovered": rescued, "failed": retriedFailed, "pending": pending, "canceled": canceled}}, rows.Err()
}
