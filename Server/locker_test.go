package main

import (
	"strings"
	"sync"
	"testing"
)

func (a *testAPI) drawKey(token string) string {
	a.Helper()
	return a.call(200, token, "locker?draw=1", nil)["assigned"].(obj)["id"].(string)
}

func TestDrawLifecycle(t *testing.T) {
	a := testServer(t)
	p, key := a.account("Mariner")
	a.call(200, key, "social?game=1", nil)
	score := func(skin string, rank int) obj {
		return obj{"mode": "solo", "match": id(16), "scores": []obj{{"id": p.ID, "skin": skin, "rank": rank}}}
	}
	if a.canEnter(p.ID, "sol") {
		t.Fatal("unearned starter")
	}
	a.call(400, key, "party?game=1&wire=2", obj{"action": "ready", "ready": true, "skin": "sol"})
	a.call(400, key, "results", score("sol", 1))
	const tabs = 12
	var picks [tabs]string
	var wg sync.WaitGroup
	for i := range picks {
		wg.Add(1)
		go func(i int) {
			defer wg.Done()
			draw, err := a.draw(p.ID)
			if err != nil {
				t.Error(err)
				return
			}
			picks[i] = draw.ID
		}(i)
	}
	wg.Wait()
	first := a.drawKey(key)
	for _, v := range picks {
		if first != v || !stock[v] {
			t.Fatal("simultaneous draws disagreed")
		}
	}
	for model := range stock {
		if a.canEnter(p.ID, model) != (model == first) {
			t.Fatal("unexpected right to wear stock")
		}
	}
	if a.call(200, key, "blender", obj{"current": first})["id"] != first {
		t.Fatal("repeated button rerolled")
	}
	a.call(200, key, "party?game=1&wire=2", obj{"action": "queue", "skin": first})
	a.call(200, key, "party?game=1&wire=2", obj{"action": "cancel"})
	if a.drawKey(key) != first {
		t.Fatal("queue cancellation rerolled")
	}
	lost := score(first, 9)
	a.call(200, key, "results", lost)
	if a.canEnter(p.ID, first) {
		t.Fatal("loss granted ownership")
	}
	next := a.drawKey(key)
	if first == next || !stock[next] {
		t.Fatal("immediate repeat")
	}
	a.call(400, key, "results", score(first, 1))
	a.call(400, key, "party?game=1&wire=2", obj{"action": "queue", "skin": first})
	a.call(200, key, "results", lost)
	if a.drawKey(key) != next {
		t.Fatal("retry burned new trial")
	}
	award := score(next, 1)
	a.call(200, key, "results", award)
	a.call(200, key, "results", award)
	after := a.drawKey(key)
	if next == after || !a.canEnter(p.ID, next) {
		t.Fatal("win did not persist")
	}
	a.call(200, key, "results", score(next, 22))
	if a.drawKey(key) != after || !a.canEnter(p.ID, next) {
		t.Fatal("using an owned item disturbed draw")
	}
	a.call(200, key, "party?game=1&wire=2", obj{"action": "queue", "skin": next})
	a.call(200, key, "party?game=1&wire=2", obj{"action": "cancel"})
	stats := a.call(200, key, "stats", nil)
	if stats["wins"] != float64(1) || stats["owned"] != float64(1) {
		t.Fatal("expected one win and one unlocked skin")
	}
	a.call(200, key, "results", score(next, 1))
	stats = a.call(200, key, "stats", nil)
	if stats["wins"] != float64(2) || stats["owned"] != float64(1) {
		t.Fatal("winning again with an owned skin must not increase the collection")
	}
}

func TestAllEarnedAndPromptOrder(t *testing.T) {
	a := testServer(t)
	p, key := a.account("Tidekeeper")
	other, _ := a.account("Drifter")
	for model := range stock {
		if strings.HasSuffix(model, "_meshy") {
			continue
		}
		if _, err := a.db.Exec("INSERT INTO rounds VALUES(?,?,?,?,?,?,?)", id(16), p.ID, "solo", 1, 0, 1, model); err != nil {
			t.Fatal(err)
		}
	}
	if a.drawKey(key) != "" || a.call(200, key, "blender", obj{})["empty"] != true {
		t.Fatal("nothing left to draw")
	}
	custom := func(uid, state string) string {
		skin := "p" + id(16)
		_, err := a.db.Exec("INSERT INTO skins(id,uid,prompt,rig,lane,state,created,ownership,title) VALUES(?,?,?,?,'free','ready',1,?,?)", skin, uid, "private", "auto", state, "Sailor")
		if err != nil {
			t.Fatal(err)
		}
		return skin
	}
	public := custom(other.ID, "blended")
	_ = custom(other.ID, "trial")
	if a.drawKey(key) != public {
		t.Fatal("only public Blender entries should be available")
	}
	a.call(200, key, "social?game=1", nil)
	a.call(200, key, "party?game=1&wire=2", obj{"action": "queue", "skin": public})
	first := custom(p.ID, "trial")
	second := custom(p.ID, "trial")
	if a.drawKey(key) != public {
		t.Fatal("queued match changed skin")
	}
	a.call(200, key, "party?game=1&wire=2", obj{"action": "cancel"})
	if a.drawKey(key) != first || a.canEnter(p.ID, public) || a.canEnter(p.ID, second) {
		t.Fatal("manual trial choice")
	}
	a.call(200, key, "results", obj{"mode": "solo", "match": id(16), "scores": []obj{{"id": p.ID, "skin": first, "rank": 1}}})
	if a.drawKey(key) != second || !a.canEnter(p.ID, first) {
		t.Fatal("next custom trial or kept win missing")
	}
}
