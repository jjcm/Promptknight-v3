package main

import (
	"database/sql"
	"errors"
	"net/http"
	"strings"
)

// The Blender can offer a trial to another account. Its original text, image
// and creator are private. Only finished game art is visible to other players.
type outfit struct {
	ID       string   `json:"id"`
	Title    string   `json:"title"`
	Digest   string   `json:"digest"`
	Portrait string   `json:"portrait"`
	Wins     int      `json:"wins"`
	Grade    string   `json:"grade,omitempty"`
	Affected []string `json:"affectedAnimations,omitempty"`
}

// An unearned stock skin is no more selectable than a stranger's custom
// skin. A successful draw is a lease for one match, never a permanent grant.
type queryOne interface {
	QueryRow(string, ...any) *sql.Row
}

func admitted(q queryOne, uid, key string) (bool, error) {
	if !stock[key] && (len(key) != 33 || key[0] != 'p' || !validID(key[1:], 32)) {
		return false, nil
	}
	var allowed bool
	err := q.QueryRow(`SELECT (EXISTS(SELECT 1 FROM rounds WHERE uid=?1 AND skin=?2 AND rank=1)
         OR EXISTS(SELECT 1 FROM draws WHERE uid=?1 AND skin=?2 AND skin<>''))
         AND NOT EXISTS(SELECT 1 FROM skins WHERE id=?2 AND ownership='discarded')`, uid, key).Scan(&allowed)
	return allowed, err
}
func (s *server) canEnter(uid, key string) bool {
	yes, err := admitted(s.db, uid, key)
	return err == nil && yes
}

func (l *lobby) drawLocked(uid string) bool {
	l.Lock()
	defer l.Unlock()
	if l.current[uid] != nil {
		return true
	}
	if crew := l.groups[uid]; crew != nil {
		if crew.Since != 0 {
			return true
		}
		for _, p := range crew.Members {
			if p.ID == uid && p.Ready {
				return true
			}
		}
	}
	return false
}

// All callers share one assignment across restarts, lobby buttons and devices.
// An explicitly assigned featured trial takes precedence. Otherwise use
// the oldest unplayed personal prompt, then any earned second chance.
// Only a result retires a trial. Looking at the locker never rerolls one.
func (s *server) draw(uid string) (outfit, error) {
	var item outfit
	locked := s.lobby.drawLocked(uid)
	tx, err := s.db.Begin()
	if err != nil {
		return item, err
	}
	defer tx.Rollback()
	var prior, skip string
	err = tx.QueryRow("SELECT skin,previous FROM draws WHERE uid=?", uid).Scan(&prior, &skip)
	if err != nil && !errors.Is(err, sql.ErrNoRows) {
		return item, err
	}

	key := prior
	if !locked {
		var trial string
		err = tx.QueryRow(`SELECT id FROM (
          SELECT s.id,0 priority,s.seq FROM featured_trials f JOIN skins s ON s.id=f.skin
            WHERE f.uid=?1 AND s.state='ready' AND s.ownership='blended' AND NOT EXISTS
            (SELECT 1 FROM rounds WHERE uid=?1 AND skin=s.id AND rank=1)
          UNION ALL
          SELECT id,1,seq FROM skins s WHERE uid=?1 AND state='ready' AND ownership='trial'
            AND NOT EXISTS (SELECT 1 FROM rounds WHERE uid=?1 AND skin=s.id)
        ) ORDER BY priority,seq LIMIT 1`, uid).Scan(&trial)
		if err == nil {
			key = trial
		} else if !errors.Is(err, sql.ErrNoRows) {
			return item, err
		}
	}
	if key == "" && !locked {
		err = tx.QueryRow(`SELECT skin FROM rematches g WHERE uid=? AND spent=0
            AND NOT EXISTS(SELECT 1 FROM rounds r WHERE r.uid=g.uid AND r.skin=g.skin AND r.rank=1)
            AND (length(g.skin)<>33 OR EXISTS (SELECT 1 FROM skins s WHERE s.id=g.skin AND s.state='ready'
              AND (s.ownership='blended' OR (s.uid=g.uid AND s.ownership!='discarded')))) ORDER BY g.rowid LIMIT 1`, uid).Scan(&key)
		if err != nil && !errors.Is(err, sql.ErrNoRows) {
			return item, err
		}
	}
	if key == "" {
		// Uniform over unwon stock and public Blender entries. Avoid repeating
		// a loss unless the player has only one unearned model left.
		var args []any
		for _, id := range orderedKeys(stock) {
			// Side-by-side art studies are in the download manifest but
			// deliberately excluded from the 35 playable house models.
			if strings.HasSuffix(id, "_meshy") {
				continue
			}
			args = append(args, id)
		}
		slots := strings.TrimSuffix(strings.Repeat("(?),", len(args)), ",")
		args = append(args, uid, skip)
		err = tx.QueryRow(`WITH house(id) AS (VALUES `+slots+`), pool(id) AS (
           SELECT id FROM house UNION ALL SELECT id FROM skins WHERE ownership='blended' AND state='ready')
           SELECT id FROM pool WHERE NOT EXISTS
             (SELECT 1 FROM rounds WHERE uid=? AND skin=pool.id AND rank=1)
           ORDER BY id=?, random() LIMIT 1`, args...).Scan(&key)
		if errors.Is(err, sql.ErrNoRows) {
			return item, nil
		}
		if err != nil {
			return item, err
		}
	}
	if key != prior {
		_, err = tx.Exec(`INSERT INTO draws(uid,skin) VALUES(?,?) ON CONFLICT(uid) DO UPDATE SET skin=excluded.skin`, uid, key)
		if err != nil {
			return item, err
		}
	}
	item.ID = key
	if !stock[key] {
		var issues string
		err = tx.QueryRow(`SELECT title,bundle,portrait,coalesce(g.grade,'normal'),coalesce(g.animations,''),CASE WHEN (uid=?1 AND ownership='trial') OR
             EXISTS (SELECT 1 FROM featured_trials WHERE uid=?1 AND skin=?2) THEN -1 ELSE 0 END
             FROM skins s LEFT JOIN skin_grades g ON g.skin=s.id WHERE id=?2 AND state='ready' AND ownership!='discarded'`, uid, key).Scan(&item.Title, &item.Digest, &item.Portrait, &item.Grade, &issues, &item.Wins)
		if issues != "" {
			item.Affected = strings.Split(issues, ",")
		}
		if err != nil {
			return item, err
		}
	}
	return item, tx.Commit()
}

func (s *server) locker(w http.ResponseWriter, r *http.Request, p player) {
	response := obj{}
	if r.URL.Query().Get("draw") == "1" {
		item, err := s.draw(p.ID)
		if err != nil {
			internal(w, err)
			return
		}
		response["assigned"] = item
	}
	// Include the whole inventory, even when the personal studio history is paged.
	rows, err := s.db.Query(`WITH plays AS (SELECT skin,sum(rank=1) AS wins FROM rounds WHERE uid=? GROUP BY skin)
        SELECT i.skin,title,bundle,portrait,wins,CASE WHEN bundle='' THEN '' ELSE coalesce(g.grade,'normal') END,coalesce(g.animations,'') FROM (
        SELECT v.skin,coalesce(s.title,'') AS title,coalesce(s.bundle,'') AS bundle,coalesce(s.portrait,'') AS portrait,v.wins,0 AS position
        FROM plays v LEFT JOIN skins s ON s.id=v.skin AND s.state='ready'
        WHERE s.id IS NULL OR (s.ownership!='discarded' AND (s.uid=? OR v.wins>0 OR s.ownership='blended'))
        UNION ALL
        SELECT id,title,bundle,portrait,-1,seq FROM skins s WHERE s.uid=? AND state='ready' AND ownership='trial'
        AND NOT EXISTS (SELECT 1 FROM plays v WHERE v.skin=s.id)) i LEFT JOIN skin_grades g ON g.skin=i.skin ORDER BY position,i.skin`, p.ID, p.ID, p.ID)
	if err != nil {
		internal(w, err)
		return
	}
	defer rows.Close()
	inventory := []outfit{}
	for rows.Next() {
		var item outfit
		var issues string
		if err = rows.Scan(&item.ID, &item.Title, &item.Digest, &item.Portrait, &item.Wins, &item.Grade, &issues); err != nil {
			internal(w, err)
			return
		}
		if issues != "" {
			item.Affected = strings.Split(issues, ",")
		}
		inventory = append(inventory, item)
	}
	if err = rows.Err(); err != nil {
		internal(w, err)
		return
	}
	response["locker"] = inventory
	// Native clients opt in to a list of their own discarded trial IDs.
	// Absence from a locker is never sufficient authority to erase a file.
	if r.URL.Query().Get("retired") == "1" {
		rows.Close()
		removed, err := s.db.Query(`SELECT id FROM skins WHERE uid=? AND ownership='discarded' ORDER BY seq`, p.ID)
		if err != nil {
			internal(w, err)
			return
		}
		defer removed.Close()
		keys := []obj{}
		for removed.Next() {
			var key string
			if err = removed.Scan(&key); err != nil {
				internal(w, err)
				return
			}
			keys = append(keys, obj{"id": key})
		}
		if err = removed.Err(); err != nil {
			internal(w, err)
			return
		}
		response["retired"] = keys
	}
	if r.URL.Query().Get("history") == "1" {
		rows.Close()
		records, err := s.skinRecords(p.ID)
		if err != nil {
			internal(w, err)
			return
		}
		response["records"] = records
		offer, _, err := returning(s.db, p.ID)
		if err != nil {
			internal(w, err)
			return
		}
		if offer != nil {
			response["return"] = offer
		}
		if item, ok := response["assigned"].(outfit); ok && item.ID != "" {
			var waiting bool
			if err = s.db.QueryRow("SELECT EXISTS(SELECT 1 FROM rematches WHERE uid=? AND skin=? AND spent=0)", p.ID, item.ID).Scan(&waiting); err != nil {
				internal(w, err)
				return
			}
			response["rematch"] = waiting
		}
	}
	ok(w, response)
}

func (s *server) blender(w http.ResponseWriter, r *http.Request, p player) {
	if s.limit(w, "draw/"+p.ID, 30, 60) {
		return
	}
	var args struct{ Current string }
	if !parse(w, r, &args, 180) {
		return
	}
	// Current is a compatibility field, never an exclusion chosen by a player.
	item, err := s.draw(p.ID)
	if err != nil {
		internal(w, err)
		return
	}
	if item.ID == "" {
		ok(w, obj{"empty": true})
		return
	}
	ok(w, item)
}
