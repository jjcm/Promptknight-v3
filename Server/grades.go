package main

import (
	"context"
	"database/sql"
	"errors"
	"net/http"
	"regexp"
	"sort"
	"strings"
	"time"
)

// Only final game animations are counted. A second camera angle, a failed
// solver iteration and a second hit in the same hammer track never count twice.
var animationName = regexp.MustCompile(`^(swing|crouch|crouch_walk|down|fall|glide|heal|hit|idle|jump|landing|left|reload|reverse|right|run|sprint|start|stop|swap|turn|walk|win|((aim|carry|fire|ready)_)?(pistol|rifle|shotgun|smg|sniper)|reload_(pistol|shotgun|smg|sniper))$`)

func validGrade(grade string, tracks []string) bool {
	switch grade {
	case "", "normal": // Old workers only published strict passes.
		return len(tracks) == 0
	case "imperfect":
		if len(tracks) < 1 || len(tracks) > 2 || (len(tracks) == 2 && tracks[0] == tracks[1]) {
			return false
		}
		for _, track := range tracks {
			if !animationName.MatchString(track) {
				return false
			}
		}
		return true
	}
	return false
}

func showGrade(v obj, grade, animations string) {
	if grade == "" {
		grade = "normal"
	}
	v["grade"] = grade
	if animations != "" {
		v["affectedAnimations"] = strings.Split(animations, ",")
	}
}

// Keep grade and publication atomic. Replays, expired leases and canceled
// uploads can never replace the grade of an already delivered bundle.
func (s *server) completeSkin(key, lane, secret, title, grade string, tracks []string, now int64) (sql.Result, error) {
	if !validGrade(grade, tracks) {
		return nil, errors.New("invalid skin grade")
	}
	if grade == "" {
		grade = "normal"
	}
	sort.Strings(tracks)
	tx, err := s.db.Begin()
	if err != nil {
		return nil, err
	}
	defer tx.Rollback()
	res, err := tx.Exec(`UPDATE skins SET state='ready',title=?,progress=1,reference=NULL,label='Ready to play',finished=?
       WHERE id=? AND lane=? AND lease=? AND state='working' AND expires>? AND length(bundle)=64 AND length(portrait)=64`,
		title, now, key, lane, secret, now)
	if err != nil {
		return nil, err
	}
	n, err := res.RowsAffected()
	if err != nil || n != 1 {
		return res, err
	}
	if _, err = tx.Exec("INSERT INTO skin_grades(skin,grade,animations) VALUES(?,?,?)", key, grade, strings.Join(tracks, ",")); err != nil {
		return nil, err
	}
	return res, tx.Commit()
}

// A discarded trial leaves a payment and match-history tombstone, never a
// drawable item. Erase the media references in the same transaction as the
// result. A previously won trial is permanent, even on a later loss.
func settleSkin(tx *sql.Tx, uid, key string, won bool) error {
	if stock[key] {
		return nil
	}
	if won {
		_, err := tx.Exec(`UPDATE skins SET ownership='kept' WHERE uid=? AND id=? AND state='ready'
            AND ownership IN ('trial','blended')`, uid, key)
		return err
	}
	var bundle, portrait string
	err := tx.QueryRow(`SELECT s.bundle,s.portrait FROM skins s JOIN skin_grades g ON g.skin=s.id
        WHERE s.id=? AND s.uid=? AND s.state='ready' AND s.ownership='trial' AND g.grade='imperfect'
        AND NOT EXISTS(SELECT 1 FROM rounds WHERE skin=s.id AND rank=1)`, key, uid).Scan(&bundle, &portrait)
	if errors.Is(err, sql.ErrNoRows) {
		_, err = tx.Exec(`UPDATE skins SET ownership='blended' WHERE uid=? AND id=? AND state='ready'
            AND ownership='trial' AND NOT EXISTS(SELECT 1 FROM skin_grades WHERE skin=skins.id AND grade='imperfect')`, uid, key)
		return err
	}
	if err != nil {
		return err
	}
	for _, stmt := range []string{
		"UPDATE skins SET ownership='discarded',bundle='',portrait='',reference=NULL WHERE id=?",
		"UPDATE draws SET skin='' WHERE skin=?",
		"DELETE FROM featured_trials WHERE skin=?",
		"DELETE FROM rematches WHERE skin=?",
		"DELETE FROM previews WHERE skin=?",
		"DELETE FROM studio_inputs WHERE skin=?",
		"UPDATE studio_reports SET reel=NULL,thumb=NULL,clip='',art='' WHERE skin=?",
	} {
		if _, err = tx.Exec(stmt, key); err != nil {
			return err
		}
	}
	for kind, digest := range map[string]string{"skin": bundle, "portrait": portrait} {
		if !validID(digest, 64) {
			continue
		}
		if _, err = tx.Exec("INSERT OR IGNORE INTO retired_media(kind,digest) VALUES(?,?)", kind, digest); err != nil {
			return err
		}
	}
	return nil
}

// Never block match results or the lobby tick on object storage. The origin
// has no delete endpoint for game builds. Only the trusted server makes this
// request, and only if no live, queued or partial upload shares the object.
func (s *server) retireMedia(ctx context.Context, kind, sha string) error {
	suffix := ".png"
	if kind == "skin" {
		suffix = ".pns"
	} else if kind != "portrait" {
		return errors.New("unknown media")
	}
	if !validID(sha, 64) {
		return errors.New("invalid digest")
	}
	s.media.Lock()
	defer s.media.Unlock()
	var pending, shared bool
	if err := s.db.QueryRowContext(ctx, `SELECT EXISTS(SELECT 1 FROM retired_media WHERE kind=? AND digest=?),
        EXISTS(SELECT 1 FROM skins WHERE bundle=? OR portrait=?)`, kind, sha, sha, sha).Scan(&pending, &shared); err != nil {
		return err
	}
	if !pending {
		return nil
	}
	if !shared {
		resp, err := s.store(ctx, http.MethodDelete, kind+"/"+sha+suffix, nil, "")
		if err != nil {
			return err
		}
		resp.Body.Close()
		// An authenticated delete of an absent object also returns 204.
		// A 404 could mean a permission error. Keep it pending.
		if resp.StatusCode != http.StatusNoContent {
			return errors.New("retirement not acknowledged")
		}
	}
	_, err := s.db.ExecContext(ctx, "DELETE FROM retired_media WHERE kind=? AND digest=?", kind, sha)
	return err
}

func (s *server) mediaLoop(ctx context.Context) {
	timer := time.NewTimer(0)
	defer timer.Stop()
	for {
		select {
		case <-ctx.Done():
			return
		case <-timer.C:
		}
		var kind, sha string
		delay := 30 * time.Second
		if err := s.db.QueryRowContext(ctx, "SELECT kind,digest FROM retired_media ORDER BY attempts,rowid LIMIT 1").Scan(&kind, &sha); err == nil {
			deadline, cancel := context.WithTimeout(ctx, 8*time.Second)
			err = s.retireMedia(deadline, kind, sha)
			cancel()
			if err != nil {
				// Move an unreachable object behind any fresh retirements.
				_, _ = s.db.ExecContext(ctx, "UPDATE retired_media SET attempts=attempts+1 WHERE kind=? AND digest=?", kind, sha)
			} else {
				delay = time.Second
			}
		}
		timer.Reset(delay)
	}
}
