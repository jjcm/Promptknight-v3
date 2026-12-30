package main

import (
	"encoding/json"
	"net/http"
	"net/http/httptest"
	"os"
	"strconv"
	"testing"
	"time"
)

// A real relay, synthetic profiles and an isolated sqlite database for the
// Unreal harness. The listener and disposable tokens exist only in tests.
func TestLocalRehearsal(t *testing.T) {
	arg := os.Getenv("PK_LOCAL_PLAYTEST")
	if arg == "" {
		t.Skip("Run ops/playtest.py with --loopback")
	}
	n, err := strconv.Atoi(arg)
	if err != nil || n < 1 || n > fullField {
		t.Fatal("invalid player count")
	}
	a := testServer(t)
	a.now = time.Now
	var users []obj
	for i := 0; i < n; i++ {
		p, token := a.account("pkqa_" + id(5))
		// Different career and per-skin totals reveal a mistaken account
		// substitution in the party carousel, even on the very first run.
		for index, skin := range []string{"sol", "sol", "kiko", "sumi", "sumi", "sumi"} {
			if !stock[skin] {
				t.Fatal("missing stock fixture", skin)
			}
			if _, err = a.db.Exec("INSERT INTO rounds VALUES(?,?,?,?,?,?,?)", id(16), p.ID, "solo", 1, index+1, a.sec()-int64(90+index), skin); err != nil {
				t.Fatal(err)
			}
		}
		users = append(users, obj{"id": p.ID, "username": p.Name, "email": p.Name + "@example.test", "token": token})
	}
	srv := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		// The development libwebsockets client sends the host without
		// the ephemeral port. Canonicalize just this loopback origin.
		if r.URL.Path == "/v1/relay" && r.Header.Get("Origin") == "http://127.0.0.1" {
			r.Header.Set("Origin", "http://"+r.Host)
		}
		a.h.ServeHTTP(w, r)
	}))
	defer srv.Close()
	f, err := os.OpenFile("local.ready", os.O_CREATE|os.O_WRONLY|os.O_EXCL, 0600)
	if err != nil {
		t.Fatal(err)
	}
	err = json.NewEncoder(f).Encode(obj{"url": srv.URL, "users": users})
	if e := f.Close(); err != nil || e != nil {
		t.Fatal("could not export fixtures")
	}
	if err = os.Rename("local.ready", "session.json"); err != nil {
		t.Fatal(err)
	}
	done := make(chan struct{})
	go func() {
		var b [1]byte
		_, _ = os.Stdin.Read(b[:])
		close(done)
	}()
	clock := time.NewTicker(time.Second)
	defer clock.Stop()
	exit := time.NewTimer(10 * time.Minute)
	defer exit.Stop()
	for {
		select {
		case <-done:
			if os.Getenv("PK_CHECK_WEAPONS") == "1" {
				var users, bots, versions, slots, tags, ai, damage, score int
				err = a.db.QueryRow(`SELECT count(*),coalesce(sum(bots),0),count(DISTINCT build),coalesce(sum(r.eliminations),0)
                 FROM weapon_samples s JOIN rounds r USING(match,uid) WHERE r.mode='party'`).Scan(&users, &bots, &versions, &score)
				if err != nil {
					t.Fatal(err)
				}
				err = a.db.QueryRow(`SELECT count(DISTINCT slot) FILTER(WHERE NOT bot),coalesce(sum(elims) FILTER(WHERE NOT bot),0),
                    coalesce(sum(shots) FILTER(WHERE bot),0),coalesce(sum(damage) FILTER(WHERE NOT bot),0) FROM weapon_usage`).Scan(&slots, &tags, &ai, &damage)
				if err != nil {
					t.Fatal(err)
				}
				println("Authority samples, bots, versions, slots, elims, bot shots, damage, credited:", users, bots, versions, slots, tags, ai, damage, score)
				if users != n || bots != fullField-n || versions != 1 || slots < 60 || tags != score || tags < 60 || damage < 1000 {
					t.Fatal("incorrect balance sample")
				}
			}
			return
		case <-exit.C:
			t.Fatal("local rehearsal expired")
		case <-clock.C:
			a.lobby.tick()
		}
	}
}
