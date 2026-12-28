package main

import (
	"database/sql"
	"errors"
	"net/http"
)

// The Blender can offer a trial to another account. Its original text, image
// and creator are private. Only finished game art is visible to other players.
type outfit struct {
	ID       string `json:"id"`
	Title    string `json:"title"`
	Digest   string `json:"digest"`
	Portrait string `json:"portrait"`
	Wins     int    `json:"wins"`
}

func (s *server) canEnter(uid, key string) bool {
	if len(key) != 33 || key[0] != 'p' {
		return stock[key]
	}
	if !validID(key[1:], 32) {
		return false
	}
	var granted bool
	err := s.db.QueryRow(`SELECT EXISTS (SELECT 1 FROM skins
      WHERE id=? AND state='ready' AND (uid=? OR ownership='blended'
      OR EXISTS (SELECT 1 FROM rounds WHERE uid=? AND skin=? AND rank=1)))`, key, uid, uid, key).Scan(&granted)
	return err == nil && granted
}

func (s *server) locker(w http.ResponseWriter, _ *http.Request, p player) {
	// Include the whole inventory, even when the personal studio history is paged.
	rows, err := s.db.Query(`WITH plays AS (SELECT skin,sum(rank=1) AS wins FROM rounds WHERE uid=? GROUP BY skin)
        SELECT v.skin,coalesce(s.title,''),coalesce(s.bundle,''),coalesce(s.portrait,''),v.wins
        FROM plays v LEFT JOIN skins s ON s.id=v.skin AND s.state='ready'
        WHERE s.id IS NULL OR s.uid=? OR v.wins>0 OR s.ownership='blended'
        UNION ALL
        SELECT id,title,bundle,portrait,-1 FROM skins s WHERE s.uid=? AND state='ready'
        AND NOT EXISTS (SELECT 1 FROM plays v WHERE v.skin=s.id)`, p.ID, p.ID, p.ID)
	if err != nil {
		internal(w, err)
		return
	}
	defer rows.Close()
	inventory := []outfit{}
	for rows.Next() {
		var item outfit
		if err = rows.Scan(&item.ID, &item.Title, &item.Digest, &item.Portrait, &item.Wins); err != nil {
			internal(w, err)
			return
		}
		inventory = append(inventory, item)
	}
	if err = rows.Err(); err != nil {
		internal(w, err)
		return
	}
	ok(w, obj{"locker": inventory})
}

func (s *server) blender(w http.ResponseWriter, r *http.Request, p player) {
	if s.limit(w, "draw/"+p.ID, 30, 60) {
		return
	}
	var args struct{ Current string }
	if !parse(w, r, &args, 180) {
		return
	}
	var item outfit
	err := s.db.QueryRow(`SELECT id,title,bundle,portrait FROM skins s
        WHERE state='ready' AND ownership='blended' AND id<>? AND NOT EXISTS
        (SELECT 1 FROM rounds WHERE uid=? AND skin=s.id AND rank=1)
        ORDER BY random() LIMIT 1`, args.Current, p.ID).Scan(&item.ID, &item.Title, &item.Digest, &item.Portrait)
	if errors.Is(err, sql.ErrNoRows) {
		ok(w, obj{"empty": true})
		return
	}
	if err != nil {
		internal(w, err)
		return
	}
	ok(w, item)
}
