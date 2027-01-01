package main

import (
	"bytes"
	"compress/zlib"
	"encoding/binary"
	"encoding/json"
	"io"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"sync/atomic"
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
		if root := os.Getenv("PK_CHECK_TRIAL"); root != "" {
			if n != 1 {
				t.Fatal("trial exercise needs one client")
			}
			a.offerPrivateTrial(root, token)
		}
		users = append(users, obj{"id": p.ID, "username": p.Name, "email": p.Name + "@example.test", "token": token})
	}
	// Exercise the real client, including the cache between the two fetches.
	// Only synthetic loopback accounts and the disposable private trial use this.
	interruptSkin := os.Getenv("PK_INTERRUPT_SKIN") == "1"
	var bundles, portraits atomic.Int32
	var unavailableUntil atomic.Int64
	interrupt := os.Getenv("PK_INTERRUPT_RELAY") == "1"
	outage := 1300 * time.Millisecond
	if raw := os.Getenv("PK_RELAY_OUTAGE_MS"); raw != "" {
		ms, err := strconv.Atoi(raw)
		if err != nil || ms < 1 || ms > 15000 || !interrupt {
			t.Fatal("invalid loopback relay outage")
		}
		outage = time.Duration(ms) * time.Millisecond
	}
	nextSeat := 0
	nextDrop := time.Time{}
	srv := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if r.URL.Path == "/v1/relay" && time.Now().UnixMilli() < unavailableUntil.Load() {
			w.WriteHeader(http.StatusServiceUnavailable)
			return
		}
		if interruptSkin && r.Method == "GET" && strings.HasPrefix(r.URL.Path, "/v1/skins/") {
			switch filepath.Base(r.URL.Path) {
			case "skin":
				if bundles.Add(1) == 1 {
					w.WriteHeader(http.StatusServiceUnavailable)
					return
				}
				if r.Header.Get("Cache-Control") != "no-cache" {
					t.Error("bundle retry did not request revalidation")
				}
			case "portrait":
				if portraits.Add(1) == 1 {
					rec := httptest.NewRecorder()
					a.h.ServeHTTP(rec, r)
					buf := rec.Body.Bytes()
					if rec.Code != 200 || len(buf) < 16 {
						t.Error("expected a valid portrait before fault injection")
						w.WriteHeader(http.StatusBadGateway)
						return
					}
					w.Header().Set("X-Checksum-SHA256", rec.Header().Get("X-Checksum-SHA256"))
					buf[len(buf)-1] ^= 1
					_, _ = w.Write(buf)
					return
				}
			}
		}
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
			if interruptSkin && (bundles.Load() != 2 || portraits.Load() != 2) {
				t.Fatalf("expected one recovery per file, got %d bundle and %d portrait requests", bundles.Load(), portraits.Load())
			}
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
		case now := <-clock.C:
			a.lobby.tick()
			if interrupt && nextSeat < 2 {
				a.lobby.Lock()
				for _, m := range a.lobby.matches {
					if m.closed != 0 || !m.ready || len(m.peers) != len(m.seats) || len(m.peers) < 2 {
						continue
					}
					if nextDrop.IsZero() {
						// Keep the short regression on the countdown. Longer outages
						// begin after all four drop markers have been exchanged.
						delay := 9 * time.Second
						if outage > 1300*time.Millisecond {
							delay = 21 * time.Second
						}
						nextDrop = now.Add(delay)
					}
					if !now.Before(nextDrop) {
						// Reject new handshakes, leaving the other players connected.
						// Start at cancellation even if a busy runner delayed this tick.
						start := time.Now()
						unavailableUntil.Store(start.Add(outage).UnixMilli())
						m.peers[nextSeat].cancel()
						println("Local relay interruption, seat", nextSeat, "unavailable ms", outage.Milliseconds())
						nextSeat++
						nextDrop = start.Add(max(6*time.Second, outage+3*time.Second))
						break
					}
				}
				a.lobby.Unlock()
			}
		}
	}
}

// Use the packaged octopus as a synthetic user creation. Only replace the
// leading actor ID, then pass it through the real upload and completion APIs.
func (a *testAPI) offerPrivateTrial(content, token string) {
	a.Helper()
	data, err := os.ReadFile(filepath.Join(content, "Wardrobe", "sumi.pns"))
	if err != nil || len(data) < 8 || string(data[:4]) != "PNS5" {
		a.Fatal("missing stock octopus")
	}
	art, err := os.ReadFile(filepath.Join(content, "Ink", "sumi.png"))
	if err != nil {
		a.Fatal(err)
	}
	reader, err := zlib.NewReader(bytes.NewReader(data[8:]))
	if err != nil {
		a.Fatal(err)
	}
	raw, err := io.ReadAll(io.LimitReader(reader, 80<<20))
	if err != nil || reader.Close() != nil || len(raw) < 8 || len(raw) != int(binary.LittleEndian.Uint32(data[4:])) || binary.LittleEndian.Uint32(raw) != 4 || string(raw[4:8]) != "sumi" {
		a.Fatal("invalid octopus package")
	}
	key := a.call(200, token, "skins", obj{"request": id(16), "prompt": "An orange octopus"})["id"].(string)
	wk := a.cfg.FreeKey
	job := a.call(200, wk, "worker/claim", obj{})["job"].(obj)
	if job["id"] != key {
		a.Fatal("unexpected worker claim")
	}
	lease := job["lease"].(string)
	var pkg bytes.Buffer
	pkg.Write(data[:4])
	pkg.Write(binary.LittleEndian.AppendUint32(nil, uint32(len(raw)-4+len(key))))
	w := zlib.NewWriter(&pkg)
	w.Write(binary.LittleEndian.AppendUint32(nil, uint32(len(key))))
	w.Write([]byte(key))
	w.Write(raw[8:])
	if err := w.Close(); err != nil {
		a.Fatal(err)
	}
	a.uploadFile(200, wk, key, lease, "portrait", art)
	a.uploadFile(200, wk, key, lease, "skin", pkg.Bytes())
	a.call(200, wk, "worker/tick", obj{"id": key, "lease": lease, "state": "ready", "title": "Sumi", "grade": "imperfect", "affectedAnimations": []string{"swing"}})
}
