package main

import (
	"fmt"
	"strings"
	"testing"
)

func TestAdminAccountClassification(t *testing.T) {
	a := testServer(t)
	captain, game := a.account("Captain")
	a.cfg.AdminUser = captain.ID
	web, _ := a.issue(captain, "web")
	qa, seatKey := a.account("Guide")
	ambiguous, _ := a.account("pkqa_0123456789")
	other, _ := a.issue(qa, "web")
	set := func(status int, cookie, token, origin, user, kind string) {
		t.Helper()
		r := a.roundtrip("POST", "/v1/admin/account-kind", token, encode(obj{"username": user, "kind": kind}),
			map[string]string{"Cookie": cookieName + "=" + cookie, "Origin": origin})
		if r.Code != status {
			t.Fatalf("got %d want %d (%s)", r.Code, status, r.Body.String())
		}
	}
	set(401, "", "", a.cfg.Origin, qa.Name, "test")
	set(403, other, "", a.cfg.Origin, qa.Name, "test")
	set(403, "", game, a.cfg.Origin, qa.Name, "test")
	set(403, web, "", "", qa.Name, "test")
	set(403, web, "", "https://other.invalid", qa.Name, "test")
	set(400, web, "", a.cfg.Origin, captain.Name, "test")
	set(404, web, "", a.cfg.Origin, "Unknown", "test")
	set(400, web, "", a.cfg.Origin, qa.Name, "admin")
	write := func(query string, args ...any) {
		t.Helper()
		if _, err := a.db.Exec(query, args...); err != nil {
			t.Fatal(err)
		}
	}
	art := reference()
	for i, status := range []string{"ready", "failed", "working", "queued"} {
		p := qa
		if i == 3 {
			p = ambiguous
		}
		key := "p" + id(16)
		write(`INSERT INTO skins(id,uid,prompt,rig,lane,state,created,title,portrait,queued,began,remaining,touched)
    VALUES(?,?,?,'auto','free',?,?,?,?,?,?,90,?)`, key, p.ID, p.Name+" drawing", status, a.sec(), p.Name, id(32), a.sec(), a.sec(), a.sec())
		write("INSERT INTO studio_inputs(skin,sketch) VALUES(?,?)", key, art)
	}
	write("INSERT INTO workers(lane,seen) VALUES('free',?)", a.sec())
	write("INSERT INTO rounds VALUES(?,?,'solo',1,3,?,'sol')", id(16), qa.ID, a.sec())
	a.call(200, seatKey, "social?game=1&launch="+id(16)+"&phase=battle&mode=solo&field=100&alive=70&elapsed=38", nil)
	if a.report(t, web, "view=players")["total"] != float64(3) {
		t.Fatal("name looked like a fixture but was never designated")
	}
	set(200, web, "", a.cfg.Origin, "gUiDe", "test")
	set(200, web, "", a.cfg.Origin, "Guide", "test")
	for view, n := range map[string]int{"players": 2, "players&q=guide": 0, "games": 0, "skins&filter=generated": 0, "skins&filter=requests": 1, "failed": 0, "queue": 1} {
		report := a.report(t, web, "view="+view)
		stats := report["stats"].(obj)
		if report["total"] != float64(n) || stats["players"] != float64(2) || stats["queue"] != float64(1) || stats["ready"] != float64(0) || stats["failed"] != float64(0) || stats["connected"] != float64(0) || strings.Contains(string(encode(report)), qa.Name) {
			t.Fatalf("%s leaked fixture data or counted it", view)
		}
		if view == "failed" && report["repairs"].(obj)["seen"] != float64(0) {
			t.Fatal("fixture in failure cohort")
		}
		if view == "queue" {
			entry := report["rows"].([]any)[0].(obj)
			lane := report["lanes"].(obj)["free"].(obj)
			if entry["position"] != float64(1) || entry["name"] != ambiguous.Name || lane["waiting"] != float64(1) ||
				entry["seconds"].(float64) != lane["typical"].(float64)+90 {
				t.Fatal("wrong ETA or visible place", entry, lane)
			}
		}
	}
	for i := 1; i <= 3; i++ {
		for _, suffix := range []string{"", "/sketch", "/reference", "/reel", "/preview", "/earlier"} {
			a.web(t, web, fmt.Sprintf("/v1/admin/studio/%d%s", i, suffix), 404)
		}
	}
	a.web(t, web, "/v1/admin/portrait/1", 404)
	if a.call(200, seatKey, "stats", nil)["wins"] != float64(1) {
		t.Fatal("account changed")
	}
	if a.estimate("free", 0).Waiting != 2 {
		t.Fatal("changed live queue")
	}
	set(200, web, "", a.cfg.Origin, qa.Name, "player")
	if a.report(t, web, "view=players&q=guide")["total"] != float64(1) || a.report(t, web, "view=failed")["total"] != float64(1) {
		t.Fatal("did not restore")
	}
	a.web(t, web, "/v1/admin/studio/1/sketch", 200)
}

func TestAdminMixedRoster(t *testing.T) {
	a := testServer(t)
	admin, _ := a.account("Manager")
	qa, _ := a.account("PlayerOne")
	p, _ := a.account("PlayerTwo")
	web, _ := a.issue(admin, "web")
	a.cfg.AdminUser = admin.ID
	if _, err := a.db.Exec("INSERT INTO account_kinds VALUES(?,'test','fixture',?)", qa.ID, a.sec()); err != nil {
		t.Fatal(err)
	}
	seats := []seat{{player: qa, Team: 1}, {player: p, Team: 1}}
	a.lobby.Lock()
	a.lobby.matches["test-only"] = &reservation{seats: seats[:1], peers: map[int]*peer{0: {}}}
	a.lobby.matches["mixed"] = &reservation{seats: seats, peers: map[int]*peer{0: {}, 1: {}}}
	a.lobby.seen[qa.ID] = a.sec()
	a.lobby.game[qa.ID] = a.sec()
	a.lobby.Unlock()
	result := a.report(t, web, "view=games")
	content := string(encode(result))
	if result["total"] != float64(1) || strings.Contains(content, qa.Name) || !strings.Contains(content, p.Name) || result["stats"].(obj)["connected"] != float64(1) || result["stats"].(obj)["online"] != float64(1) {
		t.Fatal("mixed roster wrong", content)
	}
	if len(a.lobby.matches["mixed"].seats) != 2 || len(a.lobby.matches["test-only"].peers) != 1 {
		t.Fatal("modified match state")
	}
}
