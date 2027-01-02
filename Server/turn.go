package main

import "net/http"

// The caller can only turn their own current preview. One short exchange
// carries the latest angles for the lobby. It never touches ready status,
// presence, matchmaking, game-facing direction or the player's saved locker.
func (s *server) turnPreview(w http.ResponseWriter, r *http.Request, p player) {
	var q struct {
		Launch, Skin, Leader string
		Sequence             uint32
		Turn                 int
	}
	if !parse(w, r, &q, 512) || s.limit(w, "turn/"+p.ID, 320, 60) {
		return
	}
	if !validID(q.Launch, 32) || !validID(q.Leader, 32) || !skinKey.MatchString(q.Skin) || q.Sequence == 0 || q.Turn < -3600000 || q.Turn > 3600000 {
		bad(w, "Invalid preview turn.")
		return
	}
	type angle struct {
		ID   string `json:"id"`
		Turn int    `json:"turn"`
	}
	l := s.lobby
	l.Lock()
	group := l.groups[p.ID]
	if group == nil || len(group.Members) < 2 || group.leader() != q.Leader || l.launch[p.ID] != q.Launch || l.current[p.ID] != nil {
		l.Unlock()
		problem(w, http.StatusConflict, "Refresh the party before turning.")
		return
	}
	own := group.squadOf(p.ID)
	views := make([]angle, 0, maxSquad)
	for i := range group.Members {
		m := &group.Members[i]
		if m.ID == p.ID {
			if q.Skin == m.Skin && (m.turnLaunch != q.Launch || q.Sequence > m.turnSeq) {
				m.turn, m.turnSeq, m.turnLaunch = q.Turn, q.Sequence, q.Launch
			}
		} else if !m.Observer && own != 0 && own == m.Squad && m.turnLaunch != "" && l.launch[m.ID] == m.turnLaunch {
			views = append(views, angle{m.ID, m.turn})
		}
	}
	l.Unlock()
	ok(w, obj{"angles": views})
}
