package main

import (
	"bytes"
	"fmt"
	"testing"
)

func TestPublicLeaderboard(t *testing.T) {
	a := testServer(t)
	north, token := a.account("North")
	east, _ := a.account("East_One")
	west, _ := a.account("West")
	south, _ := a.account("South")
	test, _ := a.account("Guide")
	a.account("Spectator")
	exec := func(sql string, args ...any) {
		t.Helper()
		if _, err := a.db.Exec(sql, args...); err != nil {
			t.Fatal(err)
		}
	}
	exec("INSERT INTO account_kinds VALUES(?, 'test', 'admin', ?)", test.ID, a.sec())
	round := func(p player, mode string, rank, kills int, age int64) {
		t.Helper()
		exec("INSERT INTO rounds VALUES(?,?,?,?,?,?,?)", id(16), p.ID, mode, rank, kills, a.sec()-age, "private_skin")
	}
	round(test, "party", 1, 80, 0)
	round(test, "solo", 1, 50, 0)
	round(east, "solo", 1, 3, 7*86400+1)
	round(east, "party", 1, 4, 1)
	round(west, "party", 1, 7, 1)
	round(west, "solo", 6, 1, 1)
	round(north, "solo", 1, 8, 7*86400)
	round(south, "solo", 2, 25, 3)
	const base = "leaderboard"
	read := func(query string) []any {
		t.Helper()
		return a.call(200, "", base+query, nil)["players"].([]any)
	}
	list := read("")
	if len(list) != 4 {
		t.Fatal(list)
	}
	for i, name := range []string{"East_One", "North", "West", "South"} {
		p := list[i].(obj)
		if len(p) != 6 || p["username"] != name || p["rank"] != float64([]int{1, 2, 2, 4}[i]) {
			t.Fatal(p)
		}
	}
	if list[2].(obj)["averagePlace"] != 3.5 || list[2].(obj)["matches"] != 2. || list[0].(obj)["wins"] != 2. || list[2].(obj)["eliminations"] != 8. {
		t.Fatal(list)
	}
	if week := read("?period=week"); week[0].(obj)["username"] != "North" || week[2].(obj)["username"] != "East_One" {
		t.Fatal(week)
	}
	if party := read("?mode=party"); len(party) != 2 || party[0].(obj)["username"] != "West" {
		t.Fatal(party)
	}
	if subset := read("?period=week&mode=solo"); len(subset) != 3 || subset[0].(obj)["username"] != "North" {
		t.Fatal(subset)
	}
	if match := read("?q=WESt"); len(match) != 1 || match[0].(obj)["rank"] != 2. {
		t.Fatal(match)
	}
	if match := read("?q=_"); len(match) != 1 || match[0].(obj)["username"] != "East_One" {
		t.Fatal(match)
	}
	for _, empty := range []string{"?q=Spectator", "?q=Guide", "?page=2"} {
		if len(read(empty)) != 0 {
			t.Fatal(empty)
		}
	}
	for _, bad := range []string{"?period=forever", "?mode=admin", "?q=%25", "?q=two+words", "?q=abcdefghijklmnopqrs", "?page=-1", "?page=40001", "?page=0", "?page=text"} {
		a.call(400, "", base+bad, nil)
	}
	open := a.roundtrip("GET", "/v1/leaderboard", "", nil, nil)
	signed := a.roundtrip("GET", "/v1/leaderboard", token, nil, nil)
	if !bytes.Equal(open.Body.Bytes(), signed.Body.Bytes()) || open.Header().Get("Cache-Control") != "no-store" {
		t.Fatal("personalized response or stale cache")
	}
	for _, private := range []string{north.ID, test.ID, "@", "Guide", "Spectator", "private_skin", "email", "account", "uid", "matchId", "played", token} {
		if bytes.Contains(open.Body.Bytes(), []byte(private)) {
			t.Fatalf("private field %q", private)
		}
	}
	page := a.roundtrip("GET", "/leaderboard", "", nil, nil)
	if page.Code != 200 || !bytes.Contains(page.Body.Bytes(), []byte("id=\"main\"")) {
		t.Fatal("no direct route")
	}
	for i := 0; i < boardSize; i++ {
		u, _ := a.account(fmt.Sprintf("Pilot%02d", i))
		round(u, "solo", 2, 0, 2)
	}
	if empty := a.call(200, "", base+"?page=3", nil); empty["total"] != float64(boardSize+4) || len(empty["players"].([]any)) != 0 {
		t.Fatal("out-of-range page lost the field size")
	}
	two := a.call(200, "", base+"?page=2", nil)
	last := two["players"].([]any)
	if two["total"] != float64(boardSize+4) || len(last) != 4 || last[0].(obj)["rank"] != 5. || last[0].(obj)["username"] != "Pilot21" {
		t.Fatal(two)
	}
	exec("UPDATE account_kinds SET kind='player' WHERE uid=?", test.ID)
	if read("")[0].(obj)["username"] != "Guide" {
		t.Fatal("account kind change missing")
	}
}
