package main

import (
	"context"
	"database/sql"
	"encoding/json"
	"regexp"
)

// Stable across releases. Slot = (family*3 + variant)*5 + tier.
// The last three slots count non-gun credits separately.
const (
	weaponHammer = 75
	weaponCar    = 76
	weaponBarrel = 77
)

var weaponBuild = regexp.MustCompile(`^[0-9]{1,3}\.[0-9]{1,3}\.[0-9]{1,4}$`)

type weaponSample struct {
	Build string
	Rows  [][]int
	Bots  int
	AI    [][]int
}

// Treat the counters as observations, never as authority for score, loot or
// ownership. Discard invalid or future formats without losing a valid result.
func validUsage(rows [][]int, shooters, humans, field, expected int) bool {
	if len(rows) > weaponBarrel+1 || shooters <= 0 {
		return false
	}
	var seen [weaponBarrel + 1]bool
	var shots, damage, knocks, elims, humanElims int
	for _, v := range rows {
		if len(v) != 7 || v[0] < 0 || v[0] > weaponBarrel || seen[v[0]] {
			return false
		}
		seen[v[0]] = true
		for _, x := range v[1:] {
			if x < 0 || x > 10000000 {
				return false
			}
		}
		if v[2] > v[1] || v[6] > v[5] || (v[0] >= weaponCar && v[1] != 0) ||
			v[1]+v[3]+v[4]+v[5] == 0 || (v[0] < weaponCar && v[1] == 0) ||
			(v[0] < weaponCar && v[2] == 0 && (v[3] > 0 || v[4] > 0 || v[5] > 0)) {
			return false
		}
		shots += v[1]
		damage += v[3]
		knocks += v[4]
		elims += v[5]
		humanElims += v[6]
	}
	// Keep room for repeated knockdowns, recalls and multi-target volleys.
	if shots > shooters*30000 || damage > shooters*250000 || knocks > field*10 || elims > field*2 || humanElims > humans*10 {
		return false
	}
	if expected >= 0 {
		return elims == expected && (humans > 1 || humanElims == 0)
	}
	return true
}

func storeWeapons(tx *sql.Tx, match, uid string, count, field, humans int, raw json.RawMessage) error {
	var sample weaponSample
	if len(raw) == 0 || len(raw) > 16<<10 || json.Unmarshal(raw, &sample) != nil || !weaponBuild.MatchString(sample.Build) ||
		sample.Rows == nil || !validUsage(sample.Rows, 1, humans, field, count) {
		return nil
	}
	if _, err := tx.Exec("INSERT INTO weapon_samples(match,uid,build) VALUES(?,?,?)", match, uid, sample.Build); err != nil {
		return err
	}
	// One combined bot tally, sent with the last human result. The partial
	// unique index also protects against a second sender for the same match.
	withBots := sample.Bots > 0 && sample.Bots <= field-humans && sample.AI != nil && validUsage(sample.AI, sample.Bots, humans, field, -1)
	if withBots {
		result, err := tx.Exec("UPDATE OR IGNORE weapon_samples SET bots=? WHERE match=? AND uid=?", sample.Bots, match, uid)
		if err != nil {
			return err
		}
		n, err := result.RowsAffected()
		if err != nil {
			return err
		}
		withBots = n == 1
	}
	if len(sample.Rows) == 0 && (!withBots || len(sample.AI) == 0) {
		return nil
	}
	stmt, err := tx.Prepare("INSERT INTO weapon_usage(match,uid,bot,slot,shots,hits,damage,knocks,elims,vs_players) VALUES(?,?,?,?,?,?,?,?,?,?)")
	if err != nil {
		return err
	}
	defer stmt.Close()
	for bot, rows := range [][][]int{sample.Rows, sample.AI} {
		if bot == 1 && !withBots {
			break
		}
		for _, v := range rows {
			if _, err = stmt.Exec(match, uid, bot, v[0], v[1], v[2], v[3], v[4], v[5], v[6]); err != nil {
				return err
			}
		}
	}
	return nil
}

// Resolve account classification at read time. Use a single snapshot so a
// match completing during refresh cannot skew the displayed sample size.
func (s *server) adminWeapons(ctx context.Context, now int64, days int, mode, build string, data obj) error {
	since := int64(0)
	if days > 0 {
		since = now - int64(days*86400)
	}
	tx, err := s.db.BeginTx(ctx, &sql.TxOptions{ReadOnly: true})
	if err != nil {
		return err
	}
	defer tx.Rollback()
	builds := []string{}
	versions, err := tx.QueryContext(ctx, `SELECT w.build FROM weapon_samples w JOIN admin_players p ON p.id=w.uid
        JOIN rounds r USING(match,uid) GROUP BY w.build ORDER BY max(r.played) DESC LIMIT 32`)
	if err != nil {
		return err
	}
	defer versions.Close()
	for versions.Next() {
		var v string
		if err = versions.Scan(&v); err != nil {
			return err
		}
		builds = append(builds, v)
	}
	if err = versions.Err(); err != nil {
		return err
	}
	query := ` FROM rounds r JOIN admin_players p ON p.id=r.uid JOIN weapon_samples s USING(match,uid) `
	where := " WHERE r.played>=?"
	args := []any{since}
	if mode != "" {
		where += " AND r.mode=?"
		args = append(args, mode)
	}
	if build != "" {
		where += " AND s.build=?"
		args = append(args, build)
	}
	var matches, players, entries, bots, withBots int
	if err = tx.QueryRowContext(ctx, `SELECT count(DISTINCT r.match),count(DISTINCT r.uid),count(*),coalesce(sum(s.bots),0),
        count(*) FILTER(WHERE s.bots>0)`+query+where, args...).Scan(&matches, &players, &entries, &bots, &withBots); err != nil {
		return err
	}
	rows, err := tx.QueryContext(ctx, `SELECT u.bot,u.slot,sum(u.shots),sum(u.hits),sum(u.damage),sum(u.knocks),sum(u.elims),sum(u.vs_players)`+
		query+` JOIN weapon_usage u USING(match,uid)`+where+` GROUP BY u.bot,u.slot ORDER BY u.bot,u.slot`, args...)
	if err != nil {
		return err
	}
	defer rows.Close()
	out := []obj{}
	for rows.Next() {
		var bot, slot, shots, hits, damage, knocks, elims, human int
		if err = rows.Scan(&bot, &slot, &shots, &hits, &damage, &knocks, &elims, &human); err != nil {
			return err
		}
		out = append(out, obj{"bot": bot != 0, "slot": slot, "shots": shots, "hits": hits, "damage": damage, "knocks": knocks, "elims": elims, "vsPlayers": human})
	}
	if err = rows.Err(); err != nil {
		return err
	}
	data["builds"], data["rows"], data["total"] = builds, out, len(out)
	data["sample"] = obj{"matches": matches, "players": players, "entries": entries, "bots": bots, "botMatches": withBots}
	return tx.Commit()
}
