package main

import (
	"bytes"
	"context"
	"fmt"
	"net/http/httptest"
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
		a.call(expect, tokens[i], "party?game=1&wire=7", obj{"action": op, "username": players[j].Name, "ready": true, "skin": skins[i]})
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
	a.call(200, tokens[host], "party?game=1&wire=7", obj{"action": "hosting", "match": matchID})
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
	t.Logf("%d parties, %d actual relay connections, %d datagrams, %d scores", size/4, size, 2*(size-1)*burst, n)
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
