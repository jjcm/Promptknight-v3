package main

import (
	"bytes"
	"fmt"
	"strings"
	"testing"
)

func TestPublicShowcase(t *testing.T) {
	a := testServer(t)
	player1, token := a.account("BlueJay")
	maker, _ := a.account("Artist")
	qa, _ := a.account("Tester")
	a.account("Spectator")
	must := func(sql string, args ...any) {
		t.Helper()
		if _, err := a.db.Exec(sql, args...); err != nil {
			t.Fatal(err)
		}
	}
	must("INSERT INTO account_kinds VALUES(?,'test','admin',?)", qa.ID, a.sec())
	asset := []byte("only a generated portrait")
	image := digest(asset)
	a.files.Store("/portrait/"+image+".png", asset)
	bundle := strings.Repeat("f", 64)
	makeSkin := func(p player, title, state, ownership, portrait string) string {
		skin := "p" + id(16)
		must(`INSERT INTO skins(id,uid,title,prompt,rig,lane,state,ownership,bundle,portrait,created,reference)
        VALUES(?,?,?,'private text','auto','free',?,?,?,?,?,x'0001')`, skin, p.ID, title, state, ownership, bundle, portrait, a.sec())
		return skin
	}
	won := makeSkin(maker, "Sky Whale", "ready", "blended", image)
	kept := makeSkin(maker, "Sky Whale", "ready", "kept", id(32))
	hidden := []string{
		makeSkin(player1, "SecretTrial", "ready", "trial", id(32)),
		makeSkin(player1, "SecretLost", "ready", "discarded", id(32)),
		makeSkin(player1, "SecretFailed", "failed", "blended", id(32)),
		makeSkin(qa, "SecretTester", "ready", "kept", id(32)),
		"private_skin",
	}
	play := func(p player, key, mode string, rank, kills int, age int64) {
		must("INSERT INTO rounds VALUES(?,?,?,?,?,?,?)", id(16), p.ID, mode, rank, kills, a.sec()-age, key)
	}
	play(qa, won, "solo", 1, 99, 1)
	play(maker, won, "solo", 3, 1, 700000)
	play(maker, kept, "solo", 1, 4, 2)
	play(player1, won, "solo", 1, 7, 1)
	play(player1, won, "party", 5, 3, 2)
	play(player1, "sol", "party", 1, 1, 3)
	play(player1, "kiko", "solo", 4, 0, 4)
	for i, sk := range hidden {
		play(player1, sk, "party", 21+i, 1, int64(20+i))
	}
	const path = "/v1/players/bLUEjay"
	open := a.roundtrip("GET", path, "", nil, nil)
	signed := a.roundtrip("GET", path, token, nil, nil)
	if open.Code != 200 || open.Header().Get("Cache-Control") != "no-store" || !bytes.Equal(open.Body.Bytes(), signed.Body.Bytes()) {
		t.Fatal(open.Code, open.Body.String())
	}
	board := a.roundtrip("GET", "/v1/leaderboard/skins", "", nil, nil)
	if board.Code != 200 {
		t.Fatal(board.Code, board.Body.String())
	}
	for _, private := range []string{"@", token, player1.ID, maker.ID, qa.ID, "Secret", "private", image, bundle, "prompt", "reference", "played", "uid", won, kept, "Artist", "Tester", "Spectator", "matchId", "account"} {
		if bytes.Contains(open.Body.Bytes(), []byte(private)) || bytes.Contains(board.Body.Bytes(), []byte(private)) {
			t.Errorf("private field %q", private)
		}
	}
	data := a.call(200, "", "players/BlueJay", nil)
	p := data["player"].(obj)
	if p["username"] != "BlueJay" || p["rank"] != 1. || p["matches"] != 9. || p["wins"] != 2. || len(p) != 6 {
		t.Fatal(p)
	}
	splits := data["records"].(obj)
	if splits["solo"].(obj)["matches"] != 2. || splits["party"].(obj)["wins"] != 1. || splits["recent"].(obj)["topTen"] != 4. {
		t.Fatal(splits)
	}
	gallery := data["skins"].([]any)
	if len(gallery) != 2 {
		t.Fatal(gallery)
	}
	s := gallery[0].(obj)
	if s["title"] != "Sky Whale" || s["matches"] != 2. || s["wins"] != 1. || s["averagePlace"] != 3. || s["eliminations"] != 10. || gallery[1].(obj)["image"] != "/assets/cast/sol.webp" {
		t.Fatal(gallery)
	}
	if items := a.call(200, "", "players/Artist", nil)["skins"].([]any); len(items) != 1 || items[0].(obj)["eliminations"] != 4. {
		t.Fatal(items)
	}
	for _, key := range []string{"Tester", "Spectator", "NoSuch", "xx", "two+words"} {
		a.call(404, "", "players/"+key, nil)
	}
	if html := a.roundtrip("GET", "/players/BlueJay", "", nil, nil); html.Code != 200 || !strings.Contains(html.Body.String(), `id="main"`) {
		t.Fatal("profile shell")
	}
	skins := func(query string) []any { return a.call(200, "", "leaderboard/skins"+query, nil)["skins"].([]any) }
	b := skins("")
	if len(b) != 4 || b[0].(obj)["rank"] != 1. || b[1].(obj)["rank"] != 1. || b[2].(obj)["rank"] != 3. || b[3].(obj)["wins"] != 0. {
		t.Fatal(b)
	}
	if b[2].(obj)["players"] != 2. || b[2].(obj)["wins"] != 1. || b[2].(obj)["matches"] != 3. || b[2].(obj)["eliminations"] != 11. {
		t.Fatal(b)
	}
	if subset := skins("?q=SKY+whale"); len(subset) != 2 || subset[1].(obj)["rank"] != 3. {
		t.Fatal(subset)
	}
	if subset := skins("?period=week&mode=solo&q=whale"); len(subset) != 2 || subset[1].(obj)["wins"] != 1. || subset[1].(obj)["matches"] != 1. {
		t.Fatal(subset)
	}
	for _, q := range []string{"?q=_", "?q=%25", "?page=2", "?min=5"} {
		if got := skins(q); len(got) > 0 {
			t.Fatal(q, got)
		}
	}
	for _, q := range []string{"?mode=pvp", "?page=0", "?min=2", "?q=bad%00name", "?q=" + strings.Repeat("a", 33)} {
		a.call(400, "", "leaderboard/skins"+q, nil)
	}
	portrait := s["image"].(string)
	if got := a.roundtrip("GET", portrait, "", nil, nil); got.Code != 200 || !bytes.Equal(got.Body.Bytes(), asset) {
		t.Fatal(got.Code, got.Body.String())
	}
	for _, q := range []string{"xyz", image, won, id(12)} {
		if got := a.roundtrip("GET", "/v1/showcase/"+q, "", nil, nil); got.Code != 404 {
			t.Fatal("unlisted", got.Code)
		}
	}
	must("INSERT INTO account_kinds VALUES(?,'test','admin',?)", maker.ID, a.sec())
	if a.roundtrip("GET", portrait, "", nil, nil).Code != 404 || len(skins("?q=Whale")) != 0 {
		t.Fatal("unlisted portrait remains accessible")
	}
	for i := 0; i < boardSize+2; i++ {
		key := makeSkin(player1, fmt.Sprintf("Example %02d", i), "ready", "kept", id(32))
		for j := 0; j < 5; j++ {
			play(player1, key, "party", 1, 1, 0)
		}
	}
	last := skins("?page=2&min=5")
	if len(last) != 2 || last[0].(obj)["title"] != "Example 25" || last[1].(obj)["rank"] != 1. {
		t.Fatal(last)
	}
	if r := a.call(200, "", "players/BlueJay", nil)["records"].(obj)["recent"].(obj); r["matches"] != 10. || r["wins"] != 10. {
		t.Fatal(r)
	}
}
