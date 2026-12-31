package main

import (
	"database/sql"
	"errors"
)

// Counts are about a model, never its owner's private account. A creator
// can see their own authorship. Other people see no prompt, image or handle.
type record struct {
	Skin    string `json:"id"`
	Plays   int    `json:"plays"`
	Tags    int    `json:"tags"`
	Best    int    `json:"best"`
	Created bool   `json:"created"`
	Games   int    `json:"games"`
	Wins    int    `json:"crowns"`
	Kills   int    `json:"eliminations"`
	Owners  int    `json:"owners"`
	First   int64  `json:"first"`
	Last    int64  `json:"last"`
}

func (s *server) skinRecords(uid string) ([]record, error) {
	rows, err := s.db.Query(`WITH mine(id) AS (
        SELECT skin FROM rounds WHERE uid=?1
        UNION SELECT id FROM skins WHERE uid=?1 AND state='ready'
        UNION SELECT skin FROM draws WHERE uid=?1 AND skin<>'')
        SELECT m.id,coalesce(sum(r.uid=?1),0),sum(CASE WHEN r.uid=?1 THEN r.eliminations ELSE 0 END),
            coalesce(min(CASE WHEN r.uid=?1 THEN r.rank END),0),coalesce(s.uid=?1,0),
            count(r.uid),coalesce(sum(r.rank=1),0),coalesce(sum(r.eliminations),0),
            count(DISTINCT CASE WHEN r.rank=1 THEN r.uid END),
            coalesce(min(CASE WHEN r.uid=?1 AND r.rank=1 THEN r.played END),0),
            coalesce(max(CASE WHEN r.uid=?1 THEN r.played END),0)
        FROM mine m LEFT JOIN rounds r ON r.skin=m.id LEFT JOIN skins s ON s.id=m.id
        WHERE s.id IS NULL OR s.ownership!='discarded'
        GROUP BY m.id ORDER BY m.id`, uid)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	items := []record{}
	for rows.Next() {
		var v record
		if err = rows.Scan(&v.Skin, &v.Plays, &v.Tags, &v.Best, &v.Created, &v.Games, &v.Wins, &v.Kills, &v.Owners, &v.First, &v.Last); err != nil {
			return nil, err
		}
		items = append(items, v)
	}
	return items, rows.Err()
}

// Offer one previously lost trial, preferring the player's own creations.
// Keep the loss ID private. A later match can earn that one loss back once.
// The placement row is the authority for permanent ownership in all cases.
func returning(q queryOne, uid string) (*outfit, string, error) {
	var model outfit
	var match string
	err := q.QueryRow(`WITH recent AS (
          SELECT rowid AS seq,match,skin,played FROM rounds WHERE uid=?1 AND rank>1 ORDER BY played DESC,rowid DESC LIMIT 32)
        SELECT r.skin,r.match,coalesce(s.title,''),coalesce(s.bundle,''),coalesce(s.portrait,'')
        FROM recent r LEFT JOIN skins s ON s.id=r.skin
        WHERE NOT EXISTS(SELECT 1 FROM rounds v WHERE v.uid=?1 AND v.skin=r.skin AND v.rank=1)
        AND NOT EXISTS(SELECT 1 FROM draws d WHERE d.uid=?1 AND d.skin=r.skin)
        AND NOT EXISTS(SELECT 1 FROM rematches g WHERE g.uid=?1 AND (g.loss=r.match OR g.spent=0))
        AND (length(r.skin)<>33 OR (s.state='ready' AND s.ownership='blended'))
        ORDER BY coalesce(s.uid=?1,0) DESC,r.played DESC,r.seq DESC LIMIT 1`, uid).Scan(&model.ID, &match, &model.Title, &model.Digest, &model.Portrait)
	if errors.Is(err, sql.ErrNoRows) {
		return nil, "", nil
	}
	if err != nil {
		return nil, "", err
	}
	if !stock[model.ID] && model.Digest == "" {
		return nil, "", nil
	}
	return &model, match, nil
}
