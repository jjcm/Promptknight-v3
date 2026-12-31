// PromptKnight's companion server. Game simulation stays on a player host.
// This process owns identities, queues, score records, relay rooms and delivery.
package main

import (
	"context"
	"crypto/rand"
	"crypto/sha256"
	"crypto/subtle"
	"database/sql"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"log"
	"net"
	"net/http"
	"net/url"
	"os"
	"os/signal"
	"path/filepath"
	"strconv"
	"strings"
	"sync"
	"syscall"
	"time"

	_ "modernc.org/sqlite"
)

type obj = map[string]any
type config struct {
	Origin, Assets, StoreKey, FreeKey, RapidKey, State, Web, Stripe, Signing, PriceID, TestUser, LabUser string
	AdminUser                                                                                            string
	Live                                                                                                 bool
	Price, DefaultSeconds, RapidSeconds                                                                  int
}
type server struct {
	pay       payments
	cfg       config
	db        *sql.DB
	client    *http.Client
	authSlots chan struct{}
	imgSlots  chan struct{}
	gate      sync.Mutex
	media     sync.Mutex
	limits    map[string]counter
	lobby     *lobby
	now       func() time.Time
}
type counter struct {
	n       int
	expires int64
}

func id(n int) string {
	b := make([]byte, n)
	if _, err := rand.Read(b); err != nil {
		panic(err)
	}
	return hex.EncodeToString(b)
}
func digest(b []byte) string { h := sha256.Sum256(b); return hex.EncodeToString(h[:]) }
func hash(s string) string   { return digest([]byte(s)) }
func equal(s, t string) bool { return s != "" && subtle.ConstantTimeCompare([]byte(s), []byte(t)) == 1 }
func validID(s string, n int) bool {
	if len(s) != n {
		return false
	}
	_, e := hex.DecodeString(s)
	return e == nil && s == strings.ToLower(s)
}
func (s *server) sec() int64 { return s.now().Unix() }
func reply(w http.ResponseWriter, status int, value any) {
	w.Header().Set("Content-Type", "application/json")
	w.WriteHeader(status)
	_ = json.NewEncoder(w).Encode(value)
}
func ok(w http.ResponseWriter, v any) { reply(w, 200, v) }
func problem(w http.ResponseWriter, status int, message string) {
	reply(w, status, obj{"error": message})
}
func bad(w http.ResponseWriter, message string) { problem(w, 400, message) }
func internal(w http.ResponseWriter, err error) {
	log.Printf("service error %T", err)
	problem(w, 500, "Couldn’t finish that. Please try again.")
}
func parse(w http.ResponseWriter, r *http.Request, x any, limit int64) bool {
	if !strings.EqualFold(strings.TrimSpace(strings.SplitN(r.Header.Get("Content-Type"), ";", 2)[0]), "application/json") {
		problem(w, 415, "Send JSON.")
		return false
	}
	dec := json.NewDecoder(http.MaxBytesReader(w, r.Body, limit))
	dec.DisallowUnknownFields()
	if dec.Decode(x) != nil || dec.Decode(new(any)) != io.EOF {
		bad(w, "Check the fields and try again.")
		return false
	}
	return true
}
func addr(r *http.Request) string {
	host, _, _ := net.SplitHostPort(r.RemoteAddr)
	// Only the local reverse proxy can reach the listener. It overwrites this header.
	if ip := net.ParseIP(host); ip != nil && ip.IsLoopback() {
		if original := net.ParseIP(r.Header.Get("X-PK-IP")); original != nil {
			host = original.String()
		}
	}
	return host
}
func (s *server) allowed(key string, max int, window int64) bool {
	now := s.sec()
	s.gate.Lock()
	defer s.gate.Unlock()
	if len(s.limits) > 4000 {
		for k, c := range s.limits {
			if c.expires <= now {
				delete(s.limits, k)
			}
		}
	}
	a := s.limits[key]
	if a.expires <= now {
		if len(s.limits) > 20000 {
			return false
		}
		a = counter{0, now + window}
	}
	a.n++
	s.limits[key] = a
	return a.n <= max
}
func (s *server) limit(w http.ResponseWriter, key string, max int, window int64) bool {
	if s.allowed(key, max, window) {
		return false
	}
	problem(w, 429, "Please wait a little before trying again.")
	return true
}
func (s *server) headers(next http.Handler) http.Handler {
	return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("X-Content-Type-Options", "nosniff")
		w.Header().Set("Referrer-Policy", "no-referrer")
		w.Header().Set("X-Frame-Options", "DENY")
		w.Header().Set("Permissions-Policy", "camera=(), microphone=(), geolocation=()")
		w.Header().Set("Content-Security-Policy", "default-src 'self'; script-src 'self'; style-src 'self'; img-src 'self' blob: data:; base-uri 'none'; frame-ancestors 'none'; form-action 'self'; object-src 'none'")
		if strings.HasPrefix(r.URL.Path, "/v1/") || strings.HasPrefix(r.URL.Path, "/admin") {
			w.Header().Set("Cache-Control", "no-store")
		}
		if origin := r.Header.Get("Origin"); origin != "" && origin != s.cfg.Origin && r.Method != "GET" && r.Method != "HEAD" {
			problem(w, 403, "Please open this page from PromptKnight.")
			return
		}
		if s.limit(w, "ip/"+addr(r), 1800, 60) {
			return
		}
		next.ServeHTTP(w, r)
	})
}
func configFromEnv() config {
	get := os.Getenv
	cfg := config{Origin: get("PK_ORIGIN"), Assets: get("PK_STORE_URL"), StoreKey: get("PK_STORE_KEY"), FreeKey: get("PK_FREE_KEY"), RapidKey: get("PK_RAPID_KEY"), State: get("PK_STATE"), Web: get("PK_SITE"), Stripe: get("PK_STRIPE"), Signing: get("PK_WEBHOOK"), PriceID: get("PK_PRICE_ID")}
	cfg.TestUser = get("PK_TEST_USER")
	cfg.LabUser = get("PK_MOTION_LAB_ACCOUNT")
	cfg.AdminUser = get("PK_ADMIN_ACCOUNT")
	cfg.Live = get("PK_ENABLE_LIVE") == "yes"
	cfg.Price, _ = strconv.Atoi(get("PK_PRICE_CENTS"))
	cfg.DefaultSeconds, _ = strconv.Atoi(get("PK_FREE_SECONDS"))
	cfg.RapidSeconds, _ = strconv.Atoi(get("PK_RAPID_SECONDS"))
	if cfg.State == "" {
		cfg.State = "data"
	}
	if cfg.Web == "" {
		cfg.Web = "site"
	}
	return cfg
}
func newServer(cfg config) (*server, error) {
	if cfg.DefaultSeconds < 60 {
		cfg.DefaultSeconds = 2400
	}
	if cfg.RapidSeconds < 60 {
		cfg.RapidSeconds = 540
	}
	if err := os.MkdirAll(cfg.State, 0700); err != nil {
		return nil, err
	}
	path, err := filepath.Abs(filepath.Join(cfg.State, "game.sqlite"))
	if err != nil {
		return nil, err
	}
	db, err := sql.Open("sqlite", "file:"+path+"?_pragma=busy_timeout(5000)&_pragma=foreign_keys(1)&_pragma=journal_mode(WAL)&_pragma=synchronous(NORMAL)")
	if err != nil {
		return nil, err
	}
	db.SetMaxOpenConns(1)
	if _, err = db.Exec(schema); err != nil {
		db.Close()
		return nil, err
	}
	s := &server{db: db, cfg: cfg, now: time.Now, limits: make(map[string]counter), authSlots: make(chan struct{}, 2), imgSlots: make(chan struct{}, 1),
		client: &http.Client{Timeout: 25 * time.Minute, CheckRedirect: func(*http.Request, []*http.Request) error { return http.ErrUseLastResponse }}}
	s.lobby = newLobby(s)
	if cfg.Stripe != "" {
		s.pay = stripeGateway(cfg)
	}
	return s, nil
}
func (s *server) routes() http.Handler {
	m := http.NewServeMux()
	m.HandleFunc("GET /v1/health", func(w http.ResponseWriter, r *http.Request) {
		if e := s.db.Ping(); e != nil {
			internal(w, e)
			return
		}
		ok(w, obj{"ok": true, "protocol": 1})
	})
	s.accounts(m)
	m.HandleFunc("GET /v1/leaderboard", s.leaderboard)
	m.HandleFunc("GET /v1/leaderboard/skins", s.leaderboard)
	m.HandleFunc("GET /v1/players/{username}", s.publicPlayer)
	m.HandleFunc("GET /v1/showcase/{portrait}", s.showcasePortrait)
	s.adminRoutes(m)
	s.social(m)
	s.studio(m)
	s.deliver(m)
	s.payment(m)
	m.HandleFunc("GET /v1/", func(w http.ResponseWriter, r *http.Request) { problem(w, 404, "Unknown request.") })
	m.HandleFunc("GET /rigging", func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Cache-Control", "no-cache")
		http.ServeFile(w, r, filepath.Join(s.cfg.Web, "rigging.html"))
	})
	m.HandleFunc("GET /", func(w http.ResponseWriter, r *http.Request) {
		p := r.URL.Path
		profile := strings.HasPrefix(p, "/players/") && usernamePattern.MatchString(strings.TrimPrefix(p, "/players/"))
		if profile || p == "/" || p == "/link" || p == "/studio" || p == "/stats" || p == "/leaderboard" || p == "/login" || p == "/signup" || p == "/checkout" {
			w.Header().Set("Cache-Control", "no-cache")
			http.ServeFile(w, r, filepath.Join(s.cfg.Web, "index.html"))
			return
		}
		if !strings.HasPrefix(p, "/assets/") && p != "/app.js" && p != "/style.css" && p != "/robots.txt" {
			http.NotFound(w, r)
			return
		}
		if strings.HasSuffix(p, "/") || strings.Contains(p, "..") {
			http.NotFound(w, r)
			return
		}
		w.Header().Set("Cache-Control", "public, max-age=300")
		http.ServeFile(w, r, filepath.Join(s.cfg.Web, p))
	})
	return s.headers(m)
}
func main() {
	cfg := configFromEnv()
	origin, e := url.Parse(cfg.Origin)
	if e != nil || origin.Scheme != "https" || origin.Host == "" || origin.Path != "" || !strings.HasPrefix(cfg.Assets, "https://") || len(cfg.StoreKey) < 32 || len(cfg.FreeKey) < 32 || len(cfg.RapidKey) < 32 || cfg.FreeKey == cfg.RapidKey {
		log.Fatal("Set HTTPS origins and distinct worker and storage credentials")
	}
	s, e := newServer(cfg)
	if e != nil {
		log.Fatal(e)
	}
	defer s.db.Close()
	ctx, cancel := signal.NotifyContext(context.Background(), syscall.SIGINT, syscall.SIGTERM)
	defer cancel()
	go s.reconcileLoop(ctx)
	go s.mediaLoop(ctx)
	go func() {
		t := time.NewTicker(time.Second)
		defer t.Stop()
		for i := 0; ; i++ {
			select {
			case <-ctx.Done():
				return
			case <-t.C:
				s.lobby.tick()
				if i%30 == 0 {
					s.cleanup()
				}
			}
		}
	}()
	h := &http.Server{Addr: "127.0.0.1:17490", Handler: s.routes(), ReadHeaderTimeout: 5 * time.Second, ReadTimeout: 90 * time.Second, IdleTimeout: 90 * time.Second, MaxHeaderBytes: 16384}
	go func() {
		<-ctx.Done()
		c, done := context.WithTimeout(context.Background(), 15*time.Second)
		defer done()
		_ = h.Shutdown(c)
	}()
	fmt.Println("PromptKnight listening", h.Addr)
	if e := h.ListenAndServe(); e != nil && !errors.Is(e, http.ErrServerClosed) {
		log.Fatal(e)
	}
}
