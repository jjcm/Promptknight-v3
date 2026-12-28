package main

import (
	"strings"
	"testing"
)

func TestSecondChance(t *testing.T) {
	a := testServer(t)
	p, session := a.account("Clover")
	other, _ := a.account("Poppy")
	score := func(key string, rank, tags int, recovered string) obj {
		return obj{"match": id(16), "mode": "solo", "scores": []obj{{"id": p.ID, "skin": key, "rank": rank, "eliminations": tags, "recovered": recovered}}}
	}
	locker := func() obj { return a.call(200, session, "locker?draw=1&history=1", nil) }
	first := a.drawKey(session)
	a.call(200, session, "results", score(first, 7, 2, ""))
	second := a.drawKey(session)
	l := locker()
	if l["return"].(obj)["id"] != first || a.canEnter(p.ID, first) {
		t.Fatal("not a locked rematch target")
	}
	a.call(200, session, "results", score(second, 1, 6, first))
	if a.canEnter(other.ID, first) {
		t.Fatal("other player received the rematch")
	}
	l = locker()
	if l["assigned"].(obj)["id"] != first || l["rematch"] != true || l["return"] != nil {
		t.Fatal("missing second chance", l)
	}
	if !a.canEnter(p.ID, first) {
		t.Fatal("not eligible")
	}
	a.call(200, session, "results", score(second, 3, 2, first))
	if a.drawKey(session) != first {
		t.Fatal("a kept game spent a queued trial")
	}
	result := score(first, 1, 4, "")
	a.call(200, session, "results", result)
	a.call(200, session, "results", result)
	l = locker()
	if l["assigned"].(obj)["id"] == first || l["rematch"] == true || !a.canEnter(p.ID, first) {
		t.Fatal("win did not retire trial")
	}
	found := false
	for _, r := range l["records"].([]any) {
		m := r.(obj)
		if m["id"] == first {
			found = m["owners"] == float64(1) && m["plays"] == float64(2) && m["tags"] == float64(6) && m["crowns"] == float64(1)
		}
	}
	if !found {
		t.Fatal("wrong per-skin totals", l)
	}
}
func TestRematchLimits(t *testing.T) {
	a := testServer(t)
	p, session := a.account("Fawn")
	other, elsewhere := a.account("Dewdrop")
	trial := "p" + id(16)
	insert := func(key string) {
		_, err := a.db.Exec("INSERT INTO skins(id,uid,prompt,rig,lane,state,created,ownership,title,bundle,portrait) VALUES(?,?,?,?,'free','ready',1,'trial',?,?,?)", key, p.ID, "secret phrase", "auto", "Acorn", id(32), id(32))
		if err != nil {
			t.Fatal(err)
		}
	}
	score := func(s string, tags int, recovered string) {
		a.call(200, session, "results", obj{"match": id(16), "mode": "solo", "scores": []obj{{"id": p.ID, "skin": s, "rank": 7, "eliminations": tags, "recovered": recovered}}})
	}
	insert(trial)
	if a.drawKey(session) != trial {
		t.Fatal("trial unavailable")
	}
	score(trial, 1, "")
	score(a.drawKey(session), 0, trial)
	score(a.drawKey(session), 3, "p"+id(16))
	var n int
	if e := a.db.QueryRow("SELECT count(*) FROM rematches").Scan(&n); e != nil || n != 0 {
		t.Fatal("invalid award")
	}
	next := a.drawKey(session)
	if next != trial {
		score(next, 2, trial)
		creator := "p" + id(16)
		insert(creator)
		if a.drawKey(session) != creator {
			t.Fatal("new prompt overwritten")
		}
		score(creator, 0, "")
		if a.drawKey(session) != trial {
			t.Fatal("rematch lost behind a prompt")
		}
	}
	if _, e := a.db.Exec("INSERT OR REPLACE INTO draws(uid,skin) VALUES(?,?)", other.ID, trial); e != nil {
		t.Fatal(e)
	}
	data := a.call(200, elsewhere, "locker?history=1&draw=1", nil)
	private := string(encode(data))
	if strings.Contains(private, p.ID) || strings.Contains(private, p.Name) || strings.Contains(private, "secret phrase") {
		t.Fatal("private creator data leaked")
	}
	for _, r := range data["records"].([]any) {
		if r.(obj)["created"] == true {
			t.Fatal("wrong creator")
		}
	}
}
