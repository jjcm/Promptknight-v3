package main

import (
	"strings"
	"testing"
)

func TestPartyPreview(t *testing.T) {
	a := testServer(t)
	lead, la := a.account("Leader")
	guest, ga := a.account("Guest")
	other, _ := a.account("Outside")
	skin := "p" + id(16)
	_, e := a.db.Exec("INSERT INTO skins(id,uid,prompt,rig,lane,state,created,ownership,title,bundle,portrait) VALUES(?,?,?,?,'free','ready',1,'trial','Sailor',?,?)", skin, lead.ID, "private drawing", "auto", strings.Repeat("3", 64), strings.Repeat("2", 64))
	if e != nil {
		t.Fatal(e)
	}
	if a.drawKey(la) != skin {
		t.Fatal("expected a custom trial")
	}
	a.drawKey(ga)
	const route = "party?game=1&wire=3"
	a.call(200, la, "friends", obj{"action": "add", "username": guest.Name})
	a.call(200, ga, "friends", obj{"action": "accept", "username": lead.Name})
	a.call(200, la, route, obj{"action": "invite", "username": guest.Name})
	a.call(200, ga, route, obj{"action": "accept", "username": lead.Name})
	a.call(200, la, route, obj{"action": "ready", "ready": false, "skin": skin})
	data := a.call(200, ga, "social?game=1", nil)
	first := data["party"].([]any)[0].(obj)
	if first["title"] != "Sailor" || first["skin"] != skin || first["ready"] != false || first["digest"] != strings.Repeat("3", 64) || first["portrait"] != strings.Repeat("2", 64) ||
		first["prompt"] != nil || first["reference"] != nil || first["proof"] != nil {
		t.Fatal("preview metadata")
	}
	if !a.previewing(guest.ID, skin) || a.previewing(other.ID, skin) || a.canEnter(guest.ID, skin) {
		t.Fatal("preview access")
	}
	for _, ready := range []bool{false, true} {
		a.call(400, ga, route, obj{"action": "ready", "ready": ready, "skin": skin})
	}
	if _, e := a.db.Exec("UPDATE draws SET skin='' WHERE uid=?", lead.ID); e != nil {
		t.Fatal(e)
	}
	if a.previewing(guest.ID, skin) {
		t.Fatal("stale trial")
	}
	if a.drawKey(la) != skin || !a.previewing(guest.ID, skin) {
		t.Fatal("reassigned trial")
	}
	a.call(200, ga, route, obj{"action": "leave"})
	if a.previewing(guest.ID, skin) {
		t.Fatal("still visible after leaving")
	}
	a.call(404, ga, "skins/"+skin+"/skin", nil)
}
