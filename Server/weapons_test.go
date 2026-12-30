package main

import (
	"encoding/json"
	"strings"
	"testing"
)

func TestWeaponBalance(t *testing.T) {
	a := testServer(t)
	admin, game := a.account("Curator")
	a.cfg.AdminUser = admin.ID
	web, _ := a.issue(admin, "web")
	other, otherKey := a.account("Gunner")
	stranger, _ := a.issue(other, "web")
	path := "/v1/admin?view=weapons"
	a.web(t, stranger, path, 403)
	a.web(t, game, path, 403)
	for _, suffix := range []string{"&mode=local", "&days=-2", "&build=%3F"} {
		a.web(t, web, path+suffix, 400)
	}
	submit := func(uid, key string, kills int, stats any) obj {
		q := obj{"match": id(16), "mode": "solo", "scores": []obj{{"id": uid, "rank": 7, "skin": a.drawKey(key), "eliminations": kills, "weapons": stats}}}
		a.call(200, key, "results", q)
		return q
	}
	usage := func() obj {
		return obj{"build": "0.8.4", "rows": [][]int{{74, 7, 4, 411, 1, 2, 0}, {75, 9, 1, 31, 0, 0, 0}, {76, 0, 0, 100, 0, 1, 0}},
			"bots": 99, "ai": [][]int{{2, 211, 32, 300, 0, 2, 1}}}
	}
	q := submit(other.ID, otherKey, 3, usage())
	a.call(200, otherKey, "results", q)
	invalid := usage()
	invalid["rows"] = [][]int{{75, 1, 1, 30, 0, 0, 0}, {75, 3, 1, 130, 1, 1, 0}}
	submit(admin.ID, game, 1, invalid)
	submit(admin.ID, game, 0, "wrong type")
	submit(admin.ID, game, 4, usage())
	submit(admin.ID, game, 0, nil)
	d := a.report(t, web, "view=weapons&mode=solo&build=0.8.4")
	sample := d["sample"].(obj)
	if sample["matches"] != 1. || sample["entries"] != 1. || sample["bots"] != 99. || sample["players"] != 1. {
		t.Fatal(sample)
	}
	rows := d["rows"].([]any)
	if len(rows) != 4 || rows[0].(obj)["slot"] != 74. || rows[0].(obj)["elims"] != 2. || rows[0].(obj)["hits"] != 4. ||
		rows[3].(obj)["bot"] != true || rows[3].(obj)["vsPlayers"] != 1. {
		t.Fatal(rows)
	}
	raw, _ := json.Marshal(d)
	if strings.Contains(string(raw), other.ID) || strings.Contains(string(raw), other.Name) {
		t.Fatal("player attribution leaked")
	}
	for _, s := range []string{"&mode=party", "&build=0.8.3"} {
		if a.report(t, web, "view=weapons"+s)["total"] != 0. {
			t.Fatal("filters", s)
		}
	}
	if _, err := a.db.Exec("INSERT OR REPLACE INTO account_kinds VALUES(?,'test','admin',?)", other.ID, a.sec()); err != nil {
		t.Fatal(err)
	}
	if a.report(t, web, "view=weapons")["total"] != 0. {
		t.Fatal("test player counted")
	}
	if _, err := a.db.Exec("DELETE FROM account_kinds WHERE uid=?", other.ID); err != nil {
		t.Fatal(err)
	}
	a.step.Add(86402)
	if a.report(t, web, "view=weapons&days=1")["total"] != 0. {
		t.Fatal("day window")
	}
	submit(admin.ID, game, 0, obj{"build": "0.8.5", "rows": [][]int{}})
	d = a.report(t, web, "view=weapons&days=0")
	if d["sample"].(obj)["entries"] != 2. || d["total"] != 4. {
		t.Fatal("empty rounds or replay", d)
	}
	if _, err := a.db.Exec("DELETE FROM rounds WHERE uid=?", other.ID); err != nil {
		t.Fatal(err)
	}
	var left int
	if err := a.db.QueryRow("SELECT count(*) FROM weapon_usage").Scan(&left); err != nil || left != 0 {
		t.Fatal("stale weapon rows", left, err)
	}
}

func TestWeaponValidation(t *testing.T) {
	for _, v := range [][]int{{}, {-1, 1, 0, 0, 0, 0, 0}, {78, 2, 1, 3, 0, 1, 0}, {0, 1, 2, 10, 0, 1, 0}, {2, 0, 0, 0, 0, 1, 0},
		{3, 1, 1, -5, 0, 0, 0}, {0, 100000000, 1, 1, 0, 0, 0}, {76, 1, 0, 0, 0, 0, 0}, {74, 2, 2, 100, 0, 0, 1}} {
		if validUsage([][]int{v}, 1, 1, 100, -1) {
			t.Fatal(v)
		}
	}
	// A human in solo cannot eliminate a second human. Bots can.
	againstHuman := [][]int{{51, 1, 1, 200, 0, 1, 1}}
	if validUsage(againstHuman, 1, 1, 100, 1) || !validUsage(againstHuman, 1, 1, 100, -1) {
		t.Fatal("solo attribution")
	}
	// Multiple pellets can knock or eliminate more than one target with a single shot.
	if !validUsage([][]int{{47, 1, 1, 150, 2, 2, 1}}, 1, 3, 100, 2) {
		t.Fatal("multi-target shotgun")
	}
}

func TestWeaponBotsOnce(t *testing.T) {
	a := testServer(t)
	first, _ := a.account("Shore")
	last, _ := a.account("Grove")
	tx, err := a.db.Begin()
	if err != nil {
		t.Fatal(err)
	}
	defer tx.Rollback()
	match := id(16)
	for _, uid := range []string{first.ID, last.ID} {
		if _, err = tx.Exec("INSERT INTO rounds VALUES(?,?,'party',1,1,?,'sol')", match, uid, a.sec()); err != nil {
			t.Fatal(err)
		}
		if err = storeWeapons(tx, match, uid, 1, 100, 2, json.RawMessage(`{"build":"0.8.4","rows":[[0,9,3,100,0,1,0]],"bots":98,"ai":[[1,100,20,600,0,4,1]]}`)); err != nil {
			t.Fatal(err)
		}
	}
	var players, bots int
	if err = tx.QueryRow("SELECT sum(elims) FILTER(WHERE bot=0),sum(elims) FILTER(WHERE bot=1) FROM weapon_usage").Scan(&players, &bots); err != nil || players != 2 || bots != 4 {
		t.Fatal(players, bots, err)
	}
}
