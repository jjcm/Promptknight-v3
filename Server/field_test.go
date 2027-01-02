package main

import (
	"bytes"
	"context"
	"encoding/json"
	"fmt"
	"net/http/httptest"
	"reflect"
	"testing"
	"time"

	"github.com/coder/websocket"
)

// Use the public API and the actual local relay, without opening game clients
// or creating persistent accounts. A reservation is not a simulation benchmark.
func TestHundredHumanSeats(t *testing.T) {
	a := testServer(t)
	const size = 100
	players := make([]player, size)
	tokens := make([]string, size)
	skins := make([]string, size)
	people := map[string]int{}
	for i := range players {
		players[i], tokens[i] = a.account(fmt.Sprintf("Guest_%03d", i))
		skins[i] = a.drawKey(tokens[i])
		people[players[i].ID] = i
		a.call(200, tokens[i], "social?game=1", nil)
	}
	action := func(expect, i int, op string, j int) {
		t.Helper()
		a.call(expect, tokens[i], "party?game=1&wire=9", obj{"action": op, "username": players[j].Name, "ready": true, "skin": skins[i]})
	}
	add := func(i, j int) {
		a.call(200, tokens[i], "friends", obj{"action": "add", "username": players[j].Name})
		a.call(200, tokens[j], "friends", obj{"action": "accept", "username": players[i].Name})
	}
	for i := 0; i < size; i += 4 {
		for j := i + 1; j < i+4; j++ {
			add(i, j)
			action(200, i, "invite", j)
			action(200, j, "accept", i)
		}
		if i == 0 {
			add(0, 4)
			action(409, 0, "invite", 4)
		}
		for j := i + 1; j < i+4; j++ {
			action(200, j, "ready", j)
		}
		action(200, i, "queue", i)
		a.lobby.tick()
		if i+4 < size && len(a.lobby.matches) > 0 {
			t.Fatal("started before the queue window closed")
		}
	}
	match := func(i int) obj {
		t.Helper()
		m, ok := a.call(200, tokens[i], "social?game=1&history=1", nil)["match"].(obj)
		if !ok || m["field"] != float64(size) || len(m["seats"].([]any)) != size {
			t.Fatalf("member %d missing", i)
		}
		return m
	}
	m := match(0)
	matchID := m["id"].(string)
	host := people[m["seats"].([]any)[0].(obj)["id"].(string)]
	a.call(200, tokens[host], "party?game=1&wire=9", obj{"action": "hosting", "match": matchID})
	tickets := make([]string, size)
	for i := range players {
		r := match(i)
		slot := int(r["slot"].(float64))
		if r["id"] != matchID || !r["hosting"].(bool) || slot%4 != i%4 || tickets[slot] != "" {
			t.Fatal("broken reservation")
		}
		tickets[slot] = r["ticket"].(string)
		for j, item := range r["seats"].([]any) {
			seat := item.(obj)
			if seat["team"] != float64(1+j/4) || (seat["proof"] != nil) != (slot == 0 || slot == j) || seat["ticket"] != nil {
				t.Fatal("invalid team or permission")
			}
			if id, ok := people[seat["id"].(string)]; !ok || (id/4 == i/4) != (j/4 == slot/4) {
				t.Fatal("split party")
			}
		}
	}
	// Once the client has validated the frozen roster, each one-second
	// poll only needs the live hosting flag and the usual social updates.
	fullBytes, knownBytes := 0, 0
	for _, token := range tokens {
		const path = "/v1/social?game=1&history=1"
		full := a.roundtrip("GET", path, token, nil, nil)
		known := a.roundtrip("GET", path, token, nil, map[string]string{"X-PK-Known-Match": matchID})
		fullBytes += full.Body.Len()
		knownBytes += known.Body.Len()
		var got, want obj
		if full.Code != 200 || known.Code != 200 || json.Unmarshal(full.Body.Bytes(), &want) != nil {
			t.Fatal("failed social poll")
		}
		want["match"] = obj{"id": matchID, "hosting": true}
		if json.Unmarshal(known.Body.Bytes(), &got) != nil || !reflect.DeepEqual(got, want) {
			t.Fatal("unexpected change to known match heartbeat")
		}
	}
	t.Logf("100 social response bodies, full %d bytes, known %d bytes", fullBytes, knownBytes)
	if knownBytes >= fullBytes {
		t.Fatal("known match still transfers the roster")
	}
	checkRelay(t, a, matchID, tickets)
	// Report every score one by one, as a host does when players leave
	// at different times. Retry the whole round in one idempotent batch.
	var scores []obj
	for i, p := range players {
		scores = append(scores, obj{"id": p.ID, "skin": skins[i], "rank": i + 1, "eliminations": 1})
	}
	report := func(status int, rows []obj) {
		a.call(status, tokens[host], "results", obj{"mode": "party", "match": matchID, "scores": rows})
	}
	scores[0]["rank"] = 101
	report(400, scores[:1])
	scores[0]["rank"] = 1
	for i := range scores {
		report(200, scores[i:i+1])
	}
	report(200, scores)
	var n, high int
	if err := a.db.QueryRow("SELECT COUNT(*), MAX(rank) FROM rounds WHERE match=?", matchID).Scan(&n, &high); err != nil || n != size || high != size {
		t.Fatal("result mismatch", n, high, err)
	}
	t.Logf("%d parties, %d scores", size/4, n)
}

func TestFullAndLegacyGroupsAndRoomForAFour(t *testing.T) {
	a := testServer(t)
	l := a.lobby
	// 99 singles, a quad which cannot fit, then one more single.
	// The quad must remain together in its own game. A legacy party
	// in the same private pool must stay in its own 32-fighter field.
	var ids []string
	for i := 0; i < 102; i++ {
		p := &party{Pool: "7/abc", Since: a.sec() - 12}
		members := 1
		if i == 99 {
			members = 4
		}
		if i == 101 {
			p.Pool = "6/abc"
		}
		for j := 0; j < members; j++ {
			k := fmt.Sprintf("%032x", len(ids)+1)
			ids = append(ids, k)
			p.Members = append(p.Members, member{player: player{k, "Pilot"}, Skin: "sol", Ready: true})
			l.groups[k] = p
			l.game[k] = a.sec()
		}
	}
	l.tick()
	if len(l.matches) != 3 {
		t.Fatalf("expected 3 groups, got %d", len(l.matches))
	}
	for i, k := range ids {
		m := l.current[k]
		if m == nil {
			t.Fatal("missing seat")
		}
		switch {
		case i < 99 || i == 103:
			if len(m.seats) != 100 || m.field != 100 {
				t.Fatal("missing human")
			}
		case i == 104:
			if len(m.seats) != 1 || m.field != 32 {
				t.Fatal("legacy party")
			}
		default:
			if len(m.seats) != 4 || m != l.current[ids[99]] || m.field != 100 {
				t.Fatal("party split")
			}
		}
	}
}

func TestKnownMatchHeartbeat(t *testing.T) {
	a := testServer(t)
	p, token := a.account("Heartbeat")
	key := a.drawKey(token)
	a.call(200, token, "social?game=1", nil)
	const path = "/v1/social?game=1"
	poll := func(path, known string) obj {
		t.Helper()
		r := a.roundtrip("GET", path, token, nil, map[string]string{"X-PK-Known-Match": known})
		var result obj
		if r.Code != 200 || json.Unmarshal(r.Body.Bytes(), &result) != nil {
			t.Fatal("social poll failed")
		}
		m, _ := result["match"].(obj)
		return m
	}
	last := ""
	for _, wire := range []string{"21", "21", "20", "20", "19", "19", "18", "18", "17", "17", "16", "16", "15", "15", "14", "14", "13", "13", "12", "12", "11", "11", "10", "10", "9", "9", "8", "8", "7", "7", "2", "3", "4", "5", "6"} {
		a.call(200, token, "party?game=1&wire="+wire, obj{"action": "queue", "skin": key})
		a.step.Add(13)
		a.lobby.tick()
		match := poll(path, last)
		if match["ticket"] == nil || match["proof"] == nil || match["seats"].([]any)[0].(obj)["id"] != p.ID {
			t.Fatal("missing initial or replacement roster", wire)
		}
		last = match["id"].(string)
		known := poll(path, last)
		if wire == "7" || wire == "8" || wire == "9" || wire == "10" || wire == "11" || wire == "12" || wire == "13" || wire == "14" || wire == "15" || wire == "16" || wire == "17" || wire == "18" || wire == "19" || wire == "20" || wire == "21" {
			if !reflect.DeepEqual(known, obj{"id": last, "hosting": false}) {
				t.Fatal("missing host wait state")
			}
		} else if !reflect.DeepEqual(known, match) {
			t.Fatal("changed legacy roster", wire)
		}
		if poll("/v1/social", last) != nil {
			t.Fatal("browser received a match")
		}
		a.call(200, token, "party?game=1", obj{"action": "finish", "match": last})
		if poll(path, last) != nil {
			t.Fatal("closed match still visible")
		}
	}
}

func TestProtocolCapacity(t *testing.T) {
	for _, pool := range []string{"7/", "8/party", "9/", "9/group", "10/", "10/group", "11/", "11/group", "12/", "12/group", "13/", "13/group", "14/", "14/group", "15/", "15/group", "16/", "16/group", "17/", "17/group", "18/", "18/group", "19/", "19/group", "20/", "20/group", "21/", "21/group"} {
		if seats, field := capacity(pool); seats != 100 || field != 100 {
			t.Fatalf("wrong capacity for %q: %d / %d", pool, seats, field)
		}
	}
	for _, pool := range []string{"6/", "9", "11", "12", "13", "14", "15", "16", "17", "18", "19", "20", "21", "22/", "90/unrecognized", "97/"} {
		if seats, field := capacity(pool); seats != 8 || field != 32 {
			t.Fatalf("unexpected full field for %q", pool)
		}
	}
}

// Every registered slot can exchange datagrams with the host, including observers.
func checkRelay(t *testing.T, a *testAPI, matchID string, tickets []string) {
	t.Helper()
	size := len(tickets)
	ctx, cancel := context.WithTimeout(context.Background(), 30*time.Second)
	defer cancel()
	relay := httptest.NewServer(a.h)
	defer relay.Close()
	conns := make([]*websocket.Conn, size)
	for i := range conns {
		c, _, err := websocket.Dial(ctx, "ws"+relay.URL[4:]+"/v1/relay", nil)
		if err != nil {
			t.Fatal(i, err)
		}
		defer c.CloseNow()
		conns[i] = c
		if err := c.Write(ctx, websocket.MessageText, encode(obj{"slot": i, "ticket": tickets[i], "match": matchID})); err != nil {
			t.Fatal(err)
		}
		if k, p, err := c.Read(ctx); err != nil || k != websocket.MessageText || string(p) != "ready" {
			t.Fatal("socket", i, err)
		}
	}
	const burst = 6
	packet := func(slot, seq int) []byte {
		data := bytes.Repeat([]byte{byte(slot), byte(seq)}, 462)
		data[0] = 0
		return data
	}
	for i := 1; i < size; i++ {
		for n := 0; n < burst; n++ {
			if err := conns[i].Write(ctx, websocket.MessageBinary, packet(i, n)); err != nil {
				t.Fatal(err)
			}
		}
	}
	count := make([]int, size)
	for j := 0; j < (size-1)*burst; j++ {
		k, p, err := conns[0].Read(ctx)
		if err != nil || k != websocket.MessageBinary || len(p) != 924 {
			t.Fatalf("routed %d packets: %v", j, err)
		}
		i := int(p[0])
		p[0] = 0
		if i == 0 || i >= size || !bytes.Equal(p, packet(i, count[i])) {
			t.Fatal("source or payload mismatch")
		}
		count[i]++
		p[0] = byte(i)
		if err := conns[0].Write(ctx, websocket.MessageBinary, p); err != nil {
			t.Fatal(err)
		}
	}
	for i := 1; i < size; i++ {
		for n := 0; n < burst; n++ {
			k, p, err := conns[i].Read(ctx)
			if err != nil || k != websocket.MessageBinary || !bytes.Equal(p, packet(i, n)) {
				t.Fatalf("slot %d packet %d: %v", i, n, err)
			}
		}
	}
	t.Logf("%d actual relay connections, %d datagrams", size, 2*(size-1)*burst)
}
