package main

import (
	"database/sql"
	"encoding/json"
	"net/http"
	"slices"
	"sort"
	"strings"
)

type contact struct {
	player
	Relation string `json:"relation"`
	Online   bool   `json:"online"`
	Invited  bool   `json:"invited,omitempty"`
}

func (s *server) lookup(name string) (p player) {
	if !usernamePattern.MatchString(name) {
		return
	}
	_ = s.db.QueryRow("SELECT id,username FROM users WHERE username=?", name).Scan(&p.ID, &p.Name)
	return
}
func pair(a, b string) (string, string) {
	if a > b {
		return b, a
	}
	return a, b
}
func (s *server) friendsOf(p player) ([]contact, error) {
	rows, e := s.db.Query(`SELECT u.id,u.username,f.accepted,f.sender FROM friends f
 JOIN users u ON u.id=CASE WHEN f.a=? THEN f.b ELSE f.a END
 WHERE f.a=? OR f.b=? ORDER BY u.username`, p.ID, p.ID, p.ID)
	if e != nil {
		return nil, e
	}
	defer rows.Close()
	result := []contact{}
	for rows.Next() {
		var c contact
		var yes bool
		var from string
		if e := rows.Scan(&c.ID, &c.Name, &yes, &from); e != nil {
			return nil, e
		}
		switch {
		case yes:
			c.Relation = "friend"
		case from == p.ID:
			c.Relation = "sent"
		default:
			c.Relation = "received"
		}
		result = append(result, c)
	}
	return result, rows.Err()
}
func (s *server) friendAction(w http.ResponseWriter, r *http.Request, p player) {
	var q struct{ Action, Username string }
	if !parse(w, r, &q, 512) || s.limit(w, "friend/"+p.ID, 60, 300) {
		return
	}
	target := s.lookup(strings.TrimSpace(q.Username))
	if target.ID == "" || target.ID == p.ID {
		bad(w, "Check your friend’s username.")
		return
	}
	a, b := pair(p.ID, target.ID)
	var res sql.Result
	var e error
	switch q.Action {
	case "add":
		res, e = s.db.Exec(`INSERT INTO friends(a,b,sender) SELECT ?,?,?
   WHERE (SELECT COUNT(*) FROM friends WHERE a IN (?,?) OR b IN (?,?))<500 ON CONFLICT DO NOTHING`, a, b, p.ID, a, b, a, b)
	case "accept":
		res, e = s.db.Exec("UPDATE friends SET accepted=1 WHERE a=? AND b=? AND sender=? AND accepted=0", a, b, target.ID)
	case "remove", "decline":
		// A pending request can be accepted between the last refresh and
		// clicking Cancel. Never remove an established friend on that click.
		res, e = s.db.Exec("DELETE FROM friends WHERE a=? AND b=? AND accepted=?", a, b, q.Action == "remove")
	default:
		bad(w, "Unknown friend action.")
		return
	}
	if e != nil {
		internal(w, e)
		return
	}
	if n, _ := res.RowsAffected(); n == 0 {
		problem(w, 409, "Check your friends list for an existing request or a full list.")
		return
	}
	if q.Action == "remove" || q.Action == "decline" {
		s.lobby.revoke(p.ID, target.ID)
	}
	ok(w, obj{"ok": true})
}
func (s *server) social(m *http.ServeMux) {
	m.HandleFunc("GET /v1/locker", s.signed(s.locker))
	m.HandleFunc("GET /v1/lab/skins", s.signed(s.labSkins))
	m.HandleFunc("POST /v1/blender", s.signed(s.blender))
	m.HandleFunc("POST /v1/friends", s.signed(s.friendAction))
	m.HandleFunc("GET /v1/social", s.signed(s.socialState))
	m.HandleFunc("POST /v1/party", s.signed(s.partyAction))
	m.HandleFunc("POST /v1/party/turn", s.signed(s.turnPreview))
	m.HandleFunc("POST /v1/results", s.signed(s.results))
	m.HandleFunc("GET /v1/relay", s.lobby.socket)
}
func (s *server) socialState(w http.ResponseWriter, r *http.Request, p player) {
	list, e := s.friendsOf(p)
	if e != nil {
		internal(w, e)
		return
	}
	s.lobby.observe(p, r)
	query := r.URL.Query()
	knownMatch := ""
	if r.Method == http.MethodGet {
		knownMatch = r.Header.Get("X-PK-Known-Match")
	}
	result := s.lobby.snapshot(p, list, query.Get("game") == "1", query.Get("launch"), knownMatch)
	// Enrich only this snapshot, after releasing the lobby mutex. Never
	// copy a prompt, source photo, proof, ownership or lease into previews.
	if party, ok := result["party"].([]member); ok && len(party) > 1 {
		var own int
		for _, row := range party {
			if row.ID == p.ID {
				own = row.Squad
			}
		}
		for i := range party {
			row := &party[i]
			// Only the local squad is rendered on the lobby stage.
			if row.ID != p.ID && (row.Observer || row.Squad != own) {
				row.Skin = ""
				continue
			}
			if row.Skin == "" {
				continue
			}
			if !s.canEnter(row.ID, row.Skin) {
				row.Skin = ""
				continue
			}
			if query.Get("history") == "1" {
				if err := s.db.QueryRow("SELECT count(*) FROM rounds WHERE uid=? AND skin=? AND rank=1", row.ID, row.Skin).Scan(&row.Crowns); err != nil {
					internal(w, err)
					return
				}
			}
			if stock[row.Skin] {
				continue
			}
			if e := s.db.QueryRow("SELECT title,bundle,portrait FROM skins WHERE id=? AND state='ready' AND ownership!='discarded'", row.Skin).Scan(&row.Title, &row.Digest, &row.Portrait); e != nil {
				row.Skin = ""
				row.Title, row.Digest, row.Portrait = "", "", ""
			}
		}
	}
	if m, present := result["match"].(obj); present {
		if seats, ok := m["seats"].([]seat); ok {
			if err := s.describeSeats(m["id"].(string), seats, query.Get("history") == "1"); err != nil {
				internal(w, err)
				return
			}
		}
	}
	ok(w, result)
}
func (s *server) partyAction(w http.ResponseWriter, r *http.Request, p player) {
	var q struct {
		Action, Username, Skin, Match, Pool string
		Mode                                string
		Squad                               int
		Ready                               bool
	}
	if !parse(w, r, &q, 1024) || s.limit(w, "party/"+p.ID, 2*maxParty, 60) {
		return
	}
	if q.Action == "exit" {
		launch := r.URL.Query().Get("launch")
		if r.URL.Query().Get("game") != "1" || !validID(launch, 32) {
			bad(w, "Missing game instance.")
			return
		}
		s.lobby.exitLobby(p.ID, launch)
		ok(w, obj{"ok": true})
		return
	}
	var other player
	if q.Action == "autosub" && q.Username != "" {
		bad(w, "Only observers can volunteer themselves.")
		return
	}
	if slices.Contains([]string{"invite", "accept", "decline", "kick", "promote", "demote", "assign", "bench"}, q.Action) {
		other = s.lookup(q.Username)
		if other.ID == "" || p.ID == other.ID {
			bad(w, "Choose another player.")
			return
		}
		if q.Action == "invite" || q.Action == "accept" {
			a, b := pair(p.ID, other.ID)
			var accepted bool
			if s.db.QueryRow("SELECT accepted FROM friends WHERE a=? AND b=?", a, b).Scan(&accepted) != nil || !accepted {
				bad(w, "Add this player to your friends first.")
				return
			}
		}
	}
	if q.Skin != "" && !skinKey.MatchString(q.Skin) {
		bad(w, "Unknown skin.")
		return
	}
	// Wire 7 expands both the field and the human slots to 100.
	// The lobby groups matching versions before reserving any seats.
	// A user can still manage a party or leave a lobby on an older build.
	joining := q.Action == "force" || q.Action == "queue" || (q.Action == "ready" && q.Ready)
	wire := r.URL.Query().Get("wire")
	if joining && wire != "2" && wire != "3" && wire != "4" && wire != "5" && wire != "6" && !fullRoster(wire) {
		problem(w, http.StatusConflict, "Update PromptKnight at promptknight.fun before joining a match.")
		return
	}
	if (joining || q.Action == "ready") && !s.canEnter(p.ID, q.Skin) {
		bad(w, "Use an earned skin or your assigned draw. Update PromptKnight if your locker is out of date.")
		return
	}
	if q.Pool != "" && !validID(q.Pool, 32) {
		bad(w, "Invalid match group.")
		return
	}
	plan := formation{Mode: q.Mode, Squad: q.Squad}
	if q.Action == "force" {
		if wire != fullWire || r.URL.Query().Get("game") != "1" {
			problem(w, 409, "Use the current game to start a party match.")
			return
		}
		plan.start = s.checkStart(p.ID)
		if plan.start == nil {
			problem(w, 409, "Check party host, game versions and selected skins before starting.")
			return
		}
	}
	if q.Action == "arrange" && q.Mode == "balance" {
		var err error
		plan.ratings, err = s.partyRatings(p.ID)
		if err != nil {
			internal(w, err)
			return
		}
	}
	reason := s.lobby.action(p, other, q.Action, q.Skin, q.Match, q.Ready, q.Pool, wire, plan)
	if reason != "" {
		problem(w, 409, reason)
		return
	}
	s.socialState(w, r, p)
}
func (s *server) results(w http.ResponseWriter, r *http.Request, p player) {
	var q struct {
		Match, Mode string
		Scores      []struct {
			ID, Skin, Recovered string
			Rank, Eliminations  int
			Weapons             json.RawMessage
		}
	}
	if !parse(w, r, &q, 48<<10) {
		return
	}
	// Eliminations can reach the host one at a time. Allow one report
	// per human plus retries, independently of the ordinary solo bucket.
	bucket, limit := "result/"+p.ID, 35
	if q.Mode == "party" {
		bucket, limit = "party-result/"+p.ID, 2*fullField+16
	}
	if s.limit(w, bucket, limit, 300) {
		return
	}
	if !validID(q.Match, 32) || len(q.Scores) < 1 || len(q.Scores) > fullField {
		bad(w, "Invalid match.")
		return
	}
	roster := map[string]string{}
	field := fullField
	switch q.Mode {
	case "solo":
		if len(q.Scores) != 1 || q.Scores[0].ID != p.ID {
			bad(w, "Invalid solo result.")
			return
		}
		roster[p.ID] = q.Scores[0].Skin
	case "party":
		roster, field = s.lobby.scoring(p.ID, q.Match)
		if len(roster) == 0 {
			problem(w, 403, "Only the host of this match can submit results.")
			return
		}
	default:
		bad(w, "Unknown game type.")
		return
	}
	seen := map[string]bool{}
	for _, entry := range q.Scores {
		skin, ok := roster[entry.ID]
		// A player returned by an ambulance can be eliminated again.
		// Keep placement bound to the original roster and solo rules unchanged.
		maxEliminations := fullField - 1
		if !ok || seen[entry.ID] || entry.Rank < 1 || entry.Rank > field || entry.Eliminations < 0 || entry.Eliminations > maxEliminations || !skinKey.MatchString(entry.Skin) || (skin != "" && skin != entry.Skin) {
			bad(w, "Invalid score.")
			return
		}
		seen[entry.ID] = true
	}
	tx, e := s.db.Begin()
	if e != nil {
		internal(w, e)
		return
	}
	defer tx.Rollback()
	for _, v := range q.Scores {
		// Check the assignment and retire it in the same transaction.
		// An idempotent retry remains valid even after a different draw.
		if q.Mode == "solo" {
			var replay bool
			if err := tx.QueryRow("SELECT EXISTS(SELECT 1 FROM rounds WHERE match=? AND uid=? AND skin=?)", q.Match, v.ID, v.Skin).Scan(&replay); err != nil {
				internal(w, err)
				return
			}
			if replay {
				continue
			}
			allowed, err := admitted(tx, v.ID, v.Skin)
			if err != nil {
				internal(w, err)
				return
			}
			if !allowed {
				bad(w, "Use a skin you won or your assigned draw.")
				return
			}
		}
		// Use only the offer determined by the pre-match history. Never
		// accept an arbitrary unowned skin or award a second permanent right.
		var offered *outfit
		var loss string
		if v.Recovered != "" && v.Recovered != v.Skin && v.Eliminations > 0 {
			offered, loss, e = returning(tx, v.ID)
			if e != nil {
				internal(w, e)
				return
			}
		}
		res, e := tx.Exec("INSERT OR IGNORE INTO rounds VALUES(?,?,?,?,?,?,?)", q.Match, v.ID, q.Mode, v.Rank, v.Eliminations, s.sec(), v.Skin)
		if e != nil {
			internal(w, e)
			return
		}
		if n, _ := res.RowsAffected(); n == 1 {
			if e = storeWeapons(tx, q.Match, v.ID, v.Eliminations, field, len(roster), v.Weapons); e != nil {
				internal(w, e)
				return
			}
			if _, e = tx.Exec("DELETE FROM featured_trials WHERE uid=? AND skin=?", v.ID, v.Skin); e != nil {
				internal(w, e)
				return
			}
			if _, e = tx.Exec("UPDATE rematches SET spent=1 WHERE uid=? AND skin=? AND spent=0", v.ID, v.Skin); e != nil {
				internal(w, e)
				return
			}
			if offered != nil && v.Recovered == offered.ID {
				if _, e = tx.Exec("INSERT OR IGNORE INTO rematches(uid,loss,skin,earned) VALUES(?,?,?,?)", v.ID, loss, offered.ID, q.Match); e != nil {
					internal(w, e)
					return
				}
			}
			if _, e = tx.Exec("UPDATE draws SET previous=skin,skin='' WHERE uid=? AND skin=?", v.ID, v.Skin); e != nil {
				internal(w, e)
				return
			}
			if e = settleSkin(tx, v.ID, v.Skin, v.Rank == 1); e != nil {
				internal(w, e)
				return
			}
		}
	}
	if e = tx.Commit(); e != nil {
		internal(w, e)
		return
	}
	ok(w, obj{"ok": true})
}
func orderedKeys[T any](m map[string]T) []string {
	keys := make([]string, 0, len(m))
	for k := range m {
		keys = append(keys, k)
	}
	sort.Strings(keys)
	return keys
}
