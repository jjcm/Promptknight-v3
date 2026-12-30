package main

import (
	"context"
	"database/sql"
	"net/http"
	"strings"
)

// Keep the lookup separate from the matchmaking lock. Admin reporting must
// never change membership, party size, authority or the actual game state.
func (s *server) adminTestAccounts(ctx context.Context) (map[string]bool, error) {
	rows, err := s.db.QueryContext(ctx, "SELECT uid FROM account_kinds WHERE kind='test'")
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	ids := map[string]bool{}
	for rows.Next() {
		var id string
		if err = rows.Scan(&id); err != nil {
			return nil, err
		}
		ids[id] = true
	}
	return ids, rows.Err()
}

// This flag controls visibility in the web dashboard only. Sign-up, game
// clients, playtest pools and the Stripe sandbox have no access to it.
func (s *server) adminAccountKind(w http.ResponseWriter, r *http.Request) {
	if r.Header.Get("Origin") == "" || r.Header.Get("Origin") != s.cfg.Origin {
		problem(w, 403, "Use the PromptKnight dashboard.")
		return
	}
	if s.limit(w, "admin-kind/"+s.cfg.AdminUser, 30, 60) {
		return
	}
	var q struct{ Username, Kind string }
	if !parse(w, r, &q, 512) {
		return
	}
	q.Username = strings.TrimSpace(q.Username)
	if !usernamePattern.MatchString(q.Username) || (q.Kind != "test" && q.Kind != "player") {
		bad(w, "Enter an exact username and choose an account type.")
		return
	}
	var uid string
	err := s.db.QueryRowContext(r.Context(), "SELECT id FROM users WHERE username=?", q.Username).Scan(&uid)
	if err == sql.ErrNoRows {
		problem(w, 404, "No account has that username.")
		return
	}
	if err != nil {
		internal(w, err)
		return
	}
	if uid == s.cfg.AdminUser {
		bad(w, "The administrator must remain a player.")
		return
	}
	_, err = s.db.ExecContext(r.Context(), `INSERT INTO account_kinds(uid,kind,source,changed) VALUES(?,?,'admin',?)
 ON CONFLICT(uid) DO UPDATE SET kind=excluded.kind,source='admin',changed=excluded.changed`, uid, q.Kind, s.sec())
	if err != nil {
		internal(w, err)
		return
	}
	ok(w, obj{"kind": q.Kind})
}
