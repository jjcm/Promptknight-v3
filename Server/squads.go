package main

import (
	"math/rand/v2"
	"slices"
	"sort"
)

// Squad numbers here belong to a single party. They are translated to
// unique combat teams only once the whole party fits in a reservation.
type formation struct {
	start   *startCheck
	Mode    string
	Squad   int
	ratings map[string]float64
}

func partyLimit(wire string) int {
	if wire == fullWire || wire == "" {
		return maxParty
	}
	return maxSquad
}

func (a *party) counts() (int, int) {
	observers := 0
	for _, m := range a.Members {
		if m.Observer {
			observers++
		}
	}
	return len(a.Members) - observers, observers
}

func (a *party) squadOf(id string) int {
	for _, m := range a.Members {
		if m.ID == id {
			return m.Squad
		}
	}
	return 0
}

func (a *party) openSquad() int {
	var sizes [fullField + 1]int
	for _, m := range a.Members {
		if !m.Observer {
			sizes[m.Squad]++
		}
	}
	for i := 1; i <= fullField; i++ {
		if sizes[i] < maxSquad {
			return i
		}
	}
	return 0
}

func (a *party) rebalance() {
	if len(a.Members) == 1 {
		a.Manual = false
	}
	if !a.Manual {
		a.arrange("auto", nil)
	} else {
		a.attachObservers()
	}
}

// Observers occupy separate seats. Keep an explicit choice until that squad
// dissolves, then prefer a populated squad with the fewest observers.
func (a *party) attachObservers() {
	var active [fullField + 1]bool
	var watching [fullField + 1]int
	for _, m := range a.Members {
		if !m.Observer {
			active[m.Squad] = true
		} else {
			watching[m.Squad]++
		}
	}
	for i := range a.Members {
		m := &a.Members[i]
		if !m.Observer || active[m.Squad] {
			continue
		}
		best := 0
		for j := 1; j <= fullField; j++ {
			if active[j] && (best == 0 || watching[j] < watching[best]) {
				best = j
			}
		}
		m.Squad, m.Ready, m.wire, m.AutoSub = best, false, "", false
		watching[best]++
	}
}

// Spread five friends across a trio and a duo. Keep join order and
// party leadership independent of team assignment.
func (a *party) arrange(mode string, ratings map[string]float64) {
	var players []*member
	for i := range a.Members {
		if !a.Members[i].Observer {
			players = append(players, &a.Members[i])
		}
	}
	a.Manual = mode != "auto"
	n := (len(players) + maxSquad - 1) / maxSquad
	switch mode {
	case "shuffle":
		rand.Shuffle(len(players), func(i, j int) { players[i], players[j] = players[j], players[i] })
	case "balance":
		sort.SliceStable(players, func(i, j int) bool { return ratings[players[i].ID] > ratings[players[j].ID] })
	}
	for i, v := range players {
		team := i % n
		if mode == "balance" && (i/n)%2 == 1 {
			team = n - 1 - team
		}
		if v.Squad != team+1 {
			v.Ready, v.wire = false, ""
		}
		v.Squad = team + 1
	}
	a.attachObservers()
}

func (a *party) move(id string, dest int, observe bool) string {
	players, watchers := a.counts()
	for i := range a.Members {
		m := &a.Members[i]
		if m.ID != id {
			continue
		}
		if observe {
			if !m.Observer && (watchers >= maxObservers || players <= 1) {
				return "Keep one player and at most eight observers."
			}
			if m.Observer && (dest == 0 || dest == m.Squad) {
				return "Choose a different squad to watch."
			}
			if dest != 0 {
				if !slices.ContainsFunc(a.Members, func(v member) bool {
					return v.ID != id && !v.Observer && v.Squad == dest
				}) {
					return "Choose a squad with a player."
				}
				m.Squad = dest
				// An explicit destination fixes the current squads in place.
				a.Manual = true
			}
			m.Observer, m.AutoSub = true, false
			a.rebalance()
		} else {
			if m.Observer && players >= fullField {
				return "All player seats are taken."
			}
			if dest < 1 || dest > fullField || (!m.Observer && dest == m.Squad) {
				return "Choose a different squad."
			}
			size := 0
			for _, v := range a.Members {
				if !v.Observer && v.Squad == dest {
					size++
				}
			}
			if size >= maxSquad {
				return "That squad is full."
			}
			a.Manual = true
			m.Observer, m.Squad, m.AutoSub = false, dest, false
			a.attachObservers()
		}
		return ""
	}
	return "Refresh your party."
}

// Use recent results with a neutral prior for new players. The score is
// transient, never sent to other members and never used for public seeding.
func (s *server) partyRatings(id string) (map[string]float64, error) {
	l := s.lobby
	l.Lock()
	a := l.groups[id]
	var ids []string
	if a != nil && l.access(a, id).Arrange {
		for _, m := range a.Members {
			if !m.Observer {
				ids = append(ids, m.ID)
			}
		}
	}
	l.Unlock()
	scores := map[string]float64{}
	for _, uid := range ids {
		var score float64
		err := s.db.QueryRow(`SELECT (5.0+coalesce(sum(min(eliminations,8) + (100-rank)/100.0),0))/(5+count(*))
            FROM (SELECT rank,eliminations FROM rounds WHERE uid=? ORDER BY played DESC, match LIMIT 20)`, uid).Scan(&score)
		if err != nil {
			return nil, err
		}
		scores[uid] = score
	}
	return scores, nil
}

func (l *lobby) playing(a *party) bool {
	return slices.ContainsFunc(a.Members, func(m member) bool { return l.current[m.ID] != nil })
}

// A returning guest can start a breakaway while others still play. Only
// friends who explicitly choose the same action follow. Never move a live
// reservation, including a listen host still serving the remaining guests.
func (l *lobby) canSplit(a *party, id string) bool {
	return a.Since == 0 && l.current[id] == nil && l.playing(a) &&
		slices.ContainsFunc(a.Members, func(m member) bool { return m.ID == id && m.returned })
}

func (l *lobby) splitOff(a *party, id string) string {
	if !l.canSplit(a, id) {
		return "Return to the lobby while friends are still playing."
	}
	i := slices.IndexFunc(a.Members, func(m member) bool { return m.ID == id })
	if i < 0 {
		return "Refresh your party."
	}
	who := a.Members[i]
	b := a.split
	if b == nil || !b.breakaway || len(b.Members) == 0 || len(b.Members) >= fullField {
		b = &party{breakaway: true}
		a.split = b
	}
	l.remove(id)
	b.Members = append(b.Members, member{player: who.player, Skin: who.Skin, Squad: b.openSquad()})
	b.rebalance()
	b.reset()
	l.groups[id] = b
	return ""
}
