package main

import (
	"context"
	"database/sql"
	"encoding/json"
	"net/http"
	"path/filepath"
	"slices"
	"sort"
	"strconv"
	"strings"
	"time"
)

// The game, the browser and the worker have different credentials. An
// administrator's game token must never grant the browser's reporting access.
func (s *server) isAdmin(p player) bool {
	return validID(s.cfg.AdminUser, 32) && p.ID == s.cfg.AdminUser
}
func (s *server) webSession(r *http.Request, uid string) bool {
	c, err := r.Cookie(cookieName)
	if err != nil || !validID(c.Value, 64) || r.Header.Get("Authorization") != "" {
		return false
	}
	var ok bool
	err = s.db.QueryRowContext(r.Context(), "SELECT EXISTS(SELECT 1 FROM sessions WHERE hash=? AND uid=? AND kind='web' AND expires>?)", hash(c.Value), uid, s.sec()).Scan(&ok)
	return err == nil && ok
}

func (s *server) adminOnly(page bool, f http.HandlerFunc) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Cache-Control", "private, no-store")
		w.Header().Set("Vary", "Cookie")
		w.Header().Set("X-Robots-Tag", "noindex, nofollow")
		w.Header().Set("Cross-Origin-Resource-Policy", "same-origin")
		p := s.session(r)
		if p.ID == "" {
			if page {
				http.Redirect(w, r, "/login?next=admin", http.StatusSeeOther)
			} else {
				problem(w, http.StatusUnauthorized, "Log in to continue.")
			}
			return
		}
		if !s.isAdmin(p) || !s.webSession(r, p.ID) {
			if page {
				http.Error(w, "This page is only available to the PromptKnight administrator.", http.StatusForbidden)
			} else {
				problem(w, http.StatusForbidden, "Admin access required.")
			}
			return
		}
		f(w, r)
	}
}

func (s *server) adminRoutes(m *http.ServeMux) {
	m.HandleFunc("GET /admin", s.adminOnly(true, func(w http.ResponseWriter, r *http.Request) {
		http.ServeFile(w, r, filepath.Join(s.cfg.Web, "admin.html"))
	}))
	m.HandleFunc("GET /v1/admin", s.adminOnly(false, s.adminView))
	m.HandleFunc("POST /v1/admin/account-kind", s.adminOnly(false, s.adminAccountKind))
	m.HandleFunc("GET /v1/admin/studio/{seq}", s.adminOnly(false, s.adminStudio))
	m.HandleFunc("GET /v1/admin/studio/{seq}/{art}", s.adminOnly(false, s.adminArt))
	// Only generated portraits use the asset store. Input thumbnails stay private.
	m.HandleFunc("GET /v1/admin/portrait/{seq}", s.adminOnly(false, func(w http.ResponseWriter, r *http.Request) {
		n, err := strconv.ParseInt(r.PathValue("seq"), 10, 64)
		var image string
		if err != nil || n <= 0 || s.db.QueryRowContext(r.Context(), "SELECT portrait FROM admin_skins WHERE seq=? AND state='ready'", n).Scan(&image) != nil || !validID(image, 64) {
			problem(w, 404, "Portrait unavailable.")
			return
		}
		s.pipe(w, r, "portrait/"+image+".png", image, "image/png", "", 0)
	}))
}

type matchView struct {
	games     []obj
	online    map[string]string
	connected int
}

// Only take a small copy while holding the matchmaking lock. Never serialize
// reservations or member records here. They include transport credentials.
func (l *lobby) adminLive(now int64, tests map[string]bool) matchView {
	l.Lock()
	defer l.Unlock()
	v := matchView{games: []obj{}, online: map[string]string{}}
	for uid, seen := range l.seen {
		if !tests[uid] && seen+25 >= now {
			v.online[uid] = "website"
		}
	}
	for uid, seen := range l.game {
		if !tests[uid] && seen+25 >= now {
			v.online[uid] = "game"
		}
	}
	for uid, p := range l.activity {
		if tests[uid] || p.seen+25 < now || l.current[uid] != nil || p.mode == "" {
			continue
		}
		v.online[uid] = "match"
		v.connected++
		v.games = append(v.games, obj{"started": p.started, "status": p.phase, "seats": []obj{{"name": p.name, "status": "connected", "team": 0, "skin": ""}},
			"connected": 1, "mode": p.mode, "field": p.field, "alive": p.alive})
	}
	for _, m := range l.matches {
		if m.closed != 0 {
			continue
		}
		roster := []obj{}
		connected := 0
		for i, r := range m.seats {
			if tests[r.ID] || r.left || (i == 0 && m.hostRetired) {
				continue
			}
			status := "joining"
			if m.peers[i] != nil {
				status = "connected"
				connected++
			} else if r.lostAt != 0 {
				status = "reconnecting"
			}
			v.online[r.ID] = "match"
			roster = append(roster, obj{"name": r.Name, "party": r.Party, "team": r.Team, "observer": r.Observer, "status": status, "skin": r.Skin, "host": i == 0})
		}
		if len(roster) == 0 {
			continue
		}
		v.connected += connected
		stage := "forming"
		if m.ready && connected > 0 {
			stage = "live"
		} else if m.ready {
			stage = "connecting"
		}
		game := obj{"started": m.start, "status": stage, "seats": roster, "connected": connected, "mode": "Multiplayer"}
		if p, ok := l.activity[m.seats[0].ID]; ok && p.seen+25 >= now && p.mode == "" && p.seen >= m.start {
			game["status"], game["field"], game["alive"] = p.phase, p.field, p.alive
		}
		v.games = append(v.games, game)
	}
	sort.SliceStable(v.games, func(i, j int) bool { return v.games[i]["started"].(int64) > v.games[j]["started"].(int64) })
	return v
}

const adminSize = 24

func (s *server) adminView(w http.ResponseWriter, r *http.Request) {
	if s.limit(w, "admin/"+s.cfg.AdminUser, 120, 60) {
		return
	}
	ctx, cancel := context.WithTimeout(r.Context(), 4*time.Second)
	defer cancel()
	query := r.URL.Query()
	q := strings.ToLower(strings.TrimSpace(query.Get("q")))
	page, err := strconv.Atoi(query.Get("page"))
	if query.Get("page") == "" {
		page, err = 1, nil
	}
	view := query.Get("view")
	if view == "" {
		view = "players"
	}
	filter := query.Get("filter")
	if err != nil || page < 1 || page > 1000000 || len(q) > 200 || !slices.Contains([]string{"players", "games", "skins", "queue", "failed", "weapons"}, view) {
		bad(w, "Unknown admin view.")
		return
	}
	now := s.sec()
	tests, err := s.adminTestAccounts(ctx)
	if err != nil {
		internal(w, err)
		return
	}
	live := s.lobby.adminLive(now, tests)
	var players, ready, requests, failed int
	if err = s.db.QueryRowContext(ctx, "SELECT (SELECT count(*) FROM admin_players), (SELECT count(*) FROM admin_skins WHERE state='ready' AND ownership!='discarded'), (SELECT count(*) FROM admin_skins WHERE ownership!='discarded'), (SELECT count(*) FROM admin_skins WHERE state IN ('failed','refunded'))").Scan(&players, &ready, &requests, &failed); err != nil {
		internal(w, err)
		return
	}
	var jobs, running int
	if err = s.db.QueryRowContext(ctx, "SELECT count(*),count(*) FILTER (WHERE state='working') FROM admin_skins WHERE state IN ('queued','working')").Scan(&jobs, &running); err != nil {
		internal(w, err)
		return
	}
	stats := obj{"players": players, "online": len(live.online), "games": len(live.games), "connected": live.connected, "ready": ready, "requests": requests, "originals": len(stock), "queue": jobs, "running": running, "failed": failed}
	data := obj{"asOf": now, "stats": stats, "view": view, "size": adminSize, "admin": s.session(r).Name}
	switch view {
	case "weapons":
		days, mode, build := query.Get("days"), query.Get("mode"), query.Get("build")
		if !slices.Contains([]string{"", "1", "7", "30", "0"}, days) || !slices.Contains([]string{"", "solo", "party"}, mode) || (build != "" && !weaponBuild.MatchString(build)) {
			bad(w, "Unknown balance filter.")
			return
		}
		if days == "" {
			days = "7"
		}
		d, _ := strconv.Atoi(days)
		err = s.adminWeapons(ctx, now, d, mode, build, data)
	case "players":
		err = s.adminPlayers(ctx, live, q, filter, page, data)
	case "failed":
		if filter != "" && filter != "failed" && filter != "refunded" {
			bad(w, "Unknown status.")
			return
		}
		if filter == "" {
			filter = "failures"
		}
		data["repairs"], err = s.adminRepairs(ctx)
		if err == nil {
			err = s.adminSkins(ctx, q, filter, page, query.Get("creator") == "1", data)
		}
	case "skins":
		err = s.adminSkins(ctx, q, filter, page, query.Get("creator") == "1", data)
	case "games":
		// A player's portrait can be shown without forwarding their proof or skin key.
		err = s.adminRosters(ctx, live.games)
		data["rows"] = live.games
		data["total"] = len(live.games)
	case "queue":
		lanes := map[string]timing{"free": s.estimate("free", 0), "rapid": s.estimate("rapid", 0)}
		work, e := s.adminQueue(ctx, lanes)
		if e != nil {
			internal(w, e)
			return
		}
		data["rows"] = work
		data["total"] = len(work)
		data["lanes"] = lanes
	}
	if err != nil {
		internal(w, err)
		return
	}
	ok(w, data)
}

func (s *server) adminQueue(ctx context.Context, lanes map[string]timing) ([]obj, error) {
	rows, err := s.db.QueryContext(ctx, `WITH jobs AS (SELECT seq, row_number() OVER (PARTITION BY lane ORDER BY state='working' DESC,queued,seq) AS place
 FROM skins WHERE state IN ('queued','working'))
 SELECT k.seq,u.username,k.lane,k.state,k.queued,k.began,k.title,
        coalesce(i.original,nullif(k.prompt,?),''),k.progress,k.label,k.attempts,
        coalesce(length(i.photo),length(k.reference),0)>0,coalesce(substr(i.sketch_sha,1,12),''), j.place
        FROM jobs j JOIN admin_skins k ON k.seq=j.seq JOIN users u ON u.id=k.uid LEFT JOIN studio_inputs i ON i.skin=k.id
        WHERE k.state IN ('queued','working')
        ORDER BY k.lane,k.state='working' DESC,k.queued,k.seq`, imageOnlyPrompt)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	out := []obj{}
	positions := map[string]int{}
	for rows.Next() {
		var name, lane, state, title, prompt, label, sketchTag string
		var photo bool
		var place int
		var queued, began, attempt, seq int64
		var progress float64
		if err := rows.Scan(&seq, &name, &lane, &state, &queued, &began, &title, &prompt, &progress, &label, &attempt, &photo, &sketchTag, &place); err != nil {
			return nil, err
		}
		positions[lane]++
		entry := obj{"seq": seq, "name": name, "lane": lane, "state": state, "queued": queued, "began": began, "title": title, "description": prompt,
			"progress": progress, "stage": label, "attempts": attempt, "position": positions[lane], "hasPhoto": photo, "sketchTag": sketchTag}
		// Player-facing ETAs still include any unseen work ahead in the real lane.
		if t := lanes[lane]; t.Online && !t.Delayed {
			entry["seconds"] = max(0, t.Seconds-t.Typical*int64(t.Waiting-place+1))
		}
		out = append(out, entry)
	}
	if err := rows.Err(); err != nil {
		return nil, err
	}
	for lane, t := range lanes {
		t.Waiting = positions[lane]
		lanes[lane] = t
	}
	return out, nil
}

func (s *server) adminRosters(ctx context.Context, games []obj) error {
	// Resolve titles in one indexed query per distinct outfit, never while
	// holding the simulation lock. Stock portraits are static assets.
	seen := map[string]obj{}
	for _, game := range games {
		for _, seat := range game["seats"].([]obj) {
			key := seat["skin"].(string)
			delete(seat, "skin")
			if key == "" {
				continue
			}
			if stock[key] {
				seat["title"] = castNames[key]
				seat["image"] = "/assets/cast/" + key + ".webp"
				continue
			}
			if _, ok := seen[key]; !ok {
				var title string
				var n int64
				err := s.db.QueryRowContext(ctx, "SELECT seq,title FROM admin_skins WHERE id=? AND state='ready' AND ownership!='discarded'", key).Scan(&n, &title)
				if err != nil && err != sql.ErrNoRows {
					return err
				}
				seen[key] = obj{"title": title}
				if n > 0 {
					seen[key]["image"] = "/v1/admin/portrait/" + strconv.FormatInt(n, 10)
				}
			}
			for k, v := range seen[key] {
				seat[k] = v
			}
		}
	}
	return nil
}

func (s *server) adminPlayers(ctx context.Context, live matchView, q, filter string, page int, data obj) error {
	recent, err := json.Marshal(live.online)
	if err != nil {
		return err
	}
	// The list is paged before evaluating per-player history. Even a very
	// large locker cannot trigger an unbounded result or include login data.
	const from = ` FROM admin_players u LEFT JOIN json_each(?) r ON r.key=u.id
        WHERE instr(lower(u.username),?) AND (?='' OR (?='online' AND r.value IS NOT NULL)
        OR (?='offline' AND r.value IS NULL) OR r.value=?)`
	params := []any{string(recent), q, filter, filter, filter, filter}
	var total int
	if err = s.db.QueryRowContext(ctx, "SELECT count(*)"+from, params...).Scan(&total); err != nil {
		return err
	}
	data["total"] = total
	qry := `SELECT u.username,u.created,coalesce(r.value,'offline'),
        (SELECT count(*) FROM rounds h WHERE h.uid=u.id),
        (SELECT count(*) FROM rounds h WHERE h.uid=u.id AND rank=1),
        (SELECT coalesce(sum(eliminations),0) FROM rounds h WHERE h.uid=u.id),
        (SELECT coalesce(max(played),0) FROM rounds h WHERE h.uid=u.id),
        (SELECT count(*) FROM admin_skins k WHERE k.uid=u.id AND k.state='ready' AND k.ownership!='discarded')` +
		from + ` ORDER BY CASE r.value WHEN 'match' THEN 0 WHEN 'game' THEN 1 WHEN 'website' THEN 2 ELSE 3 END,
        u.created DESC, u.username LIMIT ? OFFSET ?`
	rows, err := s.db.QueryContext(ctx, qry, append(params, adminSize, (page-1)*adminSize)...)
	if err != nil {
		return err
	}
	defer rows.Close()
	out := []obj{}
	for rows.Next() {
		var name, status string
		var created, played, wins, elims, last, skins int64
		if err = rows.Scan(&name, &created, &status, &played, &wins, &elims, &last, &skins); err != nil {
			return err
		}
		out = append(out, obj{"name": name, "created": created, "status": status, "matches": played, "wins": wins,
			"eliminations": elims, "last": last, "skins": skins})
	}
	data["rows"] = out
	return rows.Err()
}

func (s *server) adminSkins(ctx context.Context, q, filter string, page int, byCreator bool, data obj) error {
	// The first view contains finished models. The requests view also
	// includes canceled, failed and pending generations.
	entries := []obj{}
	originals := []obj{}
	if !byCreator && (filter == "" || filter == "original") {
		for _, key := range orderedKeys(stock) {
			title := castNames[key]
			if strings.Contains(strings.ToLower(title+" "+key), q) {
				kind := "original"
				if strings.HasSuffix(key, "_meshy") {
					kind = "study"
				}
				originals = append(originals, obj{"name": "PromptKnight", "title": title, "state": kind, "image": "/assets/cast/" + key + ".webp"})
			}
		}
	}
	state := "ready"
	if filter != "" && filter != "generated" && filter != "original" {
		state = filter
	}
	from := ` FROM admin_skins k JOIN users u ON u.id=k.uid LEFT JOIN skin_grades g ON g.skin=k.id WHERE k.ownership!='discarded' AND (?='requests' OR k.state=? OR (?='failures' AND k.state IN ('failed','refunded'))
        OR (? IN ('trial','blended','kept') AND k.state='ready' AND k.ownership=?))
        AND (?='' OR instr(lower(u.username),?) OR instr(lower(k.title),?) OR instr(lower(k.prompt),?))`
	params := []any{state, state, state, state, state, q, q, q, q}
	if byCreator {
		from += " AND lower(u.username)=?"
		params = append(params, q)
	}
	var total int
	start := (page - 1) * adminSize
	if filter != "original" {
		if err := s.db.QueryRowContext(ctx, "SELECT count(*)"+from, params...).Scan(&total); err != nil {
			return err
		}
		qry := `SELECT k.seq,u.username,k.title,k.prompt,k.state,k.lane,k.created,k.finished,k.ownership,k.label,
            length(k.portrait)=64, EXISTS(SELECT 1 FROM studio_reports d WHERE d.skin=k.id AND length(d.thumb)>0)
            OR EXISTS (SELECT 1 FROM previews p WHERE p.skin=k.id AND length(p.thumb)>0),coalesce(g.grade,''),coalesce(g.animations,'')` + from + " ORDER BY k.seq DESC LIMIT ? OFFSET ?"
		rows, err := s.db.QueryContext(ctx, qry, append(params, adminSize, start)...)
		if err != nil {
			return err
		}
		defer rows.Close()
		for rows.Next() {
			var name, title, prompt, status, lane, owned, label, grade, animations string
			var seq, created, finished int64
			var hasArt, draft bool
			if err = rows.Scan(&seq, &name, &title, &prompt, &status, &lane, &created, &finished, &owned, &label, &hasArt, &draft, &grade, &animations); err != nil {
				return err
			}
			entry := obj{"seq": seq, "name": name, "title": title, "description": prompt, "state": status, "lane": lane, "created": created, "finished": finished}
			if status == "ready" {
				entry["ownership"] = owned
				showGrade(entry, grade, animations)
				if hasArt {
					entry["image"] = "/v1/admin/portrait/" + strconv.FormatInt(seq, 10)
				}
			} else {
				entry["stage"] = label
				if draft {
					entry["image"] = "/v1/admin/studio/" + strconv.FormatInt(seq, 10) + "/preview"
				}
			}
			entries = append(entries, entry)
		}
		if err = rows.Err(); err != nil {
			return err
		}
	}
	data["total"] = total + len(originals)
	offset := min(len(originals), max(0, start-total))
	data["rows"] = append(entries, originals[offset:min(len(originals), offset+adminSize-len(entries))]...)
	return nil
}

// The live counters are informational only. Client reports never affect
// matchmaking, match results, or the availability of a player's outfit.
type activity struct {
	name, mode, phase string
	started, seen     int64
	field, alive      int
}

func (l *lobby) observe(p player, r *http.Request) {
	q := r.URL.Query()
	if r.Method != "GET" || q.Get("game") != "1" || !validID(q.Get("launch"), 32) {
		return
	}
	l.Lock()
	defer l.Unlock()
	stamp := l.server.sec()
	phase := q.Get("phase")
	if a := l.groups[p.ID]; a != nil {
		for i := range a.Members {
			m := &a.Members[i]
			if m.ID != p.ID {
				continue
			}
			m.availableUntil = 0
			if phase == "menu" && q.Get("wire") == fullWire && q.Get("available") == "1" && m.Skin != "" {
				m.availableLaunch = q.Get("launch")
				m.availableUntil = stamp + 20
			}
			break
		}
	}
	if phase == "menu" {
		delete(l.activity, p.ID)
		return
	}
	if phase != "drop" && phase != "battle" && phase != "results" {
		return
	}
	field, e1 := strconv.Atoi(q.Get("field"))
	alive, e2 := strconv.Atoi(q.Get("alive"))
	elapsed, e3 := strconv.Atoi(q.Get("elapsed"))
	if e1 != nil || e2 != nil || e3 != nil || elapsed < 0 || elapsed > 86400 || field < 1 || field > 100 || alive < 0 || alive > field {
		return
	}
	mode := ""
	if m := l.current[p.ID]; m != nil {
		if m.index(p.ID) != 0 {
			return
		}
	} else {
		if phase == "results" {
			delete(l.activity, p.ID)
			return
		}
		switch q.Get("mode") {
		case "practice":
			mode = "Practice"
		case "solo":
			mode = "Solo"
		default:
			return
		}
	}
	l.activity[p.ID] = activity{p.Name, mode, phase, stamp - int64(elapsed), stamp, field, alive}
}
