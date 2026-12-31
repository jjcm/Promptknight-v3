package main

import (
	"database/sql"
	"encoding/json"
	"errors"
	"net/http"
	"regexp"
)

var skinFragment = regexp.MustCompile(`^[^\p{C}]{0,32}$`)

// Titles and portrait routes are the only public skin metadata. Keep cast
// aliases and different creations with identical names separate by ID.
const publicCast = `eligible(id,title,portrait) AS (
  SELECT key,value,'' FROM json_each(?)
  UNION ALL
  SELECT id,title,portrait FROM admin_skins
   WHERE state='ready' AND ownership IN ('kept','blended')
 )`

var stockJSON = func() string {
	b, err := json.Marshal(castNames)
	if err != nil {
		panic(err)
	}
	return string(b)
}()

type publicRecord struct {
	Matches      int     `json:"matches"`
	Wins         int     `json:"wins"`
	Eliminations int     `json:"eliminations"`
	Average      float64 `json:"averagePlace"`
	TopTen       int     `json:"topTen"`
}

type skinStanding struct {
	Rank    int    `json:"rank,omitempty"`
	Title   string `json:"title"`
	Image   string `json:"image,omitempty"`
	Players int    `json:"players,omitempty"`
	publicRecord
}

func showcaseImage(id, portrait string) string {
	if _, ok := castNames[id]; ok {
		return "/assets/cast/" + id + ".webp"
	}
	if validID(portrait, 64) {
		return "/v1/showcase/" + portrait[:24]
	}
	return ""
}

// A cached link must not grant access after a skin or player is retired.
// Resolve through the public views again rather than accepting an asset key.
func (s *server) showcasePortrait(w http.ResponseWriter, r *http.Request) {
	if s.limit(w, "showcase/"+addr(r), 600, 60) {
		return
	}
	token := r.PathValue("portrait")
	if !validID(token, 24) {
		http.NotFound(w, r)
		return
	}
	var digest string
	err := s.db.QueryRowContext(r.Context(), `SELECT k.portrait FROM admin_skins k
        WHERE k.state='ready' AND k.ownership IN ('kept','blended')
          AND substr(k.portrait,1,24)=? AND EXISTS (
          SELECT 1 FROM rounds r JOIN admin_players p ON p.id=r.uid WHERE r.skin=k.id) LIMIT 1`, token).Scan(&digest)
	if errors.Is(err, sql.ErrNoRows) || err == nil && !validID(digest, 64) {
		http.NotFound(w, r)
		return
	}
	if err != nil {
		internal(w, err)
		return
	}
	s.pipe(w, r, "portrait/"+digest+".png", digest, "image/png", "", 0)
}

func (s *server) publicPlayer(w http.ResponseWriter, r *http.Request) {
	if s.limit(w, "board/"+addr(r), 120, 60) {
		return
	}
	name := r.PathValue("username")
	if !usernamePattern.MatchString(name) {
		problem(w, 404, "Player not found.")
		return
	}
	ctx := r.Context()
	var uid string
	var p standing
	// The same rank as the unfiltered board. No live status, account IDs,
	// timestamps, match IDs or private inventory cross this boundary.
	err := s.db.QueryRowContext(ctx, playerRanks+`
        SELECT uid,place,username,wins,elims,matches,average FROM ranked WHERE username=? COLLATE NOCASE`,
		0, "", "", name).Scan(&uid, &p.Rank, &p.Username, &p.Wins, &p.Eliminations, &p.Matches, &p.Average)
	if errors.Is(err, sql.ErrNoRows) {
		problem(w, 404, "Player not found.")
		return
	}
	if err != nil {
		internal(w, err)
		return
	}

	rows, err := s.db.QueryContext(ctx, `WITH games AS (
          SELECT mode,rank,eliminations,ROW_NUMBER() OVER(ORDER BY played DESC,match) idx
          FROM rounds WHERE uid=?
        ), samples AS (
          SELECT mode,rank,eliminations FROM games
          UNION ALL SELECT 'recent',rank,eliminations FROM games WHERE idx<=10
        )
        SELECT mode,COUNT(*),SUM(rank=1),SUM(eliminations),AVG(rank),SUM(rank<=10)
        FROM samples GROUP BY mode`, uid)
	if err != nil {
		internal(w, err)
		return
	}
	splits := map[string]publicRecord{}
	for rows.Next() {
		var key string
		var v publicRecord
		if err = rows.Scan(&key, &v.Matches, &v.Wins, &v.Eliminations, &v.Average, &v.TopTen); err != nil {
			rows.Close()
			internal(w, err)
			return
		}
		splits[key] = v
	}
	if err = rows.Err(); err != nil {
		internal(w, err)
		return
	}

	// Winning the skin is what puts it in the player's locker. A borrowed
	// skin can have several owners, none of whom need be its creator.
	rows, err = s.db.QueryContext(ctx, `WITH `+publicCast+`
        SELECT e.id,e.title,e.portrait,COUNT(*) matches,SUM(r.rank=1) wins,
               SUM(r.eliminations),AVG(r.rank),SUM(r.rank<=10)
        FROM rounds r JOIN eligible e ON e.id=r.skin
        WHERE r.uid=? GROUP BY e.id HAVING SUM(r.rank=1)>0
        ORDER BY wins DESC,matches DESC,e.title COLLATE NOCASE,e.id`, stockJSON, uid)
	if err != nil {
		internal(w, err)
		return
	}
	defer rows.Close()
	skins := []skinStanding{}
	for rows.Next() {
		var id, portrait string
		var v skinStanding
		if err = rows.Scan(&id, &v.Title, &portrait, &v.Matches, &v.Wins, &v.Eliminations, &v.Average, &v.TopTen); err != nil {
			internal(w, err)
			return
		}
		v.Image = showcaseImage(id, portrait)
		skins = append(skins, v)
	}
	if err = rows.Err(); err != nil {
		internal(w, err)
		return
	}
	ok(w, obj{"player": p, "records": splits, "skins": skins})
}

func (s *server) skinStandings(w http.ResponseWriter, r *http.Request, mode string, since int64, q string, page int) {
	minimum := 1
	switch r.URL.Query().Get("min") {
	case "", "1":
	case "5":
		minimum = 5
	default:
		bad(w, "Choose a valid match count.")
		return
	}
	// A match for this table is one player's appearance with the skin.
	// Sort on the original fractions, never on rounded display strings.
	rows, err := s.db.QueryContext(r.Context(), `WITH `+publicCast+`, totals AS (
        SELECT e.id,e.title,e.portrait,COUNT(*) games,SUM(r.rank=1) wins,
               SUM(r.eliminations) elims,AVG(r.rank) average,SUM(r.rank<=10) topTen,COUNT(DISTINCT r.uid) players
        FROM rounds r JOIN admin_players p ON p.id=r.uid JOIN eligible e ON e.id=r.skin
        WHERE r.played>=? AND (?='' OR r.mode=?) GROUP BY e.id HAVING COUNT(*)>=?
      ), ranked AS (
        SELECT RANK() OVER (ORDER BY 1.0*wins/games DESC,games DESC) place,* FROM totals
      ), matched AS (
        SELECT * FROM ranked WHERE INSTR(LOWER(title),LOWER(?))>0
      ), paged AS (
        SELECT * FROM matched ORDER BY place,title COLLATE NOCASE,id LIMIT ? OFFSET ?
      )
      SELECT COALESCE(place,0),COALESCE(id,''),COALESCE(title,''),COALESCE(portrait,''),
             COALESCE(games,0),COALESCE(wins,0),COALESCE(elims,0),COALESCE(average,0),
             COALESCE(topTen,0),COALESCE(players,0),total
      FROM (SELECT COUNT(*) total FROM matched) LEFT JOIN paged ON 1
      ORDER BY place,title COLLATE NOCASE,id`, stockJSON, since, mode, mode, minimum, q, boardSize, (page-1)*boardSize)
	if err != nil {
		internal(w, err)
		return
	}
	defer rows.Close()
	skins := []skinStanding{}
	total := 0
	for rows.Next() {
		var id, portrait string
		var v skinStanding
		if err = rows.Scan(&v.Rank, &id, &v.Title, &portrait, &v.Matches, &v.Wins, &v.Eliminations, &v.Average, &v.TopTen, &v.Players, &total); err != nil {
			internal(w, err)
			return
		}
		if v.Rank > 0 {
			v.Image = showcaseImage(id, portrait)
			skins = append(skins, v)
		}
	}
	if err = rows.Err(); err != nil {
		internal(w, err)
		return
	}
	ok(w, obj{"skins": skins, "page": page, "size": boardSize, "total": total})
}
