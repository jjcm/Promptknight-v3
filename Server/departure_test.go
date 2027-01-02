package main

import "testing"

func TestQuitFromLobby(t *testing.T) {
	a := testServer(t)
	host, h := a.account("Sparrow")
	guest, g := a.account("Finch")
	first, next := id(16), id(16)
	a.call(200, h, "social?game=1&launch="+first, nil)
	a.call(200, g, "social?game=1&launch="+id(16), nil)
	a.call(200, h, "friends", obj{"username": guest.Name, "action": "add"})
	a.call(200, g, "friends", obj{"username": host.Name, "action": "accept"})
	invite := func() {
		a.call(200, h, "party?game=1", obj{"username": guest.Name, "action": "invite"})
		a.call(200, g, "party?game=1", obj{"username": host.Name, "action": "accept"})
	}
	invite()
	a.call(200, h, "social?game=1&launch="+next, nil)
	exit := func(launch string) {
		a.call(200, h, "party?game=1&launch="+launch, obj{"action": "exit"})
	}
	exit(first)
	if a.lobby.groups[host.ID] != a.lobby.groups[guest.ID] {
		t.Fatal("a delayed exit removed a new session")
	}
	a.call(400, h, "party?game=1", obj{"action": "exit"})
	a.call(200, g, "party?game=1&wire=5", obj{"action": "ready", "ready": true, "skin": a.drawKey(g)})
	a.call(200, h, "party?game=1&wire=5", obj{"action": "queue", "skin": a.drawKey(h)})
	exit(next)
	exit(next)
	group := a.lobby.groups[guest.ID]
	if a.lobby.groups[host.ID] != nil || len(group.Members) != 1 || group.leader() != guest.ID || group.Since != 0 || group.Members[0].Ready {
		t.Fatal("leaving a queued party did not transfer leadership and cancel matchmaking")
	}
	invite()
	a.call(200, h, "social?game=1&launch="+next, nil)
	a.step.Add(27)
	a.call(200, g, "social?game=1", nil)
	a.call(200, h, "social", nil) // a browser remains open
	a.lobby.tick()
	if len(a.lobby.groups[guest.ID].Members) != 2 {
		t.Fatal("lost party during grace")
	}
	a.step.Add(4)
	a.lobby.tick()
	if len(a.lobby.groups[guest.ID].Members) != 1 || a.lobby.groups[host.ID] != nil {
		t.Fatal("browser held a dead game open")
	}
}

func TestRetiringHostKeepsGuests(t *testing.T) {
	for _, last := range []string{"finish", "socket", "host"} {
		t.Run(last, func(t *testing.T) {
			a := testServer(t)
			launch := id(16)
			for _, name := range []string{"North", "East", "West"} {
				p, k := a.account(name)
				a.call(200, k, "social?game=1&launch="+launch, nil)
				a.call(200, k, "party?game=1&wire=5", obj{"action": "queue", "skin": a.drawKey(k)})
				if a.lobby.groups[p.ID].Since == 0 {
					t.Fatal("queue")
				}
			}
			a.step.Add(13)
			a.lobby.tick()
			var room *reservation
			for _, m := range a.lobby.matches {
				room = m
			}
			if room == nil || len(room.seats) != 3 {
				t.Fatal("missing room")
			}
			call := func(i int, op string, wantOK bool) {
				err := a.lobby.action(room.seats[i].player, player{}, op, "", room.id, false, "", "5", formation{})
				if (err == "") != wantOK {
					t.Fatalf("seat %d %s returned %q", i, op, err)
				}
			}
			host := room.seats[0].ID
			a.lobby.exitLobby(host, launch)
			if a.lobby.current[host] != room {
				t.Fatal("stale lobby exit closed the match")
			}
			call(0, "hosting", true)
			call(1, "retire", false)
			if last != "host" {
				call(0, "retire", true)
			}
			call(1, "finish", true)
			if room.closed != 0 || a.lobby.current[room.seats[2].ID] != room || a.lobby.current[room.seats[1].ID] != nil {
				t.Fatal("detaching a player ended another human's game")
			}
			a.step.Add(40)
			a.lobby.tick()
			if room.closed != 0 {
				t.Fatal("initial connection mistaken for a dropped relay")
			}
			if last == "socket" {
				room.seats[2].lostAt = a.sec()
				a.step.Add(18)
				a.lobby.tick()
				if room.closed != 0 {
					t.Fatal("no relay grace")
				}
				a.step.Add(4)
				a.lobby.tick()
			} else {
				call(2, "finish", true)
				if last == "host" {
					if room.closed != 0 {
						t.Fatal("active host ejected")
					}
					call(0, "retire", true)
				}
			}
			if room.closed == 0 || len(a.lobby.current) != 0 {
				t.Fatal("empty match still running")
			}
			if roster, _ := a.lobby.scoring(host, room.id); len(roster) != 3 {
				t.Fatal("lost outstanding results")
			}
			a.step.Add(241)
			a.lobby.tick()
			if len(a.lobby.matches) != 0 {
				t.Fatal("unbounded results grace")
			}
		})
	}
}

func TestCancelKeepsReadyTeammates(t *testing.T) {
	a := testServer(t)
	const path = "party?game=1&wire=9"
	host, leader := a.account("Sparrow")
	keys := []string{leader}
	skins := []string{a.drawKey(leader)}
	for _, name := range []string{"Finch", "Heron", "Owl"} {
		guest, key := a.account(name)
		keys = append(keys, key)
		a.call(200, leader, "friends", obj{"username": guest.Name, "action": "add"})
		a.call(200, key, "friends", obj{"username": host.Name, "action": "accept"})
		a.call(200, leader, path, obj{"username": guest.Name, "action": "invite"})
		a.call(200, key, path, obj{"username": host.Name, "action": "accept"})
		members := a.lobby.groups[host.ID].Members
		if len(members) != len(keys) || members[len(members)-1].Ready {
			t.Fatal("new party member must start unready")
		}
		for i := 1; i < len(members)-1; i++ {
			if !members[i].Ready || members[i].wire != "9" || members[i].Skin != skins[i] {
				t.Fatalf("adding member %d changed seat %d", len(members), i)
			}
		}
		a.call(409, leader, path, obj{"action": "queue", "skin": skins[0]})
		skin := a.drawKey(key)
		skins = append(skins, skin)
		a.call(200, key, path, obj{"action": "ready", "ready": true, "skin": skin})
	}
	queue := obj{"action": "queue", "skin": skins[0], "pool": id(16)}
	cancel := obj{"action": "cancel"}
	a.call(200, leader, path, queue)
	a.step.Add(4)
	a.call(200, leader, path, cancel)
	a.call(200, leader, path, cancel)
	group := a.lobby.groups[host.ID]
	if group.Pool != "" || group.Since != 0 || len(group.Members) != 4 {
		t.Fatal("cancellation did not clear exactly the search")
	}
	a.step.Add(13)
	a.lobby.tick()
	for i, key := range keys {
		view := a.call(200, key, "social?game=1", nil)
		if view["queued"] != false || view["queueSeconds"] != float64(0) || view["match"] != nil {
			t.Fatal("canceled search still active")
		}
		for j, item := range view["party"].([]any) {
			m := item.(obj)
			if m["ready"] != (j != 0) || m["skin"] != skins[j] {
				t.Fatalf("client %d saw wrong state for seat %d", i, j)
			}
		}
	}
	a.call(409, leader, "party?game=1&wire=8", queue)
	a.call(409, leader, "party?game=1&wire=11", queue)
	if group.Members[0].Ready || group.Since != 0 {
		t.Fatal("failed requeue locked leader")
	}
	a.call(200, leader, path, queue)
	a.call(200, keys[2], path, cancel)
	for i, m := range group.Members {
		if m.Ready != (i == 1 || i == 3) {
			t.Fatal("guest cancel changed unrelated readiness")
		}
	}
	a.call(409, leader, path, queue)
	a.call(200, keys[2], path, obj{"action": "ready", "ready": true, "skin": skins[2]})
	a.call(200, leader, path, queue)
	a.step.Add(13)
	a.lobby.tick()
	if room := a.lobby.current[host.ID]; room == nil || len(room.seats) != 4 {
		t.Fatal("requeue failed")
	}
}
