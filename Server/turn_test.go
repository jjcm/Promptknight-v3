package main

import "testing"

func TestPrivateTurnPreview(t *testing.T) {
	a := testServer(t)
	alice, host := a.account("Alice")
	bob, guest := a.account("Bob")
	_, outsider := a.account("Eve")
	left, right := id(16), id(16)
	x, y := a.drawKey(host), a.drawKey(guest)
	a.call(200, host, "friends", obj{"username": bob.Name, "action": "add"})
	a.call(200, guest, "friends", obj{"username": alice.Name, "action": "accept"})
	lane := "party?game=1&wire=10&launch="
	a.call(200, host, lane+left, obj{"action": "invite", "username": bob.Name})
	a.call(200, guest, lane+right, obj{"action": "accept", "username": alice.Name})
	a.call(200, host, lane+left, obj{"action": "ready", "skin": x})
	a.call(200, guest, lane+right, obj{"action": "ready", "ready": true, "skin": y})
	turn := func(launch, skin string, seq, yaw int) obj {
		return obj{"launch": launch, "leader": alice.ID, "skin": skin, "sequence": seq, "turn": yaw}
	}
	const path = "party/turn"
	req := turn(right, y, 3, 7421)
	a.call(401, "", path, req)
	a.call(409, outsider, path, req)
	a.call(409, host, path, req)
	req["id"] = alice.ID
	a.call(400, guest, path, req)
	delete(req, "id")
	a.call(400, guest, path, turn(right, y, 2, 3600001))
	a.call(200, guest, path, req)
	a.call(200, guest, path, turn(right, y, 2, 500))
	a.call(200, guest, path, turn(right, "stale", 4, 111))
	check := func(out obj, who string, expected float64) {
		row := out["angles"].([]any)
		if len(row) != 1 || len(row[0].(obj)) != 2 || row[0].(obj)["id"] != who || row[0].(obj)["turn"] != expected {
			t.Fatalf("wrong party angles: %v", row)
		}
	}
	check(a.call(200, host, path, turn(left, x, 1, -3209)), bob.ID, 7421)
	check(a.call(200, guest, path, turn(right, y, 5, 0)), alice.ID, -3209)
	a.call(200, host, lane+left, obj{"action": "queue", "skin": x})
	check(a.call(200, host, path, turn(left, x, 2, 1840)), bob.ID, 0)
	g := a.lobby.groups[alice.ID]
	if !g.Members[1].Ready || g.Since == 0 || g.Members[1].Skin != y {
		t.Fatal("turn affected matchmaking")
	}
	a.call(200, host, lane+left, obj{"action": "cancel"})
	other := id(16)
	a.call(200, guest, "social?game=1&launch="+other, nil)
	a.call(409, guest, path, turn(right, y, 6, 9999))
	check(a.call(200, guest, path, turn(other, y, 1, 123)), alice.ID, 1840)
	check(a.call(200, host, path, turn(left, x, 3, 153)), bob.ID, 123)
	a.call(200, guest, lane+other, obj{"action": "leave"})
	a.call(409, guest, path, turn(other, y, 4, 123))
	a.call(409, host, path, turn(left, x, 4, 0))
}
