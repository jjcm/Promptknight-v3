package main

// Party authority belongs to a live membership. It has no connection to
// friendship, account administration, the listen host or a squad's drop lead.
// Read and enforce these decisions under the lobby lock. Only snapshots get
// the viewer-specific fields, never the stored party or a reserved seat.
type partyRole string

const (
	partyHost      partyRole = "host"
	partyModerator partyRole = "moderator"
	partyMember    partyRole = "member"
)

type partyPermissions struct {
	AutoSub    bool `json:"autoSub"`
	ForceStart bool `json:"forceStart"`
	Screening  bool `json:"screening"`
	Invite     bool `json:"invite"`
	Arrange    bool `json:"arrange"`
	Policy     bool `json:"policy"`
	SelfAssign bool `json:"selfAssign"`
	Queue      bool `json:"queue"`
}

type memberPermissions struct {
	Role       partyRole `json:"role"`
	CanPromote bool      `json:"canPromote,omitempty"`
	CanDemote  bool      `json:"canDemote,omitempty"`
	CanKick    bool      `json:"canKick,omitempty"`
	CanMove    bool      `json:"canMove,omitempty"`
}

type partyAccess struct {
	partyPermissions
	group  *party
	viewer string
	role   partyRole
	idle   bool
}

func (a *party) roleOf(m member) partyRole {
	if m.ID == a.leader() {
		return partyHost
	}
	if m.moderator {
		return partyModerator
	}
	return partyMember
}

func (l *lobby) access(a *party, id string) partyAccess {
	for _, m := range a.Members {
		if m.ID != id {
			continue
		}
		role := a.roleOf(m)
		idle := a.Since == 0 && !l.playing(a)
		coordinate := idle && (role == partyHost || role == partyModerator)
		return partyAccess{group: a, viewer: id, role: role, idle: idle, partyPermissions: partyPermissions{
			AutoSub: idle && m.Observer && m.Squad > 0,
			Invite:  idle && len(a.Members) < maxParty,
			Arrange: coordinate, Policy: coordinate, Screening: coordinate && len(a.Members) > 1,
			SelfAssign: idle && (!a.Managed || coordinate),
			Queue:      idle && role == partyHost,
			ForceStart: idle && role == partyHost && l.canOverrideReady(a),
		}}
	}
	return partyAccess{}
}

// A party may skip the ready button, never the native lobby, version,
// selected outfit, party authority, or one-match-at-a-time checks.
func (l *lobby) available(m member, now int64) bool {
	return m.Skin != "" && m.availableUntil > now && m.availableLaunch != "" &&
		m.availableLaunch == l.launch[m.ID] && l.current[m.ID] == nil
}

func (l *lobby) canOverrideReady(a *party) bool {
	now := l.server.sec()
	pending := false
	if players, _ := a.counts(); players == 0 {
		return false
	}
	for _, m := range a.Members[1:] {
		if l.game[m.ID]+20 < now || m.Skin == "" {
			return false
		}
		if m.Ready {
			if m.wire != fullWire {
				return false
			}
		} else {
			if !l.available(m, now) {
				return false
			}
			pending = true
		}
	}
	return pending
}

// Check ownership outside the lobby lock, then compare the current group
// and every selection under lock before starting a search.
type startCheck struct {
	party *party
	skins map[string]string
}

func (s *server) checkStart(uid string) *startCheck {
	l := s.lobby
	l.Lock()
	a := l.groups[uid]
	if a == nil || !l.access(a, uid).ForceStart {
		l.Unlock()
		return nil
	}
	check := &startCheck{party: a, skins: map[string]string{}}
	for _, m := range a.Members[1:] {
		check.skins[m.ID] = m.Skin
	}
	l.Unlock()
	for id, skin := range check.skins {
		if !s.canEnter(id, skin) {
			return nil
		}
	}
	return check
}

// Batch arrangements span the playing field. Direct interventions respect
// rank and never target oneself. Every click rechecks current membership.
func (v partyAccess) permissionsFor(m member) memberPermissions {
	role := v.group.roleOf(m)
	grants := memberPermissions{Role: role}
	if !v.idle || m.ID == v.viewer {
		return grants
	}
	switch v.role {
	case partyHost:
		grants.CanPromote = role == partyMember
		grants.CanDemote = role == partyModerator
		grants.CanMove, grants.CanKick = true, true
	case partyModerator:
		grants.CanMove, grants.CanKick = role == partyMember, role == partyMember
	}
	return grants
}

func (v partyAccess) target(id string) (*member, memberPermissions) {
	if id != "" && v.group != nil {
		for i, m := range v.group.Members {
			if m.ID == id {
				return &v.group.Members[i], v.permissionsFor(m)
			}
		}
	}
	return nil, memberPermissions{}
}

func (a *party) teamPolicy() string {
	if a.Managed {
		return "managed"
	}
	return "open"
}

func (a *party) needsPartyWire() bool {
	if a.screening || a.Managed || a.Manual || len(a.Members) > maxSquad {
		return true
	}
	for _, m := range a.Members {
		if m.moderator || m.Observer {
			return true
		}
	}
	return false
}

func (l *lobby) manage(v partyAccess, target, op string, plan formation) string {
	a := v.group
	subject, grants := v.target(target)
	switch {
	case op == "autosub" && v.AutoSub && target == "":
		for i := range a.Members {
			m := &a.Members[i]
			if m.ID == v.viewer && plan.Squad == m.Squad && (plan.Mode == "on" || plan.Mode == "off") {
				m.AutoSub = plan.Mode == "on"
				return ""
			}
		}
		return "Check your current squad before volunteering."
	case op == "promote" && grants.CanPromote:
		subject.moderator = true
	case op == "demote" && grants.CanDemote:
		subject.moderator = false
	case op == "kick" && grants.CanKick:
		l.remove(target)
	case op == "screening" && v.Screening:
		if plan.Mode != "on" && plan.Mode != "off" {
			return "Choose whether to allow early party viewing."
		}
		if enable := plan.Mode == "on"; a.screening != enable {
			a.screening = enable
			a.reset() // Clear ready indicators for the new visibility rule.
		}
	case op == "policy" && v.Policy:
		if plan.Mode != "open" && plan.Mode != "managed" {
			return "Choose open or managed squads."
		}
		a.Managed = plan.Mode == "managed"
	case op == "arrange" && v.Arrange:
		if plan.Mode != "shuffle" && plan.Mode != "balance" && plan.Mode != "auto" {
			return "Choose a squad arrangement."
		}
		a.arrange(plan.Mode, plan.ratings)
		a.reset()
	case (op == "join" || op == "observe") && v.SelfAssign, (op == "assign" || op == "bench") && grants.CanMove:
		if op == "join" || op == "observe" {
			target = v.viewer
		}
		if why := a.move(target, plan.Squad, op == "observe" || op == "bench"); why != "" {
			return why
		}
		a.reset()
	default:
		return "This party action is unavailable. Check your role and team policy."
	}
	return ""
}
