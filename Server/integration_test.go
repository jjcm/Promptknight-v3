package main

import (
	"bytes"
	"compress/zlib"
	"context"
	"crypto/rand"
	"encoding/base64"
	"encoding/binary"
	"encoding/json"
	"fmt"
	"image"
	"image/png"
	"io"
	"log"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"sync/atomic"
	"testing"
	"time"

	"github.com/coder/websocket"
)

type testAPI struct {
	*testing.T
	*server
	h     http.Handler
	step  atomic.Int64
	files sync.Map
}

func testServer(t *testing.T) *testAPI {
	api := &testAPI{T: t}
	key := id(24)
	remote := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if r.Header.Get("Authorization") != "Bearer "+key {
			w.WriteHeader(404)
			return
		}
		if r.Method == "PUT" {
			data, err := io.ReadAll(r.Body)
			if err != nil || !strings.Contains(r.URL.Path, digest(data)) {
				w.WriteHeader(400)
				return
			}
			api.files.Store(r.URL.Path, data)
			w.WriteHeader(201)
			return
		}
		if r.Method == http.MethodDelete {
			api.files.Delete(r.URL.Path)
			w.WriteHeader(http.StatusNoContent)
			return
		}
		blob, found := api.files.Load(r.URL.Path)
		if !found {
			w.WriteHeader(404)
			return
		}
		http.ServeContent(w, r, "asset", time.Time{}, bytes.NewReader(blob.([]byte)))
	}))
	t.Cleanup(remote.Close)
	var err error
	api.server, err = newServer(config{Origin: "https://promptknight.fun", State: t.TempDir(), Web: "site", StoreKey: key, FreeKey: id(32), RapidKey: id(32), Assets: remote.URL, Price: rapidCents})
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { api.db.Close() })
	api.step.Store(1700000000)
	api.now = func() time.Time { return time.Unix(api.step.Load(), 0) }
	api.h = api.routes()
	return api
}

func (a *testAPI) roundtrip(method, path, token string, body []byte, headers map[string]string) *httptest.ResponseRecorder {
	r := httptest.NewRequest(method, path, bytes.NewReader(body))
	if token != "" {
		r.Header.Set("Authorization", "Bearer "+token)
	}
	if token == a.cfg.RapidKey {
		r.Header.Set("X-PK-Worker", "dedicated-rapid")
	}
	r.Header.Set("Content-Type", "application/json")
	for k, v := range headers {
		r.Header.Set(k, v)
	}
	rec := httptest.NewRecorder()
	a.h.ServeHTTP(rec, r)
	return rec
}
func encode(x any) []byte {
	b, err := json.Marshal(x)
	if err != nil {
		panic(err)
	}
	return b
}
func (a *testAPI) call(status int, token, path string, v any) obj {
	a.Helper()
	method := "POST"
	if v == nil {
		method = "GET"
	}
	res := a.roundtrip(method, "/v1/"+path, token, encode(v), nil)
	if res.Code != status {
		a.Fatalf("%s %s got %d want %d", method, path, res.Code, status)
	}
	data := obj{}
	if err := json.Unmarshal(res.Body.Bytes(), &data); err != nil {
		a.Fatal(err)
	}
	return data
}
func (a *testAPI) account(name string) (player, string) {
	a.Helper()
	p := player{id(16), name}
	_, err := a.db.Exec("INSERT INTO users VALUES(?,?,?,?,?,?)", p.ID, p.Name, p.Name+"@example.test", []byte(id(16)), []byte(id(16)), a.sec())
	if err != nil {
		a.Fatal(err)
	}
	k, err := a.issue(p, "game")
	if err != nil {
		a.Fatal(err)
	}
	return p, k
}

func TestSquadSignups(t *testing.T) {
	a := testServer(t)
	// Simultaneous guests should wait for bounded password hashing capacity.
	// Catch an immediate 503 when a group signs up from one household.
	for i := 0; i < 4; i++ {
		a.authSlotsTester(t, i)
	}
}

func (a *testAPI) authSlotsTester(t *testing.T, i int) {
	t.Helper()
	t.Run(fmt.Sprintf("member%d", i), func(t *testing.T) {
		t.Parallel()
		name := fmt.Sprintf("Friend%d", i)
		rec := a.roundtrip("POST", "/v1/register", "", encode(obj{"username": name, "password": id(14), "email": name + "@example.test"}), nil)
		if rec.Code != 200 {
			t.Fatalf("registration failed: HTTP %d", rec.Code)
		}
	})
}

func TestPasswordLength(t *testing.T) {
	a := testServer(t)
	for _, tc := range []struct{ name, short, valid string }{
		{"SixLetters", "abcde", "abcdef"},
		{"SixRunes", "aβ🐢三é", "aβ🐢三éø"},
		{"ExistingLength", "apple", "a longer existing passphrase"},
	} {
		fields := obj{"username": tc.name, "email": tc.name + "@example.test", "password": tc.short}
		a.call(400, "", "register", fields)
		fields["password"] = tc.valid
		a.call(200, "", "register", fields)
		a.call(200, "", "login", obj{"username": tc.name, "password": tc.valid})
		a.call(401, "", "login", obj{"username": tc.name, "password": tc.valid + "!"})
	}
	a.call(400, "", "register", obj{"username": "TooLong", "email": "tooLong@example.test", "password": strings.Repeat("🐢", 65)})
}

func TestAccountLink(t *testing.T) {
	a := testServer(t)
	a.call(401, "", "me", nil)
	fields := obj{"username": "Bramble", "email": "bramble@example.test", "password": "winter frost pepper"}
	res := a.roundtrip("POST", "/v1/register", "", encode(fields), map[string]string{"Origin": "https://example.test"})
	if res.Code != 403 {
		t.Fatal("Origin bypass")
	}
	res = a.roundtrip("POST", "/v1/register", "", encode(fields), nil)
	if res.Code != 200 {
		t.Fatalf("registration %d", res.Code)
	}
	c := res.Result().Cookies()[0]
	if !c.HttpOnly || !c.Secure || c.SameSite != http.SameSiteLaxMode || c.Name != cookieName {
		t.Fatal("Cookie flags")
	}
	token := c.Value
	profile := a.call(200, token, "me", nil)
	id := profile["id"]
	if profile["motionLab"] != false {
		t.Fatal("lab enabled without an account grant")
	}
	a.cfg.LabUser = profile["username"].(string)
	if a.call(200, token, "me", nil)["motionLab"] != false {
		t.Fatal("alias accepted as a grant")
	}
	a.cfg.LabUser = id.(string)
	if a.call(200, token, "me", nil)["motionLab"] != true {
		t.Fatal("missing lab on approved profile")
	}
	fields["email"] = "different@example.test"
	fields["username"] = "BrAMblE"
	a.call(409, "", "register", fields)
	fields["email"] = "BRAMBLE@example.test"
	fields["username"] = "Raven"
	a.call(409, "", "register", fields)
	fields["username"] = "BRAMBLE"
	if a.call(200, "", "login", fields)["id"] != id {
		t.Fatal("wrong account")
	}
	fields["password"] = "another winter frost"
	a.call(401, "", "login", fields)
	link := a.call(200, "", "link/start", obj{})
	code := link["code"].(string)
	poll := obj{"secret": link["secret"]}
	if a.call(200, "", "link/poll", poll)["waiting"] != true {
		t.Fatal("premature link")
	}
	a.call(200, token, "link/allow", obj{"code": strings.ToUpper(code[:5] + "-" + code[5:])})
	a.call(400, token, "link/allow", obj{"code": code})
	linked := a.call(200, "", "link/poll", poll)
	if linked["user"].(map[string]any)["motionLab"] != true {
		t.Fatal("grant missing on initial link")
	}
	g := linked["token"].(string)
	a.cfg.LabUser = strings.Repeat("0", 32)
	if a.call(200, g, "me", nil)["motionLab"] != false {
		t.Fatal("cached old lab grant")
	}
	a.call(410, "", "link/poll", poll)
	if a.call(200, g, "me", nil)["id"] != id {
		t.Fatal("wrong player")
	}
	a.call(200, token, "game/signout", obj{})
	a.call(401, g, "me", nil)
	a.call(200, token, "me", nil)
	hold := a.call(200, "", "link/start", obj{})
	a.step.Add(301)
	a.call(400, token, "link/allow", obj{"code": hold["code"]})
	a.call(200, token, "logout", obj{})
	a.call(401, token, "me", nil)
}

func reference() []byte {
	var b bytes.Buffer
	if png.Encode(&b, image.NewRGBA(image.Rect(0, 0, 64, 64))) != nil {
		panic("png")
	}
	return b.Bytes()
}

func testBundle(key string) []byte {
	b := bytes.NewBufferString("PNS6")
	noise := make([]byte, 2048)
	rand.Read(noise)
	binary.Write(b, binary.LittleEndian, uint32(4+len(key)+len(noise)))
	z := zlib.NewWriter(b)
	binary.Write(z, binary.LittleEndian, uint32(len(key)))
	z.Write([]byte(key))
	z.Write(noise)
	z.Close()
	return b.Bytes()
}

func (a *testAPI) uploadFile(status int, worker, key, lease, kind string, b []byte) {
	a.Helper()
	res := a.roundtrip("PUT", "/v1/worker/store/"+key+"/"+kind, worker, b, map[string]string{"X-PK-Lease": lease})
	if res.Code != status {
		a.Fatalf("upload %s got %d want %d", kind, res.Code, status)
	}
}
func (a *testAPI) skinList(token string) []any {
	a.Helper()
	return a.call(200, token, "skins", nil)["skins"].([]any)
}

func TestQueueAndDelivery(t *testing.T) {
	a := testServer(t)
	p, first := a.account("Eclipse")
	b, second := a.account("Sunset")
	a.call(403, first, "worker/claim", obj{})
	a.call(400, first, "skins", obj{"request": id(16), "prompt": "Knight", "reference": "not a picture"})
	picture := append(reference(), []byte("PrivateMetadata")...)
	submission := obj{"request": id(16), "rig": "crawler", "reference": base64.StdEncoding.EncodeToString(picture)}
	k := a.call(200, first, "skins", submission)["id"].(string)
	if a.skinList(first)[0].(obj)["rig"] != "auto" {
		t.Fatal("legacy body choice must not override image-based detection")
	}
	if a.call(200, first, "skins", submission)["id"] != k {
		t.Fatal("duplicate request not stable")
	}
	a.call(409, first, "skins", obj{"request": id(16), "prompt": "second skin"})
	k2 := a.call(200, second, "skins", obj{"request": id(16), "prompt": "A fluffy terrier"})["id"]
	wk := a.cfg.FreeKey
	if job := a.call(200, a.cfg.RapidKey, "worker/claim", obj{})["job"]; job != nil {
		t.Fatal("wrong worker lane")
	}
	row := a.skinList(second)[0].(obj)
	if row["position"] != float64(2) || row["seconds"] != float64(4800) {
		t.Fatal("wrong queue position")
	}
	var found atomic.Int32
	var wg sync.WaitGroup
	var current obj
	for i := 0; i < 6; i++ {
		wg.Add(1)
		go func() {
			defer wg.Done()
			response := a.roundtrip("POST", "/v1/worker/claim", wk, []byte("{}"), nil)
			var result struct{ Job obj }
			if response.Code != 200 || json.Unmarshal(response.Body.Bytes(), &result) != nil {
				t.Error("concurrent claim failed")
				return
			}
			if result.Job != nil && found.Add(1) == 1 {
				current = result.Job
			}
		}()
	}
	wg.Wait()
	if found.Load() != 1 || current["id"] != k || current["rig"] != "auto" {
		t.Fatal("FIFO or atomic claim")
	}
	ref, err := base64.StdEncoding.DecodeString(current["reference"].(string))
	if err != nil || !bytes.HasPrefix(ref, []byte{255, 216}) || bytes.Contains(ref, []byte("PrivateMetadata")) {
		t.Fatal("unprocessed reference")
	}
	lease := current["lease"].(string)
	renew := obj{"id": k, "lease": lease}
	if a.call(200, wk, "worker/claim", renew)["job"].(obj)["lease"] != lease {
		t.Fatal("resume")
	}
	a.call(404, second, "skins/"+k+"/cancel", obj{})
	a.call(409, a.cfg.RapidKey, "worker/tick", obj{"id": k, "lease": lease, "state": "working"})
	a.call(200, wk, "worker/tick", obj{"id": k, "lease": lease, "state": "working", "seconds": 372, "progress": .7})
	a.step.Add(12)
	row = a.skinList(second)[0].(obj)
	if row["position"] != float64(2) || row["seconds"] != float64(2760) || row["online"] != true {
		t.Fatal("live estimate")
	}
	a.step.Add(180)
	a.cleanup()
	current = a.call(200, wk, "worker/claim", obj{})["job"].(obj)
	if current["id"] != k || current["lease"] == lease {
		t.Fatal("lease did not rotate")
	}
	a.uploadFile(409, wk, k, lease, "portrait", reference())
	lease = current["lease"].(string)
	finish := obj{"id": k, "lease": lease, "state": "ready", "title": "Firefly"}
	a.call(409, wk, "worker/tick", finish)
	a.uploadFile(400, wk, k, lease, "portrait", []byte("fake"))
	a.uploadFile(400, wk, k, lease, "skin", testBundle("p"+id(16)))
	data := testBundle(k)
	a.uploadFile(400, wk, k, lease, "skin", data[:len(data)-1])
	a.uploadFile(200, wk, k, lease, "portrait", reference())
	a.uploadFile(200, wk, k, lease, "skin", data)
	a.call(200, wk, "worker/tick", finish)
	a.call(200, wk, "worker/tick", finish)
	if a.skinList(first)[0].(obj)["hasReference"] != false {
		t.Fatal("reference retained")
	}
	if a.call(200, wk, "worker/claim", obj{})["job"].(obj)["id"] != k2 {
		t.Fatal("second claim")
	}
	path := "/v1/skins/" + k + "/skin"
	a.call(400, second, "party?game=1&wire=2", obj{"action": "queue", "skin": k})
	a.call(400, second, "party?game=1&wire=2", obj{"action": "queue", "skin": "p" + id(16)})
	a.call(400, second, "results", obj{"mode": "solo", "match": id(16), "scores": []obj{{"id": b.ID, "skin": k, "rank": 1}}})
	trial := a.call(200, first, "locker?draw=1", nil)
	if trial["assigned"].(obj)["id"] != k {
		t.Fatal("completed prompt did not get its first trial")
	}
	own := trial["locker"].([]any)
	if len(own) != 1 || own[0].(obj)["wins"] != float64(-1) {
		t.Fatal("trial inventory")
	}
	if a.roundtrip("GET", path, second, nil, nil).Code != 404 {
		t.Fatal("private download")
	}
	fetched := a.roundtrip("GET", path, first, nil, map[string]string{"Range": "bytes=2-4"})
	if fetched.Code != 206 || !bytes.Equal(fetched.Body.Bytes(), data[2:5]) || fetched.Header().Get("X-Checksum-SHA256") != digest(data) {
		t.Fatal("incorrect download")
	}
	score := obj{"id": p.ID, "skin": k, "rank": 4, "eliminations": 7}
	round := obj{"mode": "solo", "match": id(16), "scores": []obj{score}}
	a.call(400, second, "results", round)
	a.call(200, first, "results", round)
	score["rank"] = 1
	a.call(200, first, "results", round)
	stats := a.call(200, first, "stats", nil)
	if stats["wins"] != float64(0) || stats["eliminations"] != float64(7) || stats["matches"] != float64(1) || a.skinList(first)[0].(obj)["ownership"] != "blended" {
		t.Fatal("score replay")
	}
	if a.roundtrip("GET", path, second, nil, nil).Code != 200 {
		t.Fatal("Blender unavailable")
	}
	// Seed the particular Blender draw whose bytes we uploaded above.
	// TestDrawLifecycle also exercises the actual random pool.
	if _, err := a.db.Exec("INSERT INTO draws(uid,skin) VALUES(?,?)", b.ID, k); err != nil {
		t.Fatal(err)
	}
	pick := a.call(200, second, "blender", obj{})
	if pick["id"] != k || pick["prompt"] != nil || pick["reference"] != nil || pick["digest"] != digest(data) {
		t.Fatal("public draw")
	}
	a.call(200, second, "results", obj{"mode": "solo", "match": id(16), "scores": []obj{{"id": b.ID, "skin": k, "rank": 1}}})
	if a.call(200, second, "blender", obj{})["id"] == k {
		t.Fatal("draw repeated kept skin")
	}
	a.call(400, first, "results", obj{"mode": "solo", "match": id(16), "scores": []obj{{"id": p.ID, "skin": k, "rank": 1}}})
	if _, err := a.db.Exec("UPDATE draws SET skin=? WHERE uid=?", k, p.ID); err != nil {
		t.Fatal(err)
	}
	a.call(200, first, "results", obj{"mode": "solo", "match": id(16), "scores": []obj{{"id": p.ID, "skin": k, "rank": 1}}})
	if a.skinList(first)[0].(obj)["ownership"] != "kept" || a.roundtrip("GET", path, second, nil, nil).Code != 200 {
		t.Fatal("earned rights must persist")
	}
	kept := a.call(200, second, "locker", nil)["locker"].([]any)
	if len(kept) != 1 || kept[0].(obj)["wins"] != float64(1) || kept[0].(obj)["prompt"] != nil {
		t.Fatal("earned inventory")
	}
}

func TestRelease(t *testing.T) {
	a := testServer(t)
	a.call(200, "", "release", nil)
	b := testBundle("p" + id(16))
	tag := digest(b)
	a.files.Store("/release/"+tag+".zip", b)
	if err := os.WriteFile(filepath.Join(a.cfg.State, "release.json"), encode(release{"0.4.0", tag, int64(len(b)), false}), 0600); err != nil {
		t.Fatal(err)
	}
	check := func(code int, verb string, headers map[string]string, expected []byte) {
		t.Helper()
		r := a.roundtrip(verb, "/download/mac", "", nil, headers)
		if r.Code != code || !bytes.Equal(expected, r.Body.Bytes()) {
			t.Fatalf("%s got %d want %d", verb, r.Code, code)
		}
	}
	check(200, "HEAD", nil, nil)
	check(200, "GET", nil, b)
	check(206, "GET", map[string]string{"Range": "bytes=-16"}, b[len(b)-16:])
	check(416, "GET", map[string]string{"Range": "bytes=0-1,8-8"}, nil)
	check(304, "GET", map[string]string{"If-None-Match": "\"" + tag + "\""}, nil)
	check(200, "GET", map[string]string{"If-Range": "\"old\"", "Range": "bytes=120-"}, b)
}

func TestPlatformReleases(t *testing.T) {
	a := testServer(t)
	if r := a.roundtrip("GET", "/download/linux", "", nil, nil); r.Code != 503 {
		t.Fatalf("unexpected release status %d", r.Code)
	}
	b := []byte("Linux release bytes")
	tag := digest(b)
	a.files.Store("/release/"+tag+".tar.gz", b)
	stage := func(name, ver string) {
		t.Helper()
		if err := os.WriteFile(filepath.Join(a.cfg.State, name), encode(release{ver, tag, int64(len(b)), false}), 0600); err != nil {
			t.Fatal(err)
		}
	}
	stage("release-windows.json", "0.7.6")
	a.files.Store("/release/"+tag+".zip", b)
	win := a.call(200, "", "release", nil)
	if win["windows"] == nil || win["url"] != "/download/windows" || win["linux"] != nil || win["mac"] != nil {
		t.Fatal("Windows alone should be downloadable")
	}
	for _, verb := range []string{"HEAD", "GET"} {
		r := a.roundtrip(verb, "/download/windows", "", nil, nil)
		if r.Code != 200 || r.Header().Get("Content-Type") != "application/zip" || r.Header().Get("X-Checksum-SHA256") != tag ||
			r.Header().Get("Content-Disposition") != `attachment; filename="PromptKnight-0.7.6-Windows-x86_64.zip"` ||
			verb == "HEAD" && r.Body.Len() != 0 || verb == "GET" && !bytes.Equal(r.Body.Bytes(), b) {
			t.Fatalf("%s Windows download response %d, %v", verb, r.Code, r.Header())
		}
	}
	if r := a.roundtrip("GET", "/download/windows", "", nil, map[string]string{"Range": "bytes=-5"}); r.Code != 206 || r.Body.String() != "bytes" {
		t.Fatal("wrong Windows range")
	}
	stage("release-linux.json", "0.5.0")
	show := a.call(200, "", "release", nil)
	if show["linux"] == nil || show["mac"] != nil || show["url"] != "/download/linux" {
		t.Fatal("Linux compatibility URL expected")
	}
	stage("release.json", "0.4.1")
	show = a.call(200, "", "release", nil)
	if show["linux"] == nil || show["mac"] == nil || show["url"] != "/download/mac" {
		t.Fatal("Mac compatibility URL and both manifests expected")
	}
	for _, verb := range []string{"HEAD", "GET"} {
		r := a.roundtrip(verb, "/download/linux", "", nil, nil)
		if r.Code != 200 || r.Header().Get("Content-Type") != "application/gzip" || r.Header().Get("X-Checksum-SHA256") != tag ||
			r.Header().Get("Content-Disposition") != `attachment; filename="PromptKnight-0.5.0-Linux-x86_64.tar.gz"` ||
			verb == "HEAD" && r.Body.Len() != 0 || verb == "GET" && !bytes.Equal(r.Body.Bytes(), b) {
			t.Fatalf("%s Linux download response %d, %v", verb, r.Code, r.Header())
		}
	}
	resume := a.roundtrip("GET", "/download/linux", "", nil, map[string]string{"Range": "bytes=-5"})
	if resume.Code != 206 || resume.Body.String() != "bytes" {
		t.Fatal("wrong Linux range")
	}
	for _, platform := range []string{"mac", "linux", "windows"} {
		sum := a.roundtrip("GET", "/download/"+platform+".sha256", "", nil, nil)
		filename := "PromptKnight-0.4.1-Mac.zip"
		if platform == "linux" {
			filename = "PromptKnight-0.5.0-Linux-x86_64.tar.gz"
		} else if platform == "windows" {
			filename = "PromptKnight-0.7.6-Windows-x86_64.zip"
		}
		if sum.Code != 200 || sum.Body.String() != tag+"  "+filename+"\n" {
			t.Fatalf("wrong %s checksum file", platform)
		}
	}
	stage("release-windows.json", "../0.7.6")
	if r := a.roundtrip("GET", "/download/windows", "", nil, nil); r.Code != 503 {
		t.Fatal("invalid Windows manifest")
	}
	stage("release-linux.json", "../0.5.0")
	show = a.call(200, "", "release", nil)
	if show["linux"] != nil || show["mac"] == nil {
		t.Fatal("bad Linux manifest must not hide Mac")
	}
}

func TestParallelClientVersions(t *testing.T) {
	a := testServer(t)
	versions := [...]string{"2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16", "17", "18", "19", "20", fullWire}
	const n = len(versions)
	var tokens, skins [2 * n]string
	for i := range tokens {
		_, tokens[i] = a.account(fmt.Sprintf("Version_%d", i))
		skins[i] = a.drawKey(tokens[i])
		a.call(200, tokens[i], "social?game=1", nil)
	}
	a.call(409, tokens[0], "party?game=1&wire=22", obj{"action": "queue", "skin": skins[0]})
	for i := range tokens {
		wire := versions[i%n]
		a.call(200, tokens[i], "party?game=1&wire="+wire, obj{"action": "queue", "skin": skins[i]})
	}
	a.step.Add(13)
	a.lobby.tick()
	var rooms [2 * n]string
	for i, key := range tokens {
		result := a.call(200, key, "social?game=1", nil)["match"].(obj)
		rooms[i] = result["id"].(string)
		if len(result["seats"].([]any)) != 2 {
			t.Fatal("wrong compatible room size")
		}
	}
	seen := map[string]bool{}
	for i, first := range rooms[:n] {
		if seen[first] || first != rooms[i+n] {
			t.Fatal("incompatible native game builds put in the same room")
		}
		seen[first] = true
	}
}

func TestPartyAcrossIslandWires(t *testing.T) {
	for _, pair := range [][2]string{{"17", "18"}, {"18", "17"}, {"18", "19"}, {"19", "18"}, {"19", fullWire}, {fullWire, "19"}} {
		t.Run(pair[0]+"_with_"+pair[1], func(t *testing.T) {
			a := testServer(t)
			lead, la := a.account("Skipper")
			guest, ga := a.account("Lookout")
			ls, gs := a.drawKey(la), a.drawKey(ga)
			a.call(200, la, "social?game=1", nil)
			a.call(200, ga, "social?game=1", nil)
			a.call(200, la, "friends", obj{"action": "add", "username": guest.Name})
			a.call(200, ga, "friends", obj{"action": "accept", "username": lead.Name})
			leader, member := "party?game=1&wire="+pair[0], "party?game=1&wire="+pair[1]
			a.call(200, la, leader, obj{"action": "invite", "username": guest.Name})
			a.call(200, ga, member, obj{"action": "accept", "username": lead.Name})
			ready := obj{"action": "ready", "ready": true, "skin": gs}
			queue := obj{"action": "queue", "skin": ls}
			a.call(200, ga, member, ready)
			rejected := a.call(409, la, leader, queue)
			if !strings.Contains(rejected["error"].(string), "different versions") {
				t.Fatal("mixed party needs the version hint")
			}
			for _, key := range []string{la, ga} {
				state := a.call(200, key, "social?game=1", nil)
				if state["queued"] != false || state["match"] != nil || len(state["party"].([]any)) != 2 {
					t.Fatal("a rejected queue must preserve the party without starting a match")
				}
			}
			// The guest can update and ready up without rebuilding the party.
			a.call(200, ga, leader, ready)
			a.call(200, la, leader, queue)
			a.step.Add(13)
			a.lobby.tick()
			hostMatch := a.call(200, la, "social?game=1", nil)["match"].(obj)
			guestMatch := a.call(200, ga, "social?game=1", nil)["match"].(obj)
			if hostMatch["id"] != guestMatch["id"] || len(hostMatch["seats"].([]any)) != 2 {
				t.Fatal("matching builds should queue together after readying again")
			}
		})
	}
}

func TestPartyMatchAndRelay(t *testing.T) {
	journal, err := os.CreateTemp(t.TempDir(), "relay")
	if err != nil {
		t.Fatal(err)
	}
	defer journal.Close()
	defer log.SetOutput(log.Writer())
	log.SetOutput(journal)
	a := testServer(t)
	var p [8]player
	var auth [8]string
	var draws [8]string
	for i := range p {
		p[i], auth[i] = a.account(fmt.Sprintf("Crew_%d", i))
		draws[i] = a.drawKey(auth[i])
		a.call(200, auth[i], "social?game=1", nil)
	}
	party := func(want, i int, action string, other int) obj {
		t.Helper()
		return a.call(want, auth[i], "party?game=1&wire=2", obj{"action": action, "username": p[other].Name, "ready": true, "skin": draws[i]})
	}
	friend := func(i, j int) {
		a.call(200, auth[i], "friends", obj{"username": strings.ToLower(p[j].Name), "action": "add"})
		a.call(409, auth[i], "friends", obj{"username": p[j].Name, "action": "accept"})
		a.call(200, auth[j], "friends", obj{"username": p[i].Name, "action": "accept"})
	}
	party(400, 0, "invite", 1)
	for _, lead := range []int{0, 4} {
		for j := lead + 1; j <= lead+3; j++ {
			friend(lead, j)
			party(200, lead, "invite", j)
			party(200, j, "accept", lead)
		}
		party(409, lead+1, "queue", 0)
		party(409, lead, "queue", 0)
		for j := lead + 1; j <= lead+3; j++ {
			party(200, j, "ready", 0)
		}
		if lead == 0 {
			a.call(200, auth[2], "party?game=1&wire=3", obj{"action": "ready", "ready": true, "skin": draws[2]})
			err := party(409, 0, "queue", 0)
			if !strings.Contains(err["error"].(string), "different versions") {
				t.Fatal("missing upgrade hint")
			}
			party(200, 2, "ready", 0)
			friend(0, 4)
			party(409, 0, "invite", 4)
		}
		party(200, lead, "queue", 0)
		a.step.Add(1)
	}
	a.lobby.tick()
	match := func(i int) obj {
		t.Helper()
		v, ok := a.call(200, auth[i], "social?game=1", nil)["match"].(obj)
		if !ok {
			t.Fatal("missing match")
		}
		return v
	}
	host := match(0)
	trace, ok := host["trace"].(float64)
	if !ok || trace < 100000000 || trace > 999999999 {
		t.Fatal("expected a short, unrelated trace number")
	}
	m := host["id"].(string)
	for i := range p {
		x := match(i)
		if x["id"] != m || x["slot"] != float64(i) || x["trace"] != trace {
			t.Fatal("split party")
		}
		for j, row := range x["seats"].([]any) {
			seat := row.(obj)
			if seat["team"] != float64(1+j/4) || (seat["proof"] != nil) != (i == 0 || i == j) || seat["ticket"] != nil {
				t.Fatal("seat or credential disclosure")
			}
		}
	}
	a.call(409, auth[2], "party", obj{"action": "hosting", "match": m})
	a.call(200, auth[0], "party", obj{"action": "hosting", "match": m})
	if match(3)["hosting"] != true {
		t.Fatal("no host")
	}
	if a.call(200, auth[2], "social", nil)["match"] != nil {
		t.Fatal("web response exposed match")
	}
	ctx, cancel := context.WithTimeout(context.Background(), 8*time.Second)
	defer cancel()
	srv := httptest.NewServer(a.h)
	defer srv.Close()
	connect := func(i int, token string, valid bool) *websocket.Conn {
		t.Helper()
		ws, _, err := websocket.Dial(ctx, "ws"+srv.URL[4:]+"/v1/relay", nil)
		if err != nil {
			t.Fatal(err)
		}
		if err = ws.Write(ctx, websocket.MessageText, encode(obj{"match": m, "slot": i, "ticket": token})); err != nil {
			t.Fatal(err)
		}
		k, b, err := ws.Read(ctx)
		if !valid {
			if err == nil {
				t.Fatal("unauthorized relay")
			}
			ws.CloseNow()
			return nil
		}
		if err != nil || k != websocket.MessageText || string(b) != "ready" {
			t.Fatalf("relay setup %v", err)
		}
		return ws
	}
	connect(3, host["ticket"].(string), false)
	server := connect(0, host["ticket"].(string), true)
	defer server.CloseNow()
	guest := connect(6, match(6)["ticket"].(string), true)
	defer guest.CloseNow()
	connect(6, match(6)["ticket"].(string), false)
	packet := func(src, dst *websocket.Conn, to, from byte) {
		t.Helper()
		if err := src.Write(ctx, websocket.MessageBinary, []byte{to, 5, 25, 2}); err != nil {
			t.Fatal(err)
		}
		k, b, err := dst.Read(ctx)
		if k != websocket.MessageBinary || err != nil || !bytes.Equal(b, []byte{from, 5, 25, 2}) {
			t.Fatalf("packet routing %v", err)
		}
	}
	packet(guest, server, 0, 6)
	packet(server, guest, 6, 0)
	// Lose the host socket without closing its reservation. Guests keep
	// their tickets and exchange datagrams through the original connection.
	if match(6)["hostAway"] == true {
		t.Fatal("healthy host shown as missing")
	}
	server.CloseNow()
	for match(6)["hostAway"] != true {
		if ctx.Err() != nil {
			t.Fatal("host outage never announced")
		}
		time.Sleep(5 * time.Millisecond)
	}
	a.step.Add(19)
	a.lobby.tick()
	connect(0, match(6)["ticket"].(string), false)
	server = connect(0, host["ticket"].(string), true)
	defer server.CloseNow()
	if after := match(6); after["hostAway"] == true || after["trace"] != trace || after["id"] != m {
		t.Fatal("reservation changed during host recovery")
	}
	a.step.Add(3)
	a.lobby.tick()
	packet(guest, server, 0, 6)
	packet(server, guest, 6, 0)
	if err := guest.Write(ctx, websocket.MessageBinary, []byte{3, 42}); err != nil {
		t.Fatal(err)
	}
	if _, _, err := guest.Read(ctx); err == nil {
		t.Fatal("guest to guest relay allowed")
	}
	rank := obj{"mode": "party", "match": m, "scores": []obj{{"id": p[2].ID, "skin": draws[2], "rank": 1, "eliminations": 3}}}
	a.call(403, auth[2], "results", rank)
	a.call(200, auth[0], "results", rank)
	a.call(200, auth[0], "party", obj{"action": "finish", "match": m})
	if a.call(200, auth[2], "stats", nil)["wins"] != float64(1) {
		t.Fatal("lost win")
	}
	if a.call(200, auth[2], "social?game=1", nil)["match"] != nil {
		t.Fatal("stale match")
	}
	data, err := os.ReadFile(journal.Name())
	if err != nil {
		t.Fatal(err)
	}
	for _, want := range []string{"reserved seats=8", "seat=0 ready_ms=", "seat=6 first_rx_ms=", "ended elapsed_s="} {
		if !strings.Contains(string(data), fmt.Sprintf("relay trace=%d %s", int(trace), want)) {
			t.Errorf("missing %s", want)
		}
	}
	for _, private := range []string{host["ticket"].(string), m, auth[0], auth[6], p[0].ID, p[0].Name, p[6].Name, "127.0.0.1"} {
		if bytes.Contains(data, []byte(private)) {
			t.Fatal("private value in the relay journal")
		}
	}
}

func TestMismatchedClientCannotEnterQueue(t *testing.T) {
	a := testServer(t)
	_, key := a.account("Updating")
	skin := a.drawKey(key)
	for _, path := range []string{"party?game=1", "party?game=1&wire=1", "party?game=1&wire=22"} {
		for _, action := range []string{"ready", "queue"} {
			a.call(409, key, path, obj{"action": action, "ready": true, "skin": skin})
		}
	}
	state := a.call(200, key, "social?game=1", nil)
	if state["queued"] != false || state["match"] != nil || skin != a.drawKey(key) {
		t.Fatal("mismatched build consumed a draw or started matchmaking")
	}
	a.call(200, key, "party?game=1&wire=2", obj{"action": "queue", "skin": skin})
	a.call(200, key, "party?game=1", obj{"action": "cancel"})
}

func TestSingleQueueDelayAndDisconnect(t *testing.T) {
	a := testServer(t)
	_, key := a.account("Hero")
	a.call(200, key, "social?game=1", nil)
	q := obj{"action": "queue", "skin": a.drawKey(key)}
	a.call(200, key, "party?game=1&wire=2", q)
	a.step.Add(11)
	a.lobby.tick()
	if a.call(200, key, "social?game=1", nil)["match"] != nil {
		t.Fatal("match opened early")
	}
	a.step.Add(1)
	a.lobby.tick()
	if a.call(200, key, "social?game=1", nil)["match"] == nil {
		t.Fatal("solo player waiting forever")
	}
	a.step.Add(120)
	a.lobby.tick()
	if a.call(200, key, "social?game=1", nil)["match"] != nil {
		t.Fatal("host timeout")
	}
	a.call(200, key, "party?game=1&wire=2", q)
	a.call(200, key, "party?game=1&wire=2", obj{"action": "cancel"})
	a.step.Add(13)
	a.lobby.tick()
	if a.call(200, key, "social?game=1", nil)["match"] != nil {
		t.Fatal("queue cancellation")
	}
}

func TestIsolatedRehearsal(t *testing.T) {
	a := testServer(t)
	_, guest := a.account("Lantern")
	_, other := a.account("Maple")
	for _, auth := range []string{guest, other} {
		a.call(200, auth, "social?game=1", nil)
	}
	q := obj{"action": "queue", "skin": a.drawKey(guest)}
	a.call(200, guest, "party?game=1&wire=2", q)
	q["skin"] = a.drawKey(other)
	q["pool"] = "oops"
	a.call(400, other, "party?game=1&wire=2", q)
	q["pool"] = id(16)
	a.call(200, other, "party?game=1&wire=2", q)
	a.step.Add(12)
	a.lobby.tick()
	for _, auth := range []string{guest, other} {
		m := a.call(200, auth, "social?game=1", nil)["match"].(obj)
		if len(m["seats"].([]any)) != 1 {
			t.Fatal("isolated matches mixed")
		}
	}
}

func TestSharedRapidWorkerCannotReopenSales(t *testing.T) {
	a := testServer(t)
	for _, role := range []string{"", "free", "rapid"} {
		res := a.roundtrip("POST", "/v1/worker/claim", a.cfg.RapidKey, []byte("{}"), map[string]string{"X-PK-Worker": role})
		if res.Code != 409 || a.estimate("rapid", 0).Online {
			t.Fatal("legacy worker advertised capacity or claimed a new job", role)
		}
	}
	a.call(200, a.cfg.FreeKey, "worker/claim", obj{})
	if !a.estimate("free", 0).Online || a.estimate("rapid", 0).Online {
		t.Fatal("free worker influenced rapid availability")
	}
	a.call(200, a.cfg.RapidKey, "worker/claim", obj{})
	if !a.estimate("rapid", 0).Online {
		t.Fatal("missing dedicated heartbeat")
	}
	a.step.Add(91)
	a.roundtrip("POST", "/v1/worker/claim", a.cfg.RapidKey, []byte("{}"), map[string]string{"X-PK-Worker": ""})
	if a.estimate("rapid", 0).Online {
		t.Fatal("legacy heartbeat kept the dedicated lane online")
	}
}

func TestAllTimeAveragePlace(t *testing.T) {
	a := testServer(t)
	p, token := a.account("placement")
	if a.call(200, token, "stats", nil)["averagePlace"] != float64(0) {
		t.Fatal("new account has a placement")
	}
	// The history window holds twelve results. The earliest win must
	// still contribute even after it falls off the visible page.
	for i := 0; i < 14; i++ {
		mode := []string{"solo", "party"}[i%2]
		if _, err := a.db.Exec("INSERT INTO rounds(match,uid,mode,rank,eliminations,played,skin) VALUES(?,?,?,?,0,?,?)", fmt.Sprint(i), p.ID, mode, i+1, i, "sol"); err != nil {
			t.Fatal(err)
		}
	}
	stats := a.call(200, token, "stats", nil)
	if stats["averagePlace"] != 7.5 || stats["best"] != float64(1) || len(stats["history"].([]any)) != 12 {
		t.Fatal(stats)
	}
}
