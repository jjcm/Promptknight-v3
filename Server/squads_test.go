package main

import (
	"fmt"
	"testing"
)

const partyRoute = "party?game=1&wire=" + fullWire

// Build parties over the same invite and friendship routes as the game.
// Invite in a chain so a large lobby need not share a single friends list.
func friendsParty(t *testing.T, a *testAPI, size int) ([]player, []string, []string) {
	t.Helper()
	users := make([]player, size)
	tokens, skins := make([]string, size), make([]string, size)
	for i := range users {
		users[i], tokens[i] = a.account(fmt.Sprintf("Crew_%03d", i))
		skins[i] = a.drawKey(tokens[i])
		a.call(200, tokens[i], "social?game=1", nil)
		if i == 0 {
			continue
		}
		a.call(200, tokens[i-1], "friends", obj{"action": "add", "username": users[i].Name})
		a.call(200, tokens[i], "friends", obj{"action": "accept", "username": users[i-1].Name})
		a.call(200, tokens[i-1], partyRoute, obj{"action": "invite", "username": users[i].Name})
		a.call(200, tokens[i], partyRoute, obj{"action": "accept", "username": users[i-1].Name})
	}
	return users, tokens, skins
}

func TestPartySeatsAndObservers(t *testing.T) {
	a := testServer(t)
	users, tokens, skins := friendsParty(t, a, 108)
	act := func(status, i int, op string, squad int) obj {
		t.Helper()
		return a.call(status, tokens[i], partyRoute, obj{"action": op, "squad": squad, "skin": skins[i], "ready": true})
	}
	act(409, 0, "observe", 0)
	act(409, 107, "join", 1)
	p, token := a.account("Latecomer")
	a.call(200, token, "friends", obj{"action": "add", "username": users[0].Name})
	a.call(200, tokens[0], "friends", obj{"action": "accept", "username": p.Name})
	a.call(409, tokens[0], partyRoute, obj{"action": "invite", "username": p.Name})
	for i := 1; i < 108; i++ {
		act(200, i, "ready", 0)
	}
	act(200, 0, "queue", 0)
	act(409, 1, "observe", 0)
	a.lobby.tick()
	m := a.lobby.current[users[0].ID]
	if m == nil || len(m.seats) != 108 || m.field != 100 {
		t.Fatal("expected one full match plus eight observers")
	}
	teams := map[int]int{}
	for i, v := range m.seats {
		if v.ID != users[i].ID || v.Slot != i || v.Party != 1 || v.Observer != (i >= 100) || v.Team == 0 || (v.Observer && teams[v.Team] != 4) {
			t.Fatalf("role or slot mismatch at %d", i)
		}
		if !v.Observer {
			teams[v.Team]++
		}
	}
	if len(teams) != 25 {
		t.Fatal("squad count", teams)
	}
	for _, size := range teams {
		if size != 4 {
			t.Fatal("unbalanced full field")
		}
	}
	a.call(200, tokens[0], partyRoute, obj{"action": "hosting", "match": m.id})
	tickets := make([]string, len(m.seats))
	for i, v := range m.seats {
		tickets[i] = v.ticket
	}
	checkRelay(t, a, m.id, tickets)
	view := a.call(200, tokens[107], "social?game=1&history=1", nil)["match"].(obj)
	if view["slot"] != float64(107) || len(view["seats"].([]any)) != 108 {
		t.Fatal("observer transport")
	}
	for i, s := range view["seats"].([]any) {
		if (s.(obj)["proof"] != nil) != (i == 107) {
			t.Fatal("observer proof visibility")
		}
	}
	roster, _ := a.lobby.scoring(users[0].ID, m.id)
	if len(roster) != 100 {
		t.Fatal("scoring roster", len(roster))
	}
	a.call(400, tokens[0], "results", obj{"match": m.id, "mode": "party", "scores": []obj{{"id": users[107].ID, "skin": skins[107], "rank": 1}}})
}

func TestPartyFormationAndBreakaway(t *testing.T) {
	a := testServer(t)
	users, tokens, skins := friendsParty(t, a, 7)
	act := func(status, i int, op, mode string, squad int) obj {
		t.Helper()
		return a.call(status, tokens[i], partyRoute, obj{"action": op, "mode": mode, "squad": squad, "skin": skins[i], "ready": true})
	}
	a.call(409, tokens[2], "party?game=1&wire=19", obj{"action": "ready", "ready": true, "skin": skins[2]})
	act(409, 1, "arrange", "shuffle", 0)
	act(409, 1, "join", "", 101)
	act(409, 1, "join", "", 1)
	act(200, 0, "observe", "", 0)
	act(200, 6, "ready", "", 0)
	act(200, 1, "join", "", 3)
	act(200, 2, "join", "", 3)
	g := a.lobby.groups[users[0].ID]
	if g.Members[6].Ready || g.Members[1].Squad != 3 || g.Members[2].Squad != 3 {
		t.Fatal("pair selection or stale ready")
	}
	for _, mode := range []string{"shuffle", "balance", "auto"} {
		act(200, 0, "arrange", mode, 0)
		sizes := map[int]int{}
		for _, m := range g.Members {
			if !m.Observer {
				sizes[m.Squad]++
			}
		}
		if sizes[g.Members[0].Squad] == 0 || sizes[1] != 3 || sizes[2] != 3 || !g.Members[0].Observer {
			t.Fatal(mode, sizes)
		}
	}
	a.call(200, tokens[0], partyRoute, obj{"action": "promote", "username": users[4].Name})
	act(200, 0, "policy", "managed", 0)
	// A new observer-led party must not share a team or lose hosting
	// authority to a spectator. A separate player queues for the same field.
	for i := 1; i < len(tokens); i++ {
		act(200, i, "ready", "", 0)
	}
	act(200, 0, "queue", "", 0)
	act(409, 2, "join", "", 3)
	a.step.Add(1)
	extra, tok := a.account("Another")
	a.call(200, tok, "social?game=1", nil)
	a.call(200, tok, partyRoute, obj{"action": "queue", "skin": a.drawKey(tok)})
	a.step.Add(12)
	a.lobby.tick()
	m := a.lobby.current[extra.ID]
	if m == nil || len(m.seats) != 8 || m.seats[0].ID != users[1].ID || m.seats[7].ID != users[0].ID || m.seats[7].Team != m.seats[0].Team || m.seats[6].Party == 1 || m.seats[6].Team <= 2 {
		t.Fatal("reservation or team remapping")
	}
	act(409, 2, "split", "", 0)
	for _, i := range []int{2, 4} {
		r := a.call(200, tokens[i], partyRoute, obj{"action": "finish", "match": m.id})
		if r["canSplit"] != true {
			t.Fatal("missing split option")
		}
		act(409, i, "join", "", 3)
		for _, op := range []string{"promote", "demote", "kick", "bench", "assign", "policy", "arrange"} {
			a.call(409, tokens[i], partyRoute, obj{"action": op, "username": users[5].Name, "mode": "open", "squad": 3})
		}
		act(200, i, "split", "", 0)
	}
	if g.squadOf(users[3].ID) != 1 || g.squadOf(users[6].ID) != 2 {
		t.Fatal("live squad numbers moved during split")
	}
	newParty := a.lobby.groups[users[2].ID]
	if newParty.Managed || newParty.Members[1].moderator || !g.Managed {
		t.Fatal("Role or policy followed a member into their breakaway.")
	}
	if newParty == g || len(newParty.Members) != 2 || newParty != a.lobby.groups[users[4].ID] || len(g.Members) != 5 {
		t.Fatal("split membership")
	}
	act(200, 4, "ready", "", 0)
	act(200, 2, "queue", "", 0)
	a.step.Add(13)
	a.lobby.tick()
	next := a.lobby.current[users[2].ID]
	if next == nil || next == m || a.lobby.current[users[4].ID] != next || a.lobby.current[users[1].ID] != m || m.seats[1].Team != 2 {
		t.Fatal("split corrupted a live reservation")
	}
}

func TestSquadBalanceSnake(t *testing.T) {
	var a party
	ratings := map[string]float64{}
	for i := 0; i < 8; i++ {
		uid := fmt.Sprint(i)
		a.Members = append(a.Members, member{player: player{ID: uid}})
		ratings[uid] = float64(i)
	}
	a.arrange("balance", ratings)
	sums := map[int]float64{}
	for _, m := range a.Members {
		sums[m.Squad] += ratings[m.ID]
	}
	if sums[1] != 14 || sums[2] != 14 {
		t.Fatal(sums)
	}
}

func TestOnlyObserversLeftCannotQueue(t *testing.T) {
	a := testServer(t)
	users, tokens, skins := friendsParty(t, a, 2)
	a.call(200, tokens[0], partyRoute, obj{"action": "observe"})
	a.call(409, tokens[1], partyRoute, obj{"action": "observe"})
	a.call(200, tokens[1], partyRoute, obj{"action": "leave"})
	queue := obj{"action": "queue", "skin": skins[0]}
	a.call(409, tokens[0], partyRoute, queue)
	a.call(200, tokens[0], partyRoute, obj{"action": "join", "squad": 1})
	a.call(200, tokens[0], partyRoute, queue)
	a.step.Add(13)
	a.lobby.tick()
	m := a.lobby.current[users[0].ID]
	if m == nil || len(m.seats) != 1 || m.seats[0].Observer {
		t.Fatal("missing player after opting back in")
	}
}

func TestFiveFriendsCanPlayWithAPreferredPartner(t *testing.T) {
	a := testServer(t)
	users, tokens, _ := friendsParty(t, a, 5)
	g := a.lobby.groups[users[0].ID]
	expect := func(squads ...int) {
		t.Helper()
		for i, id := range squads {
			if g.squadOf(users[i].ID) != id {
				t.Fatalf("member %d expected squad %d", i, id)
			}
		}
	}
	expect(1, 2, 1, 2, 1)
	for _, i := range []int{3, 4} {
		a.call(200, tokens[i], partyRoute, obj{"action": "join", "squad": 3})
	}
	expect(1, 2, 1, 3, 3)
	a.call(200, tokens[1], partyRoute, obj{"action": "leave"})
	expect(1, 0, 1, 3, 3)
	a.call(200, tokens[0], partyRoute, obj{"action": "arrange", "mode": "auto"})
	expect(1, 0, 1, 1, 1)
}

func TestPartyAuthorityAndLifetime(t *testing.T) {
	a := testServer(t)
	users, tokens, skins := friendsParty(t, a, 6)
	act := func(status, i int, op string, j int, mode string, slot int) obj {
		t.Helper()
		body := obj{"action": op, "mode": mode, "squad": slot, "skin": skins[i], "ready": true}
		if j >= 0 {
			body["username"] = users[j].Name
		}
		return a.call(status, tokens[i], partyRoute, body)
	}
	view := func(i int) obj { t.Helper(); return a.call(200, tokens[i], "social", nil) }
	row := func(v obj, i int) obj {
		t.Helper()
		for _, entry := range v["party"].([]any) {
			if m := entry.(obj); m["id"] == users[i].ID {
				return m
			}
		}
		t.Fatalf("missing %d", i)
		return nil
	}
	act(200, 0, "observe", -1, "", 0)
	act(200, 1, "ready", -1, "", 0)
	act(200, 0, "promote", 1, "", 0)
	act(200, 0, "promote", 2, "", 0)
	act(409, 0, "promote", 2, "", 0)
	act(400, 0, "kick", 0, "", 0)
	act(200, 1, "policy", -1, "managed", 0)
	for i := 0; i < 6; i++ {
		v := view(i)
		g := v["permissions"].(obj)
		if v["teamPolicy"] != "managed" || g["policy"] != (i <= 2) || g["arrange"] != (i <= 2) || g["selfAssign"] != (i <= 2) || g["queue"] != (i == 0) || g["invite"] != true {
			t.Fatal("wrong party permissions", i, g)
		}
		if row(v, 1)["ready"] != true {
			t.Fatal("Changing role or policy cleared readiness.")
		}
		for j, role := range []string{"host", "moderator", "moderator", "member", "member", "member"} {
			m := row(v, j)
			canAct := i == 0 && j != 0 || i <= 2 && j >= 3
			if m["role"] != role || (m["canMove"] == true) != canAct || (m["canKick"] == true) != canAct ||
				(m["canPromote"] == true) != (i == 0 && j >= 3) || (m["canDemote"] == true) != (i == 0 && (j == 1 || j == 2)) {
				t.Fatalf("grants for %d on %d: %v", i, j, m)
			}
		}
	}
	for _, i := range []int{0, 2} {
		for _, op := range []string{"promote", "demote", "kick", "assign", "bench"} {
			act(409, 1, op, i, "", 3)
		}
	}
	for _, op := range []string{"promote", "demote", "kick", "assign", "bench", "policy", "observe", "join", "arrange", "queue"} {
		act(409, 3, op, 4, "open", 3)
	}
	act(409, 1, "promote", 3, "", 0)
	act(409, 1, "policy", -1, "bad", 0)
	act(409, 1, "assign", 3, "", 0)
	v := act(200, 1, "assign", 3, "", 3)
	if row(v, 3)["squad"] != float64(3) || row(v, 1)["ready"] != false {
		t.Fatal("assignment must clear readiness")
	}
	act(200, 1, "bench", 3, "", 0)
	act(200, 1, "assign", 3, "", 3)
	act(200, 2, "arrange", -1, "balance", 0)
	act(200, 2, "policy", -1, "open", 0)
	act(200, 4, "join", -1, "", 3)
	for i := 1; i < len(tokens); i++ {
		act(200, i, "ready", -1, "", 0)
	}
	act(409, 1, "queue", -1, "", 0)
	act(200, 0, "queue", -1, "", 0)
	if view(1)["permissions"].(obj)["arrange"] != false || row(view(0), 2)["canDemote"] == true {
		t.Fatal("queue leaked idle permissions")
	}
	act(409, 0, "demote", 1, "", 0)
	act(409, 1, "kick", 3, "", 0)
	act(200, 3, "cancel", -1, "", 0)
	act(200, 0, "demote", 2, "", 0)
	act(409, 2, "kick", 3, "", 0)
	act(409, 2, "arrange", -1, "balance", 0)
	act(200, 1, "kick", 3, "", 0)
	act(409, 0, "promote", 3, "", 0)
	act(200, 0, "kick", 1, "", 0)
	if len(view(1)["party"].([]any)) != 1 {
		t.Fatal("kick failed")
	}
	act(200, 0, "invite", 1, "", 0)
	v = act(200, 1, "accept", 0, "", 0)
	if row(v, 1)["role"] != "member" || v["permissions"].(obj)["arrange"] == true {
		t.Fatal("role persisted across rejoin")
	}
	act(200, 0, "promote", 2, "", 0)
	act(200, 0, "leave", -1, "", 0)
	if v = view(2); row(v, 2)["role"] != "host" || v["leader"] != users[2].ID || row(v, 1)["canPromote"] != true {
		t.Fatal("oldest remaining member should inherit host")
	}
	act(409, 0, "kick", 1, "", 0)
}

func TestPartyAutoRechecksPlayersChangingSides(t *testing.T) {
	a := testServer(t)
	users, tokens, skins := friendsParty(t, a, 4)
	guest, key := a.account("Fifth")
	a.call(200, key, "friends", obj{"action": "add", "username": users[0].Name})
	a.call(200, tokens[0], "friends", obj{"action": "accept", "username": guest.Name})
	a.call(200, tokens[0], partyRoute, obj{"action": "invite", "username": guest.Name})
	for i := 1; i <= 3; i++ {
		a.call(200, tokens[i], partyRoute, obj{"action": "ready", "skin": skins[i], "ready": true})
	}
	a.call(200, key, partyRoute, obj{"action": "accept", "username": users[0].Name})
	group := a.lobby.groups[guest.ID]
	for i, m := range group.Members {
		if m.Ready != (i == 2) || (m.wire == fullWire) != m.Ready {
			t.Fatal("unexpected readiness after regrouping", i, m.Ready)
		}
	}
}

func TestPartyScreeningConsent(t *testing.T) {
	a := testServer(t)
	users, tokens, skins := friendsParty(t, a, 5)
	call := func(status, i int, op, mode string) obj {
		t.Helper()
		return a.call(status, tokens[i], partyRoute, obj{"action": op, "mode": mode, "ready": true, "skin": skins[i]})
	}
	screen := func(status, i int, mode string) obj { t.Helper(); return call(status, i, "screening", mode) }
	view := func(i int) obj { t.Helper(); return a.call(200, tokens[i], "social?game=1", nil) }
	if view(1)["screening"] != false || view(1)["permissions"].(obj)["screening"] != false {
		t.Fatal("expected squad-only default")
	}
	screen(409, 1, "on")
	screen(409, 0, "")
	a.call(200, tokens[0], partyRoute, obj{"action": "promote", "username": users[1].Name})
	if view(1)["permissions"].(obj)["screening"] != true {
		t.Fatal("moderator missing permission")
	}
	call(200, 3, "ready", "")
	screen(200, 0, "on")
	if v := view(3); v["screening"] != true || v["party"].([]any)[3].(obj)["ready"] != false {
		t.Fatal("a new disclosure requires a new ready check")
	}
	screen(200, 1, "off")
	if view(2)["screening"] != false {
		t.Fatal("disable failed")
	}
	screen(200, 1, "on")
	call(200, 0, "policy", "managed")
	if view(2)["screening"] != true {
		t.Fatal("changing team policy changed screening")
	}
	for i := 1; i < len(tokens); i++ {
		call(200, i, "ready", "")
	}
	call(200, 0, "queue", "")
	screen(409, 1, "off")
	a.step.Add(1)
	outsider, tok := a.account("Unrelated")
	a.call(200, tok, "social?game=1", nil)
	a.call(200, tok, partyRoute, obj{"action": "queue", "skin": a.drawKey(tok)})
	a.step.Add(13)
	a.lobby.tick()
	m := a.lobby.current[users[0].ID]
	if m == nil || a.lobby.current[outsider.ID] != m {
		t.Fatal("expected one shared match")
	}
	for i := range tokens {
		v := view(i)
		if v["screening"] != false || v["match"].(obj)["screening"] != true {
			t.Fatal("missing reservation or stale lobby consent")
		}
	}
	other := a.call(200, tok, "social?game=1", nil)["match"].(obj)
	if other["screening"] != nil {
		t.Fatal("unrelated party inherited screening")
	}
	for _, entry := range other["seats"].([]any) {
		if _, ok := entry.(obj)["screening"]; ok {
			t.Fatal("screening exported through public seat")
		}
	}
	a.call(200, tokens[1], partyRoute, obj{"action": "finish", "match": m.id})
	screen(409, 1, "on")
	call(200, 1, "split", "")
	if view(1)["screening"] != false || view(2)["match"].(obj)["screening"] != true {
		t.Fatal("split should leave the old policy only with the live match")
	}
	a.call(200, tokens[0], partyRoute, obj{"action": "finish", "match": m.id})
	if view(0)["screening"] != false {
		t.Fatal("screening carried into the next lobby")
	}
}

func TestPartyHostStartsWithoutReady(t *testing.T) {
	a := testServer(t)
	users, tokens, skins := friendsParty(t, a, 6)
	launches := make([]string, len(users))
	for i := range launches {
		launches[i] = id(16)
	}
	poll := func(i int, wire, phase string) obj {
		t.Helper()
		return a.call(200, tokens[i], "social?game=1&wire="+wire+"&launch="+launches[i]+"&phase="+phase+"&available=1", nil)
	}
	act := func(status, i int, op string) obj {
		t.Helper()
		return a.call(status, tokens[i], partyRoute, obj{"action": op, "skin": skins[i]})
	}
	grant := func(i int) bool { return poll(i, fullWire, "menu")["permissions"].(obj)["forceStart"] == true }
	a.call(200, tokens[0], partyRoute, obj{"action": "promote", "username": users[1].Name})
	act(200, 0, "observe")
	for i := 1; i < 5; i++ {
		act(200, i, "ready")
		poll(i, fullWire, "menu")
	}
	if grant(0) {
		t.Fatal("missing selection")
	}
	act(409, 0, "force")
	act(200, 5, "ready")
	a.call(200, tokens[5], "social", nil)
	act(409, 0, "force")
	poll(5, "19", "menu")
	act(409, 0, "force")
	poll(5, fullWire, "battle")
	act(409, 0, "force")
	poll(5, fullWire, "menu")
	a.call(200, tokens[0], partyRoute, obj{"action": "arrange", "mode": "auto"})
	if !grant(0) || grant(1) || grant(2) {
		t.Fatal("only host gets override")
	}
	act(409, 2, "force")
	act(409, 1, "force")
	act(409, 0, "queue")
	a.call(409, tokens[0], "party?wire="+fullWire, obj{"action": "force", "skin": skins[0]})
	a.call(409, tokens[0], "party?game=1&wire=19", obj{"action": "force", "skin": skins[0]})
	a.step.Add(21)
	if grant(0) {
		t.Fatal("stale heartbeat")
	}
	act(409, 0, "force")
	for i := 1; i < 6; i++ {
		poll(i, fullWire, "menu")
	}
	a.call(200, tokens[3], partyRoute, obj{"action": "ready", "skin": skins[3], "ready": true})
	v := act(200, 0, "force")
	if v["queued"] != true || v["permissions"].(obj)["forceStart"] == true {
		t.Fatal("wrong search state")
	}
	for i, m := range v["party"].([]any) {
		if m.(obj)["ready"] != (i == 0 || i == 3) {
			t.Fatal("override rewrote readiness", i)
		}
	}
	act(200, 1, "cancel")
	if grant(0) == false || a.lobby.groups[users[0].ID].Members[3].Ready == false {
		t.Fatal("cancel lost ready or eligibility")
	}
	act(200, 0, "force")
	a.step.Add(13)
	a.lobby.tick()
	m := a.lobby.current[users[0].ID]
	if m == nil || len(m.seats) != 6 || !m.seats[5].Observer || m.seats[0].ID != users[1].ID {
		t.Fatal("partial start or wrong host")
	}
	for i, u := range users {
		if a.lobby.current[u.ID] != m || m.seats[m.index(u.ID)].Skin != skins[i] {
			t.Fatal("reservation changed", i)
		}
	}
}

func TestPartyStartRechecksUnreadySkin(t *testing.T) {
	a := testServer(t)
	users, tokens, skins := friendsParty(t, a, 2)
	a.call(200, tokens[1], partyRoute, obj{"action": "ready", "skin": skins[1]})
	a.call(200, tokens[1], "social?game=1&phase=menu&wire="+fullWire+"&available=1&launch="+id(16), nil)
	plan := formation{start: a.checkStart(users[0].ID)}
	if plan.start == nil {
		t.Fatal("expected a valid preview")
	}
	if _, err := a.db.Exec("DELETE FROM draws WHERE uid=?", users[1].ID); err != nil {
		t.Fatal(err)
	}
	a.call(409, tokens[0], partyRoute, obj{"action": "force", "skin": skins[0]})
	g := a.lobby.groups[users[0].ID]
	if g.Since != 0 || g.Members[0].Ready {
		t.Fatal("failure must leave lobby editable")
	}
	// A stale preflight must not approve a different choice.
	g.Members[1].Skin = "changed"
	if why := a.lobby.action(users[0], player{}, "force", skins[0], "", false, "", fullWire, plan); why == "" {
		t.Fatal("stale selection")
	}
}

func TestPartyObserverSquadAssignment(t *testing.T) {
	a := testServer(t)
	users, tokens, _ := friendsParty(t, a, 7)
	party := a.lobby.groups[users[0].ID]
	change := func(code, actor int, action string, team int, target ...int) {
		t.Helper()
		req := obj{"action": action, "squad": team}
		if len(target) != 0 {
			req["username"] = users[target[0]].Name
		}
		a.call(code, tokens[actor], partyRoute, req)
	}
	change(409, 2, "observe", 99)
	change(200, 2, "observe", 2)
	change(200, 2, "observe", 1)
	change(200, 1, "join", 1) // Watchers do not consume a playable seat.
	change(409, 2, "join", 1)
	change(200, 2, "join", 2)
	change(200, 0, "bench", 1, 2)
	a.call(200, tokens[0], partyRoute, obj{"action": "policy", "mode": "managed"})
	change(409, 2, "observe", 2)
	change(409, 4, "bench", 2, 2)
	change(200, 0, "bench", 2, 2)
	if m := party.Members[2]; !m.Observer || m.Squad != 2 {
		t.Fatal("observer did not follow assignment")
	}
	change(200, 0, "assign", 3, 3)
	change(200, 0, "bench", 3, 2)
	change(200, 3, "leave", 0)
	if party.squadOf(users[2].ID) != 1 {
		t.Fatal("observer left on a dissolved squad")
	}
	change(200, 0, "assign", 2, 2)
	change(200, 0, "bench", 2, 2)
	change(200, 0, "assign", 2, 2)
	if party.Members[2].Observer {
		t.Fatal("could not start playing on watched squad")
	}
}

func TestPartyAutoSubConsent(t *testing.T) {
	a := testServer(t)
	users, tokens, skins := friendsParty(t, a, 6)
	change := func(code, who, team int, mode string) {
		t.Helper()
		a.call(code, tokens[who], partyRoute, obj{"action": "autosub", "mode": mode, "squad": team})
	}
	change(409, 0, 1, "on")
	a.call(200, tokens[1], partyRoute, obj{"action": "observe", "squad": 1})
	a.call(200, tokens[0], partyRoute, obj{"action": "policy", "mode": "managed"})
	a.call(400, tokens[0], partyRoute, obj{"action": "autosub", "mode": "on", "squad": 1, "username": users[1].Name})
	group := a.lobby.groups[users[0].ID]
	change(409, 1, 2, "on")
	change(200, 1, 1, "on")
	change(200, 1, 1, "off")
	if group.Members[1].AutoSub {
		t.Fatal("observer could not withdraw")
	}
	change(200, 1, 1, "on")
	a.call(200, tokens[0], partyRoute, obj{"action": "bench", "username": users[1].Name, "squad": 2})
	if group.Members[1].AutoSub {
		t.Fatal("consent followed a reassignment")
	}
	change(200, 1, 2, "on")
	for i := 1; i < len(tokens); i++ {
		a.call(200, tokens[i], partyRoute, obj{"action": "ready", "skin": skins[i], "ready": true})
	}
	a.call(200, tokens[0], partyRoute, obj{"action": "queue", "skin": skins[0]})
	change(409, 1, 2, "off")
	a.step.Add(13)
	a.lobby.tick()
	m := a.lobby.current[users[0].ID]
	if m == nil || !m.seats[5].AutoSub || !m.seats[5].Observer || m.seats[5].Team != m.seats[2].Team || group.Members[1].AutoSub {
		t.Fatal("volunteer must be attached to exactly one match and squad")
	}
	for i := range tokens {
		view := a.call(200, tokens[i], "social?game=1", nil)["match"].(obj)
		if (view["seats"].([]any)[5].(obj)["autoSub"] == true) != (i == 0 || i == 1) {
			t.Fatal("volunteer grant visibility", i)
		}
	}
}

func TestPartyConfirmedGuestDeparture(t *testing.T) {
	a := testServer(t)
	users, tokens, skins := friendsParty(t, a, 4)
	for i := 1; i < len(tokens); i++ {
		a.call(200, tokens[i], partyRoute, obj{"action": "ready", "skin": skins[i], "ready": true})
	}
	a.call(200, tokens[0], partyRoute, obj{"action": "queue", "skin": skins[0]})
	a.step.Add(13)
	a.lobby.tick()
	m := a.lobby.current[users[0].ID]
	a.call(200, tokens[0], partyRoute, obj{"action": "hosting", "match": m.id})
	check := func(who int, known, want string) {
		t.Helper()
		view := a.lobby.snapshot(users[who], nil, true, "", known)["match"].(obj)
		if got := fmt.Sprint(view["departed"]); got != want || (view["seats"] == nil) != (known == m.id) {
			t.Fatalf("user %d compact %t departures %s, want %s", who, known == m.id, got, want)
		}
	}
	m.seats[1].lostAt, m.seats[2].lostAt = a.sec(), a.sec()
	a.step.Add(20)
	a.lobby.tick()
	check(0, m.id, "<nil>")
	m.seats[1].lostAt = 0 // Resumed. Seat three has yet to connect.
	a.step.Add(1)
	a.lobby.tick()
	check(0, m.id, "[2]")
	check(0, "", "[2]")
	check(1, m.id, "<nil>")
	a.lobby.depart(m, users[3].ID)
	check(0, m.id, "[2 3]")
	check(0, m.id, "[2 3]")
}
