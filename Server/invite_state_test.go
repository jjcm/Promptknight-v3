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
