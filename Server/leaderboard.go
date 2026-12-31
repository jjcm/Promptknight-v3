package main

import (
	"net/http"
	"regexp"
	"strconv"
	"strings"
)

const boardSize = 25

var playerFragment = regexp.MustCompile("^[a-zA-Z0-9_]{0,18}$")

// Explicit public fields. Never marshal the account, its ID, a round,
// a reference, or live presence into a signed-out response.
type standing struct {
	Rank         int     `json:"rank"`
	Username     string  `json:"username"`
	Wins         int     `json:"wins"`
	Eliminations int     `json:"eliminations"`
	Matches      int     `json:"matches"`
	Average      float64 `json:"averagePlace"`
}

const playerRanks = `
 WITH totals AS (
  SELECT p.id uid, p.username, SUM(r.rank=1) wins, SUM(r.eliminations) elims,
         COUNT(*) matches, AVG(r.rank) average
    FROM rounds r JOIN admin_players p ON p.id=r.uid
   WHERE r.played>=? AND (?='' OR r.mode=?)
   GROUP BY p.id
 ), ranked AS (
  SELECT RANK() OVER (ORDER BY wins DESC, elims DESC) place, * FROM totals
 )`

func (s *server) leaderboard(w http.ResponseWriter, r *http.Request) {
	if s.limit(w, "board/"+addr(r), 120, 60) {
		return
	}
	params := r.URL.Query()
	mode, period, q := params.Get("mode"), params.Get("period"), strings.TrimSpace(params.Get("q"))
	page := 1
	if raw := params.Get("page"); raw != "" {
		page, _ = strconv.Atoi(raw)
	}
	skins := r.URL.Path == "/v1/leaderboard/skins"
	validName := playerFragment.MatchString(q)
	if skins {
		validName = skinFragment.MatchString(q)
	}
	if page < 1 || page > 40000 || !validName ||
		(mode != "" && mode != "solo" && mode != "party") || (period != "" && period != "week") {
		bad(w, "Choose a valid mode, period, name or page.")
		return
	}
	since := int64(0)
	if period == "week" {
		since = s.sec() - 7*86400
	}
	if skins {
		s.skinStandings(w, r, mode, since, q, page)
		return
	}
	// Rank the full eligible field before searching or paging. In particular,
	// "_" is a literal character in a username, never a wildcard. Exact ties
	// share a place and are ordered by name only for stable pagination.
	rows, err := s.db.QueryContext(r.Context(), playerRanks+`, matched AS (
  SELECT * FROM ranked WHERE INSTR(LOWER(username),LOWER(?))>0
 ), paged AS (
  SELECT * FROM matched ORDER BY place,username COLLATE NOCASE LIMIT ? OFFSET ?
 )
 SELECT COALESCE(place,0),COALESCE(username,''),COALESCE(wins,0),COALESCE(elims,0),
        COALESCE(matches,0),COALESCE(average,0),total
   FROM (SELECT COUNT(*) total FROM matched) LEFT JOIN paged ON 1
   ORDER BY place,username COLLATE NOCASE`, since, mode, mode, q, boardSize, (page-1)*boardSize)
	if err != nil {
		internal(w, err)
		return
	}
	defer rows.Close()
	players := make([]standing, 0, boardSize)
	var total int
	for rows.Next() {
		var v standing
		if err = rows.Scan(&v.Rank, &v.Username, &v.Wins, &v.Eliminations, &v.Matches, &v.Average, &total); err != nil {
			internal(w, err)
			return
		}
		// COUNT survives an empty page when the rolling window shrinks.
		if v.Rank != 0 {
			players = append(players, v)
		}
	}
	if err = rows.Err(); err != nil {
		internal(w, err)
		return
	}
	ok(w, obj{"players": players, "page": page, "size": boardSize, "total": total})
}
