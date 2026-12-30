package main

import (
	"crypto/subtle"
	"database/sql"
	"errors"
	"golang.org/x/crypto/argon2"
	"net/http"
	"net/mail"
	"regexp"
	"strings"
	"time"
	"unicode/utf8"
)

const cookieName = "__Host-promptknight"

var usernamePattern = regexp.MustCompile(`^[A-Za-z0-9_]{3,18}$`)

type player struct {
	ID   string `json:"id"`
	Name string `json:"username"`
}
type handler func(http.ResponseWriter, *http.Request, player)

func sessionKey(r *http.Request) string {
	if a := r.Header.Get("Authorization"); strings.HasPrefix(a, "Bearer ") {
		return strings.TrimPrefix(a, "Bearer ")
	}
	if c, e := r.Cookie(cookieName); e == nil {
		return c.Value
	}
	return ""
}
func (s *server) session(r *http.Request) (p player) {
	key := sessionKey(r)
	if !validID(key, 64) {
		return
	}
	_ = s.db.QueryRow("SELECT u.id,u.username FROM users u JOIN sessions t ON t.uid=u.id WHERE t.hash=? AND t.expires>?", hash(key), s.sec()).Scan(&p.ID, &p.Name)
	return
}
func (s *server) signed(f handler) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		p := s.session(r)
		if p.ID == "" {
			problem(w, 401, "Log in to continue.")
			return
		}
		f(w, r, p)
	}
}
func (s *server) issue(p player, kind string) (string, error) {
	token := id(32)
	_, err := s.db.Exec("INSERT INTO sessions(hash,uid,expires,kind) VALUES(?,?,?,?)", hash(token), p.ID, s.sec()+30*86400, kind)
	return token, err
}
func writeCookie(w http.ResponseWriter, key string) {
	age := 30 * 86400
	if key == "" {
		age = -1
	}
	http.SetCookie(w, &http.Cookie{Name: cookieName, Value: key, Secure: true, Path: "/", HttpOnly: true, MaxAge: age, SameSite: http.SameSiteLaxMode})
}
func validEmail(email string) bool {
	if len(email) > 254 {
		return false
	}
	a, e := mail.ParseAddress(email)
	return e == nil && a.Address == email && strings.Contains(strings.SplitN(email, "@", 2)[1], ".")
}
func passwordKey(pass string, salt []byte) []byte {
	return argon2.IDKey([]byte(pass), salt, 3, 32*1024, 1, 32)
}
func (s *server) authenticate(create bool) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		var q struct{ Username, Email, Password string }
		if !parse(w, r, &q, 2048) {
			return
		}
		q.Username = strings.TrimSpace(q.Username)
		q.Email = strings.ToLower(strings.TrimSpace(q.Email))
		ip := addr(r)
		if s.limit(w, "auth/"+ip, 30, 300) || s.limit(w, "login/"+strings.ToLower(q.Username), 12, 300) {
			return
		}
		if create && s.limit(w, "signup/"+ip, 12, 3600) {
			return
		}
		if !usernamePattern.MatchString(q.Username) {
			bad(w, "Use 3–18 letters, numbers or underscores for your username.")
			return
		}
		if utf8.RuneCountInString(q.Password) < 6 || len(q.Password) > 256 {
			bad(w, "Use at least 6 characters for your password, up to 256 bytes.")
			return
		}
		if create && !validEmail(q.Email) {
			bad(w, "Enter a valid email address.")
			return
		}
		select {
		case s.authSlots <- struct{}{}:
			defer func() { <-s.authSlots }()
		case <-r.Context().Done():
			return
		case <-time.After(2 * time.Second):
			w.Header().Set("Retry-After", "3")
			problem(w, 503, "Sign-in is busy. Try again in a few seconds.")
			return
		}
		var p player
		if create {
			p = player{id(16), q.Username}
			salt := []byte(id(16))
			raw := passwordKey(q.Password, salt)
			res, e := s.db.Exec("INSERT INTO users(id,username,email,password,salt,created) VALUES(?,?,?,?,?,?) ON CONFLICT DO NOTHING", p.ID, p.Name, q.Email, raw, salt, s.sec())
			if e != nil {
				internal(w, e)
				return
			}
			if n, _ := res.RowsAffected(); n != 1 {
				problem(w, 409, "That username or email is already in use.")
				return
			}
		} else {
			salt, stored := make([]byte, 32), make([]byte, 32)
			e := s.db.QueryRow("SELECT id,username,salt,password FROM users WHERE username=?", q.Username).Scan(&p.ID, &p.Name, &salt, &stored)
			if e != nil && !errors.Is(e, sql.ErrNoRows) {
				internal(w, e)
				return
			}
			if subtle.ConstantTimeCompare(passwordKey(q.Password, salt), stored) != 1 || p.ID == "" {
				problem(w, 401, "Incorrect username or password.")
				return
			}
		}
		token, e := s.issue(p, "web")
		if e != nil {
			internal(w, e)
			return
		}
		writeCookie(w, token)
		if s.isAdmin(p) {
			ok(w, obj{"id": p.ID, "username": p.Name, "admin": true})
			return
		}
		ok(w, p)
	}
}

// Keep capabilities private to the authenticated game profile. Public player
// records used in parties and match rosters intentionally have no such field.
func (s *server) gameProfile(p player) obj {
	return obj{"id": p.ID, "username": p.Name, "motionLab": p.ID != "" && p.ID == s.cfg.LabUser}
}

func (s *server) accounts(m *http.ServeMux) {
	m.HandleFunc("POST /v1/register", s.authenticate(true))
	m.HandleFunc("POST /v1/login", s.authenticate(false))
	m.HandleFunc("GET /v1/me", s.signed(func(w http.ResponseWriter, r *http.Request, p player) {
		profile := s.gameProfile(p)
		if s.isAdmin(p) && s.webSession(r, p.ID) {
			profile["admin"] = true
		}
		ok(w, profile)
	}))
	m.HandleFunc("POST /v1/logout", func(w http.ResponseWriter, r *http.Request) {
		_, _ = s.db.Exec("DELETE FROM sessions WHERE hash=?", hash(sessionKey(r)))
		writeCookie(w, "")
		ok(w, obj{"ok": true})
	})
	m.HandleFunc("POST /v1/link/start", func(w http.ResponseWriter, r *http.Request) {
		if s.limit(w, "link/"+addr(r), 40, 600) {
			return
		}
		code, secret := id(5), id(32)
		_, e := s.db.Exec("INSERT INTO pairing(code,secret,expires) VALUES(?,?,?)", code, hash(secret), s.sec()+300)
		if e != nil {
			internal(w, e)
			return
		}
		ok(w, obj{"code": code, "secret": secret, "seconds": 300})
	})
	m.HandleFunc("POST /v1/link/allow", s.signed(func(w http.ResponseWriter, r *http.Request, p player) {
		var q struct{ Code string }
		if !parse(w, r, &q, 512) || s.limit(w, "allow/"+p.ID, 15, 300) {
			return
		}
		code := strings.ToLower(strings.ReplaceAll(strings.TrimSpace(q.Code), "-", ""))
		res, e := s.db.Exec("UPDATE pairing SET user=? WHERE code=? AND expires>? AND user IS NULL", p.ID, code, s.sec())
		if e != nil {
			internal(w, e)
			return
		}
		if n, _ := res.RowsAffected(); n != 1 {
			bad(w, "That link is no longer available. Start again in the game.")
			return
		}
		ok(w, obj{"ok": true})
	}))
	m.HandleFunc("POST /v1/link/poll", func(w http.ResponseWriter, r *http.Request) {
		var q struct{ Secret string }
		if !parse(w, r, &q, 512) {
			return
		}
		var p player
		e := s.db.QueryRow("DELETE FROM pairing WHERE secret=? AND user IS NOT NULL AND expires>? RETURNING user", hash(q.Secret), s.sec()).Scan(&p.ID)
		if errors.Is(e, sql.ErrNoRows) {
			var t int64
			if s.db.QueryRow("SELECT expires FROM pairing WHERE secret=?", hash(q.Secret)).Scan(&t) != nil || t <= s.sec() {
				problem(w, 410, "Link expired.")
				return
			}
			ok(w, obj{"waiting": true})
			return
		}
		if e != nil {
			internal(w, e)
			return
		}
		e = s.db.QueryRow("SELECT username FROM users WHERE id=?", p.ID).Scan(&p.Name)
		if e != nil {
			internal(w, e)
			return
		}
		token, e := s.issue(p, "game")
		if e != nil {
			internal(w, e)
			return
		}
		ok(w, obj{"token": token, "user": s.gameProfile(p), "expires": s.now().Add(30 * 24 * time.Hour).Unix()})
	})
	m.HandleFunc("GET /v1/stats", s.signed(s.stats))
	m.HandleFunc("POST /v1/game/signout", s.signed(func(w http.ResponseWriter, r *http.Request, p player) {
		_, e := s.db.Exec("DELETE FROM sessions WHERE uid=? AND kind='game'", p.ID)
		if e != nil {
			internal(w, e)
			return
		}
		ok(w, obj{"ok": true})
	}))
}
func (s *server) stats(w http.ResponseWriter, _ *http.Request, p player) {
	var matches, wins, kills, best, owned int
	var averagePlace float64
	e := s.db.QueryRow("SELECT count(*),COALESCE(sum(rank=1),0),COALESCE(sum(eliminations),0),COALESCE(min(rank),0),COALESCE(avg(rank),0),count(DISTINCT CASE WHEN rank=1 THEN skin END) FROM rounds WHERE uid=?", p.ID).Scan(&matches, &wins, &kills, &best, &averagePlace, &owned)
	if e != nil {
		internal(w, e)
		return
	}
	rows, e := s.db.Query("SELECT mode,rank,eliminations,played,skin FROM rounds WHERE uid=? ORDER BY played DESC LIMIT 12", p.ID)
	if e != nil {
		internal(w, e)
		return
	}
	defer rows.Close()
	records := []obj{}
	for rows.Next() {
		var mode, skin string
		var rank, k int
		var t int64
		if e = rows.Scan(&mode, &rank, &k, &t, &skin); e != nil {
			internal(w, e)
			return
		}
		records = append(records, obj{"mode": mode, "skin": skin, "rank": rank, "eliminations": k, "at": t})
	}
	if e = rows.Err(); e != nil {
		internal(w, e)
		return
	}
	ok(w, obj{"player": p, "matches": matches, "wins": wins, "best": best, "averagePlace": averagePlace, "owned": owned, "eliminations": kills, "history": records})
}
