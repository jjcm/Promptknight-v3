package main

import (
	"log"
	"math/rand/v2"
	"regexp"
	"slices"
	"sort"
	"strings"
	"sync"
)

// Wires 7+ reserve whole parties in separate 100-seat fields. Wire 8 adds
// harvests. Wire 9 changes jump corrections and the squad result payload.
// Wire 10 adds shared wildlife and changes the collision landscape.
// Wire 11 isolates inventory actions and carried fruit replication.
// Wire 12 combines the two protocols with the new terrain, weapons and final shot.
// Wire 13 separates the new playable cliff contours, ledges and cable network.
// Wire 14 carries the shotgun cone, new traversal paths and snow collision.
// Wire 15 adds supply selection, chained boosts and new use actions.
// Wire 16 adds wind-driven jumps, breakable lofts and roof decisions in motor snapshots.
// Wire 17 keeps tree collision and damage indices in sync along waterways.
// Wire 18 pairs a trigger with the accepted view and equipped weapon.
// Wire 19 changes basin collision, the harvest layout and aimed supply throws.
// Wire 20 separates social parties, combat squads and observer seats.
// Wire 21 binds observers to squads and supports live substitutions.
const (
	fullWire     = "21"
	fullField    = 100
	legacyField  = 32
	maxSquad     = 4
	maxObservers = 8
	maxParty     = fullField + maxObservers
)

func fullRoster(wire string) bool {
	return wire == "7" || wire == "8" || wire == "9" || wire == "10" || wire == "11" || wire == "12" || wire == "13" || wire == "14" || wire == "15" || wire == "16" || wire == "17" || wire == "18" || wire == "19" || wire == "20" || wire == fullWire
}

func capacity(pool string) (humans, field int) {
	if wire, _, ok := strings.Cut(pool, "/"); ok && fullRoster(wire) {
		return fullField, fullField
	}
	return 8, legacyField
}

var skinKey = regexp.MustCompile(`^[a-z0-9_]{1,72}$`)

type member struct {
	memberPermissions
	// A game heartbeat confirms the client can travel with the published
	// skin. Never derive this from the social website or the ready toggle.
	availableUntil  int64
	availableLaunch string
	Available       bool `json:"available,omitempty"`
	AutoSub         bool `json:"autoSub,omitempty"`
	moderator       bool
	Squad           int  `json:"squad"`
	Observer        bool `json:"observer,omitempty"`
	Busy            bool `json:"inMatch,omitempty"`

	player
	Ready    bool   `json:"ready"`
	Crowns   int    `json:"crowns,omitempty"`
	Skin     string `json:"skin"`
	Title    string `json:"title,omitempty"`
	Digest   string `json:"digest,omitempty"`
	Portrait string `json:"portrait,omitempty"`
	wire     string
	returned bool // This member returned from the party’s current reservation.
	// Preview-only state. Never export a launch ID or copy it into a seat.
	turn       int
	turnSeq    uint32
	turnLaunch string
}
type party struct {
	screening bool // Consent for the next reservation only.
	Managed   bool
	Manual    bool
	split     *party
	breakaway bool
	Members   []member
	Since     int64
	Pool      string
}

func (p *party) leader() string { return p.Members[0].ID }
func (p *party) reset() {
	p.Since = 0
	p.Pool = ""
	for i := range p.Members {
		p.Members[i].Ready = false
		p.Members[i].wire = ""
	}
}

type invite struct {
	player
	expires int64
	group   *party
	limit   int
}
type seat struct {
	AutoSub   bool `json:"autoSub,omitempty"`
	screening bool // Immutable for this seat. Never broadcast another party's policy.
	Party     int  `json:"party,omitempty"`
	Observer  bool `json:"observer,omitempty"`
	player
	Slot     int     `json:"slot"`
	Team     int     `json:"team"`
	Skin     string  `json:"skin"`
	Proof    string  `json:"proof,omitempty"`
	Return   *outfit `json:"return,omitempty"`
	Crowns   int     `json:"crowns,omitempty"`
	Digest   string  `json:"digest,omitempty"`
	Portrait string  `json:"portrait,omitempty"`
	Title    string  `json:"title,omitempty"`
	ticket   string
	left     bool
	lostAt   int64 // Only set after a previously connected relay has gone away.
}
type reservation struct {
	trace         int // Short-lived diagnostic label only. Never a lookup key or credential.
	field         int
	setupExtra    int64
	art           *manifestArt
	id            string
	start, closed int64
	seats         []seat
	ready         bool
	hostRetired   bool // May continue simulating for connected guests.
	peers         map[int]*peer
}

func (m *reservation) index(uid string) int {
	return slices.IndexFunc(m.seats, func(v seat) bool { return v.ID == uid })
}

type lobby struct {
	sync.Mutex
	server     *server
	groups     map[string]*party
	invites    map[string]map[string]invite
	seen, game map[string]int64
	launch     map[string]string
	activity   map[string]activity
	matches    map[string]*reservation
	current    map[string]*reservation
}

func newLobby(s *server) *lobby {
	return &lobby{server: s, groups: map[string]*party{}, invites: map[string]map[string]invite{}, seen: map[string]int64{}, game: map[string]int64{}, launch: map[string]string{}, activity: map[string]activity{}, matches: map[string]*reservation{}, current: map[string]*reservation{}}
}
func (l *lobby) solo(p player) *party {
	a := l.groups[p.ID]
	if a == nil {
		a = &party{Members: []member{{player: p, Squad: 1}}}
		l.groups[p.ID] = a
	}
	return a
}
func (l *lobby) remove(uid string) {
	a := l.groups[uid]
	if a == nil {
		return
	}
	a.Members = slices.DeleteFunc(a.Members, func(m member) bool { return m.ID == uid })
	if len(a.Members) > 0 {
		if len(a.Members) == 1 {
			a.screening = false
		}
		a.Members[0].moderator = false
	}
	a.reset()
	if !l.playing(a) {
		a.rebalance()
	} else {
		a.attachObservers()
	}
	delete(l.groups, uid)
	for _, list := range l.invites {
		delete(list, uid)
	}
}
func (l *lobby) revoke(a, b string) {
	l.Lock()
	defer l.Unlock()
	delete(l.invites[a], b)
	delete(l.invites[b], a)
}
func (l *lobby) action(p, target player, op, skin, match string, ready bool, pool, wire string, plan formation) string {
	l.Lock()
	defer l.Unlock()
	now := l.server.sec()
	l.seen[p.ID] = now
	group := l.solo(p)
	access := l.access(group, p.ID)
	if m := l.current[p.ID]; m != nil {
		if match != m.id {
			return "You already have a match."
		}
		switch op {
		case "hosting":
			if m.index(p.ID) != 0 {
				return "Only the host can open the island."
			}
			m.ready = true
		case "retire":
			if m.index(p.ID) != 0 || !m.ready {
				return "Only the active host can stay connected as a server."
			}
			m.hostRetired = true
			l.closeEmpty(m)
		case "finish":
			l.depart(m, p.ID)
		default:
			return "Finish your current match first."
		}
		return ""
	}
	if op == "finish" || op == "retire" {
		return ""
	}
	if group.Since > 0 && op != "cancel" && op != "leave" && op != "decline" {
		return "Cancel matchmaking first."
	}
	switch op {
	case "invite":
		if l.playing(group) {
			return "Regroup or wait for your party to return before inviting."
		}
		if !access.Invite || len(group.Members) >= partyLimit(wire) {
			return "Your party is full."
		}
		if l.groups[target.ID] == group {
			return "Already in your party."
		}
		if l.invites[target.ID] == nil {
			l.invites[target.ID] = map[string]invite{}
		}
		l.invites[target.ID][p.ID] = invite{p, now + 180, group, partyLimit(wire)}
	case "decline":
		delete(l.invites[p.ID], target.ID)
	case "accept":
		v, ok := l.invites[p.ID][target.ID]
		if !ok || v.expires <= now || l.groups[target.ID] != v.group || v.group.Since > 0 || l.playing(v.group) {
			return "That invitation has expired."
		}
		if len(group.Members) > 1 {
			return "Leave your current party first."
		}
		if len(v.group.Members) >= min(v.limit, partyLimit(wire)) {
			return "That party is full."
		}
		l.remove(p.ID)
		// Adding to an existing squad keeps everyone's explicit readiness.
		// If auto grouping moves players to another squad they must opt in again.
		players, _ := v.group.counts()
		entry := member{player: p, Observer: players >= fullField}
		if !entry.Observer {
			entry.Squad = v.group.openSquad()
		}
		v.group.breakaway = false // An outside invite ends the opt-in group.
		v.group.Members = append(v.group.Members, entry)
		v.group.rebalance()
		l.groups[p.ID] = v.group
		delete(l.invites, p.ID)
	case "autosub", "arrange", "join", "observe", "split", "policy", "screening", "assign", "bench", "promote", "demote", "kick":
		if op != "kick" && wire != fullWire && wire != "" {
			return "Update the game to manage squads."
		}
		if op == "split" {
			return l.splitOff(group, p.ID)
		}
		return l.manage(access, target.ID, op, plan)
	case "leave":
		l.remove(p.ID)
	case "ready", "queue", "force":
		if skin == "" {
			return "Choose your skin first."
		}
		if wire != fullWire && group.needsPartyWire() {
			return "Update the game to use this party."
		}
		starting := op == "queue" || op == "force"
		if starting && !access.Queue {
			return "Only the party host can start a search when everyone is back."
		}
		if op == "force" && (wire != fullWire || !access.ForceStart || plan.start == nil || plan.start.party != group) {
			return "Start anyway requires the party host and everyone in the game lobby."
		}
		if starting {
			// Only commit the leader's implicit ready after validating all
			// members. A failed requeue must leave their skin picker usable.
			for _, v := range group.Members {
				if l.game[v.ID]+20 < now || l.current[v.ID] != nil {
					return "Everyone needs to be in the game lobby."
				}
				if v.ID == p.ID {
					continue
				}
				if op == "force" {
					if plan.start.skins[v.ID] != v.Skin || v.Skin == "" {
						return "The party changed. Check everyone’s selection and try again."
					}
					if !v.Ready && l.available(v, now) {
						continue
					}
				}
				if !v.Ready {
					return "Everyone needs to be ready in the game."
				}
				if v.wire != wire {
					return "Your party is running different versions. Update PromptKnight at promptknight.fun and ready up again."
				}
			}
			if fighters, _ := group.counts(); fighters == 0 {
				return "Choose at least one player."
			}
			group.Since = now
			group.breakaway = false // Later volunteers start a fresh group even if this search is canceled.
			// Keep the native client protocols separate in public matchmaking
			// and in private playtest pools. Both clients can still use the social API.
			group.Pool = wire + "/" + pool
		}
		for i := range group.Members {
			if m := &group.Members[i]; m.ID == p.ID {
				m.Ready = ready || starting
				if m.Skin != skin {
					m.availableUntil = 0
					m.turn = 0
				}
				m.Skin = skin
				m.wire = wire
			}
		}
	case "cancel":
		wasSearching := group.Since != 0
		group.Since, group.Pool = 0, ""
		// Find Match implicitly readies the leader. Unlock that picker
		// and the canceling player, preserving everyone else's explicit
		// Ready Up, including the wire version checked on requeue.
		for i := range group.Members {
			if m := &group.Members[i]; (wasSearching && i == 0) || m.ID == p.ID {
				m.Ready, m.wire = false, ""
			}
		}
	default:
		return "Unknown party action."
	}
	return ""
}

// Ignore delayed exits from a previous copy of the game. Browser sessions
// and a match already assigned to this player must remain untouched.
func (l *lobby) exitLobby(uid, launch string) {
	l.Lock()
	defer l.Unlock()
	if launch == "" || l.launch[uid] != launch || l.current[uid] != nil {
		return
	}
	l.remove(uid)
	delete(l.launch, uid)
	delete(l.game, uid)
	delete(l.activity, uid)
}
func (l *lobby) snapshot(p player, contacts []contact, inGame bool, launch, knownMatch string) obj {
	l.Lock()
	defer l.Unlock()
	now := l.server.sec()
	l.seen[p.ID] = now
	if inGame {
		l.game[p.ID] = now
		if validID(launch, 32) {
			l.launch[p.ID] = launch
		}
	}
	a := l.solo(p)
	for i := range contacts {
		if contacts[i].Relation == "friend" {
			contacts[i].Online = l.seen[contacts[i].ID]+25 >= now
			v, ok := l.invites[contacts[i].ID][p.ID]
			contacts[i].Invited = ok && v.expires > now && v.group == a && l.groups[contacts[i].ID] != a
		}
	}
	// Membership and friendship are checked again at acceptance. A timestamp
	// distinguishes a fresh invitation from the same sender after dismissal.
	type invitation struct {
		player
		Expires int64 `json:"expires"`
	}
	invitations := []invitation{}
	for _, k := range orderedKeys(l.invites[p.ID]) {
		v := l.invites[p.ID][k]
		if v.expires > now && l.groups[k] == v.group && v.group.Since == 0 && !l.playing(v.group) && len(v.group.Members) < v.limit {
			invitations = append(invitations, invitation{v.player, v.expires})
		}
	}
	members := slices.Clone(a.Members)
	access := l.access(a, p.ID)
	for i := range members {
		members[i].memberPermissions = access.permissionsFor(members[i])
		members[i].Busy = l.current[members[i].ID] != nil
		members[i].Available = l.available(members[i], now)
	}
	result := obj{"user": p, "friends": contacts, "party": members, "partyLimit": maxParty, "squadLimit": maxSquad, "observerLimit": maxObservers, "canSplit": l.canSplit(a, p.ID), "leader": a.leader(), "invites": invitations, "queued": a.Since > 0, "queueSeconds": int64(0)}
	result["permissions"] = access.partyPermissions
	result["teamPolicy"] = a.teamPolicy()
	result["screening"] = a.screening
	if a.Since > 0 {
		result["queueSeconds"] = now - a.Since
	}
	if m := l.current[p.ID]; m != nil && inGame {
		status := obj{"id": m.id, "hosting": m.ready}
		if m.ready && m.peers[0] == nil && m.seats[0].lostAt != 0 {
			status["hostAway"] = true
		}
		// Only the simulation host needs final guest departures. A missing
		// socket is recoverable until depart has actually retired its slot.
		// Include this even on compact polls for an already known roster.
		if m.ready && m.seats[0].ID == p.ID {
			var departed []int
			for i := 1; i < len(m.seats); i++ {
				if m.seats[i].left {
					departed = append(departed, i)
				}
			}
			if len(departed) > 0 {
				status["departed"] = departed
			}
		}
		result["match"] = status
		// The full-field roster is immutable. Only skip it for a client that
		// already has this exact reservation. Hosting can change every poll.
		if m.field == fullField && m.id == knownMatch {
			return result
		}
		i := m.index(p.ID)
		if m.seats[i].screening {
			status["screening"] = true
		}
		seats := slices.Clone(m.seats)
		for j := range seats {
			if i != 0 && i != j {
				seats[j].Proof = ""
				seats[j].AutoSub = false
			}
		}
		status["trace"], status["field"], status["setupSeconds"] = m.trace, m.field, 102+m.setupExtra
		status["seats"], status["slot"] = seats, i
		status["ticket"], status["proof"] = seats[i].ticket, seats[i].Proof
	}
	return result
}
func (l *lobby) scoring(host, match string) (map[string]string, int) {
	l.Lock()
	defer l.Unlock()
	m := l.matches[match]
	if m == nil || len(m.seats) == 0 || m.seats[0].ID != host || !m.ready {
		return nil, 0
	}
	a := map[string]string{}
	for _, v := range m.seats {
		if !v.Observer {
			a[v.ID] = v.Skin
		}
	}
	field := m.field
	if field == 0 {
		field = legacyField
	}
	return a, field
}

// Snapshot the presenters under the mutex. Never hold a lobby lock
// while checking current locker permissions in SQLite.
func (l *lobby) presenters(uid, key string) []string {
	l.Lock()
	defer l.Unlock()
	var ids []string
	if g := l.groups[uid]; g != nil {
		own := g.squadOf(uid)
		for _, m := range g.Members {
			if !m.Observer && m.ID != uid && m.Skin == key && m.Squad == own {
				ids = append(ids, m.ID)
			}
		}
	}
	return ids
}
func (s *server) previewing(uid, key string) bool {
	for _, id := range s.lobby.presenters(uid, key) {
		if s.canEnter(id, key) {
			return true
		}
	}
	return false
}
func (l *lobby) visible(uid, key string) bool {
	l.Lock()
	defer l.Unlock()
	if m := l.current[uid]; m != nil {
		for _, v := range m.seats {
			if v.Skin == key {
				return true
			}
		}
	}
	return false
}

// The listen host can return to the menu while its process still runs
// the world. The last guest ends that lease. Keep the scoring grace period.
func (l *lobby) closeEmpty(m *reservation) {
	if !m.hostRetired || m.closed != 0 {
		return
	}
	for i := 1; i < len(m.seats); i++ {
		if !m.seats[i].left {
			return
		}
	}
	l.depart(m, m.seats[0].ID)
}
func (l *lobby) depart(m *reservation, uid string) {
	slot := m.index(uid)
	if slot < 0 || m.closed != 0 {
		return
	}
	if slot == 0 {
		m.closed = l.server.sec()
		log.Printf("relay trace=%d ended elapsed_s=%d connected=%d hosting=%t", m.trace, m.closed-m.start, len(m.peers), m.ready)
	}
	for i, v := range m.seats {
		if slot != 0 && i != slot {
			continue
		}
		m.seats[i].left = true
		if l.current[v.ID] == m {
			delete(l.current, v.ID)
			if a := l.groups[v.ID]; a != nil {
				for i := range a.Members {
					if a.Members[i].ID == v.ID {
						a.Members[i].returned = true
						break
					}
				}
				// Keep displayed squads stable through partial departures.
				if !l.playing(a) {
					a.split = nil
					a.rebalance()
				}
			}
			l.game[v.ID] = l.server.sec()
		}
		if x := m.peers[i]; x != nil {
			x.cancel()
			delete(m.peers, i)
		}
	}
	if slot != 0 {
		l.closeEmpty(m)
	}
}
func (l *lobby) tick() {
	l.Lock()
	defer l.Unlock()
	now := l.server.sec()
	for key, m := range l.matches {
		if m.closed != 0 {
			if m.closed+240 < now {
				delete(l.matches, key)
			}
			continue
		}
		// A missing socket on first join is normal. Once connected, give
		// lost peers a short reconnect window even if their web tab is open.
		for i, v := range m.seats {
			if !v.left && m.peers[i] == nil && v.lostAt != 0 && v.lostAt+20 < now {
				l.depart(m, v.ID)
			}
		}
		if m.closed != 0 {
			continue
		}
		if m.start+3600 < now || (!m.ready && m.start+110+m.setupExtra < now) || (m.start+90 < now && m.peers[0] == nil && l.game[m.seats[0].ID]+60 < now) {
			l.depart(m, m.seats[0].ID)
		}
	}
	for uid, a := range l.activity {
		if now > a.seen+30 {
			delete(l.activity, uid)
		}
	}
	for target, list := range l.invites {
		for sender, inv := range list {
			if inv.expires <= now {
				delete(list, sender)
			}
		}
		if len(list) == 0 {
			delete(l.invites, target)
		}
	}
	// Crash fallback uses native heartbeats only. The social website has
	// a separate lifetime and cannot keep an abandoned lobby seat alive.
	for uid := range l.launch {
		if l.current[uid] == nil && now > l.game[uid]+30 {
			l.remove(uid)
			delete(l.launch, uid)
			delete(l.game, uid)
		}
	}
	for k, t := range l.seen {
		if now > t+600 && l.current[k] == nil {
			l.remove(k)
			delete(l.seen, k)
			delete(l.launch, k)
			delete(l.game, k)
		}
	}
	queue := []*party{}
	for uid, a := range l.groups {
		if uid != a.leader() || a.Since == 0 {
			continue
		}
		for _, m := range a.Members {
			if l.game[m.ID]+25 < now || l.current[m.ID] != nil {
				a.reset()
				break
			}
		}
		if a.Since > 0 {
			queue = append(queue, a)
		}
	}
	sort.Slice(queue, func(i, j int) bool {
		if queue[i].Since == queue[j].Since {
			return queue[i].leader() < queue[j].leader()
		}
		return queue[i].Since < queue[j].Since
	})
	for len(queue) > 0 {
		seats, field := capacity(queue[0].Pool)
		chosen := []*party{}
		tail := []*party{}
		count, watchers := 0, 0
		for _, a := range queue {
			playing, watching := a.counts()
			if a.Pool == queue[0].Pool && count+playing <= seats && watchers+watching <= maxObservers {
				chosen = append(chosen, a)
				count += playing
				watchers += watching
			} else {
				tail = append(tail, a)
			}
		}
		// Avoid splitting a party. Give a second team 12s to arrive, then fill with bots.
		if count < seats && queue[0].Since+12 > now {
			// Skip this group for this tick, but let a full room in another group launch.
			pool := queue[0].Pool
			queue = slices.DeleteFunc(tail, func(a *party) bool { return a.Pool == pool })
			continue
		}
		m := &reservation{id: id(16), trace: 100000000 + rand.IntN(900000000), field: field, start: now, peers: map[int]*peer{}}
		if field == fullField {
			m.art = &manifestArt{}
		}
		// Slots are transport addresses. A squad has a match-wide team
		// number, while a party number only groups friends for spectating.
		nextTeam := 1
		teams := make([][fullField + 1]int, len(chosen))
		for _, observers := range []bool{false, true} {
			for pi, a := range chosen {
				for _, v := range a.Members {
					if v.Observer != observers {
						continue
					}
					if !observers && teams[pi][v.Squad] == 0 {
						teams[pi][v.Squad] = nextTeam
						nextTeam++
					}
					slot := seat{player: v.player, Slot: len(m.seats), Team: teams[pi][v.Squad], Skin: v.Skin, Proof: id(16), ticket: id(32), Observer: observers}
					if strings.HasPrefix(a.Pool, fullWire+"/") || strings.HasPrefix(a.Pool, "20/") {
						slot.Party = pi + 1
						slot.screening = a.screening
						slot.AutoSub = v.Observer && v.AutoSub
					}
					m.seats = append(m.seats, slot)
					l.current[v.ID] = m
				}
				if observers {
					a.reset()
					a.screening = false
					a.split = nil
					for i := range a.Members {
						a.Members[i].returned = false
						a.Members[i].AutoSub = false
					}
				}
			}
		}
		// Cold clients must fetch and verify their whole cast before travel.
		// Only increase the join budget for distinct custom art. A missing
		// host still expires on the normal heartbeat and reconnect paths.
		if field == fullField {
			art := make(map[string]bool, count)
			for _, v := range m.seats {
				if !stock[v.Skin] {
					art[v.Skin] = true
				}
			}
			m.setupExtra = int64(4 * max(0, len(art)-4))
		}
		l.matches[m.id] = m
		log.Printf("relay trace=%d reserved seats=%d field=%d", m.trace, len(m.seats), m.field)
		queue = tail
	}
}
