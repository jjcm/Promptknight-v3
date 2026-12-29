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

func TestFeaturedTrial(t *testing.T) {
	for _, rank := range []int{2, 1} {
		a := testServer(t)
		owner, _ := a.account("Original")
		guest, key := a.account("Guest")
		m, n := "p"+id(16), "p"+id(16)
		if _, e := a.db.Exec(`INSERT INTO skins(id,uid,prompt,rig,lane,state,created,title,ownership)
            VALUES(?,?,'mine','auto','free','ready',1,'Mine','trial'),
            (?,?,'personal note','auto','free','ready',2,'Special','blended')`, m, guest.ID, n, owner.ID); e != nil {
			t.Fatal(e)
		}
		if a.drawKey(key) != m {
			t.Fatal("expected personal trial")
		}
		if _, e := a.db.Exec("INSERT INTO featured_trials(uid,skin) VALUES (?,?)", guest.ID, n); e != nil {
			t.Fatal(e)
		}
		a.call(200, key, "party?game=1&wire=5", obj{"action": "ready", "skin": m, "ready": true})
		if a.drawKey(key) != m {
			t.Fatal("changed a match-ready skin")
		}
		a.call(200, key, "party?game=1&wire=5", obj{"action": "cancel"})
		slot := a.call(200, key, "locker?draw=1", nil)["assigned"].(obj)
		if slot["id"] != n || slot["wins"] != float64(-1) || slot["prompt"] != nil || a.drawKey(key) != n {
			t.Fatal("missing priority trial")
		}
		if a.canEnter(guest.ID, m) || !a.canEnter(guest.ID, n) {
			t.Fatal("invalid lease")
		}
		a.call(200, key, "results", obj{"mode": "solo", "match": id(16), "scores": []obj{{"id": guest.ID, "skin": n, "rank": rank}}})
		if a.drawKey(key) != m || a.canEnter(guest.ID, n) != (rank == 1) {
			t.Fatal("personal trial or ownership lost")
		}
		var state string
		if a.db.QueryRow("SELECT ownership FROM skins WHERE uid=? AND id=?", owner.ID, n).Scan(&state) != nil || state != "blended" {
			t.Fatal("changed creator's record")
		}
	}
}
