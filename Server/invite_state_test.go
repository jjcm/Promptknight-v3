package main

import "testing"

func TestInvitesClearAndRequestCannotDeleteFriend(t *testing.T) {
	a := testServer(t)
	lead, la := a.account("Starter")
	guest, ga := a.account("Sprinter")
	a.call(200, la, "friends", obj{"action": "add", "username": guest.Name})
	a.call(200, ga, "friends", obj{"action": "accept", "username": lead.Name})
	a.call(409, la, "friends", obj{"action": "decline", "username": guest.Name})
	const route = "party?game=1&wire=8"
	inspect := func(key string, want bool) {
		t.Helper()
		f := a.call(200, key, "social?game=1&wire=8", nil)["friends"].([]any)
		if len(f) != 1 || f[0].(obj)["relation"] != "friend" || (f[0].(obj)["invited"] == true) != want {
			t.Fatal("wrong outgoing invitation", f)
		}
	}
	for _, reply := range []string{"decline", "expire", "accept"} {
		inspect(la, false)
		a.call(200, la, route, obj{"action": "invite", "username": guest.Name})
		inspect(la, true)
		inspect(ga, false)
		if reply == "expire" {
			a.step.Add(181)
		} else {
			a.call(200, ga, route, obj{"action": reply, "username": lead.Name})
		}
		inspect(la, false)
	}
	a.call(200, la, "friends", obj{"action": "remove", "username": guest.Name})
	if len(a.call(200, la, "social", nil)["friends"].([]any)) != 0 {
		t.Fatal("explicit removal failed")
	}
}

func TestAnyMemberCanInviteOwnFriends(t *testing.T) {
	a := testServer(t)
	const route = "party?game=1&wire=8"
	var p [5]player
	var keys [5]string
	for i, name := range []string{"Cove", "Cliff", "Pine", "Dune", "Reed"} {
		p[i], keys[i] = a.account(name)
	}
	friend := func(i, j int) {
		t.Helper()
		a.call(200, keys[i], "friends", obj{"action": "add", "username": p[j].Name})
		a.call(200, keys[j], "friends", obj{"action": "accept", "username": p[i].Name})
	}
	action := func(want, i int, op string, j int) obj {
		t.Helper()
		return a.call(want, keys[i], route, obj{"action": op, "username": p[j].Name})
	}
	view := func(i int) obj { return a.call(200, keys[i], "social?game=1", nil) }
	friend(0, 1)
	action(200, 0, "invite", 1)
	action(200, 1, "accept", 0)
	action(400, 1, "invite", 2)
	friend(1, 2)
	friend(1, 3)
	friend(1, 4)
	sent := action(200, 1, "invite", 2)
	saw := false
	for _, item := range sent["friends"].([]any) {
		f := item.(obj)
		if f["id"] == p[2].ID && f["invited"] == true {
			saw = true
		}
	}
	if !saw {
		t.Fatal("member must see pending invite")
	}
	incoming := view(2)["invites"].([]any)
	if len(incoming) != 1 || incoming[0].(obj)["id"] != p[1].ID || incoming[0].(obj)["expires"] == nil {
		t.Fatal("invitation must show actual sender and expiry")
	}
	// A new group, even with the same leader, cannot inherit a stale invite.
	action(200, 0, "kick", 1)
	action(409, 2, "accept", 1)
	if len(view(2)["invites"].([]any)) != 0 {
		t.Fatal("invite outlived party member")
	}
	action(200, 0, "invite", 1)
	action(200, 1, "accept", 0)
	action(200, 1, "invite", 2)
	action(200, 1, "invite", 3)
	action(200, 1, "invite", 4)
	action(200, 2, "accept", 1)
	joined := action(200, 3, "accept", 1)
	if len(joined["party"].([]any)) != 4 || joined["leader"] != p[0].ID {
		t.Fatal("acceptance must preserve the leader")
	}
	if len(view(4)["invites"].([]any)) != 0 {
		t.Fatal("full party still accepting")
	}
	action(409, 4, "accept", 1)
	action(409, 1, "invite", 4)
	action(409, 1, "kick", 2)
	a.call(409, keys[1], route, obj{"action": "queue", "skin": a.drawKey(keys[1])})
}
