package main

import (
	"encoding/json"
	"fmt"
	"net/http"
	"net/http/httptest"
	"slices"
	"strings"
	"testing"
)

func (a *testAPI) web(t *testing.T, key, path string, status int) *httptest.ResponseRecorder {
	t.Helper()
	r := a.roundtrip("GET", path, "", nil, map[string]string{"Cookie": cookieName + "=" + key})
	if r.Code != status {
		t.Fatalf("%s got %d want %d", path, r.Code, status)
	}
	if strings.HasPrefix(path, "/admin") || strings.HasPrefix(path, "/v1/admin") {
		if !strings.Contains(r.Header().Get("Cache-Control"), "no-store") {
			t.Fatal("cacheable admin response")
		}
	}
	return r
}
func (a *testAPI) report(t *testing.T, key, query string) obj {
	t.Helper()
	r := a.web(t, key, "/v1/admin?"+query, 200)
	var data obj
	if json.Unmarshal(r.Body.Bytes(), &data) != nil {
		t.Fatal("malformed admin data")
	}
	return data
}

func TestAdminAccess(t *testing.T) {
	a := testServer(t)
	owner, game := a.account("Manager")
	other, _ := a.account("Player")
	web, err := a.issue(owner, "web")
	if err != nil {
		t.Fatal(err)
	}
	rival, _ := a.issue(other, "web")
	a.cfg.LabUser = owner.ID
	a.web(t, web, "/v1/admin", 403)
	a.cfg.AdminUser = owner.Name
	a.web(t, web, "/v1/admin", 403)
	a.cfg.AdminUser = owner.ID
	if a.web(t, "", "/admin", 303).Header().Get("Location") != "/login?next=admin" {
		t.Fatal("admin login handoff")
	}
	for _, path := range []string{"/admin", "/v1/admin", "/v1/admin/portrait/1"} {
		a.web(t, rival, path, 403)
		a.web(t, game, path, 403)
		if a.roundtrip("GET", path, web, nil, nil).Code != 403 {
			t.Fatal("bearer access")
		}
	}
	a.web(t, web, "/admin", 200)
	a.web(t, web, "/admin.html", 404)
	a.web(t, web, "/v1/admin?page=-5", 400)
	a.web(t, web, "/v1/admin?view=payments", 400)
	if !strings.Contains(a.web(t, web, "/v1/me", 200).Body.String(), "admin") || strings.Contains(a.web(t, rival, "/v1/me", 200).Body.String(), "admin") {
		t.Fatal("admin menu")
	}
	a.step.Add(31 * 86400)
	a.web(t, web, "/v1/admin", 401)
}
func TestAdminCatalogAndQueue(t *testing.T) {
	a := testServer(t)
	owner, _ := a.account("Manager")
	a.cfg.AdminUser = owner.ID
	key, _ := a.issue(owner, "web")
	body := []byte("private game portrait only")
	sha := digest(body)
	a.files.Store("/portrait/"+sha+".png", body)
	for i := 0; i < 27; i++ {
		p, _ := a.account(fmt.Sprintf("Player_%02d", i))
		_, err := a.db.Exec(`insert into skins(id,uid,prompt,rig,lane,state,created,title,ownership,portrait,reference,payment)
       values(?,?,?,'auto','free','ready',?,'New character','trial',?,'mustStayPrivate',?)`, "p"+id(16), p.ID, "sample "+p.Name, a.sec(), sha, "privateStripe"+id(8))
		if err != nil {
			t.Fatal(err)
		}
	}
	for i, lane := range []string{"rapid", "free", "free", "rapid", "free"} {
		p, _ := a.account(fmt.Sprintf("Wait_%d", i))
		state := "queued"
		if i == 2 || i == 0 {
			state = "working"
		}
		_, err := a.db.Exec(`insert into skins(id,uid,prompt,rig,lane,state,created,queued,began,remaining,touched,lease)
        values(?,?,?,'auto',?,?,?,?,?,180,?,'privateLease')`, "p"+id(16), p.ID, "art", lane, state, a.sec(), a.sec(), a.sec(), a.sec())
		if err != nil {
			t.Fatal(err)
		}
	}
	if _, err := a.db.Exec("insert into workers(lane,seen) values('free',?)", a.sec()); err != nil {
		t.Fatal(err)
	}
	r := a.report(t, key, "view=queue")["rows"].([]any)
	if len(r) != 5 {
		t.Fatal("missing queue rows")
	}
	for i, want := range []string{"Wait_2", "Wait_1", "Wait_4", "Wait_0", "Wait_3"} {
		row := r[i].(obj)
		if row["name"] != want {
			t.Fatal("queue priority")
		}
		if i < 3 && row["seconds"] != float64(180+2400*i) {
			t.Fatal("incorrect free eta", row)
		}
		if i >= 3 && (row["seconds"] != nil || row["position"] != float64(i-2)) {
			t.Fatal("rapid lane clock or position")
		}
	}
	if n := a.report(t, key, "view=players&q=Player_2")["total"]; n != float64(7) {
		t.Fatal(n)
	}
	if n := a.report(t, key, "view=skins&filter=requests")["total"]; n != float64(32) {
		t.Fatal(n)
	}
	if n := a.report(t, key, "view=skins&filter=trial")["total"]; n != float64(27) {
		t.Fatal(n)
	}
	if n := a.report(t, key, "view=skins&q=player_24")["total"]; n != float64(1) {
		t.Fatal(n)
	}
	if n := a.report(t, key, "view=skins&page=40")["rows"]; len(n.([]any)) != 0 {
		t.Fatal("offset")
	}
	all := []string{}
	for i := 1; i <= 3; i++ {
		page := a.report(t, key, fmt.Sprintf("view=skins&page=%d", i))
		if page["total"] != float64(27+len(stock)) {
			t.Fatal(page["total"])
		}
		for _, item := range page["rows"].([]any) {
			path := item.(obj)["image"].(string)
			if path == "" || slices.Contains(all, path) {
				t.Fatal("missing or repeated portrait")
			}
			all = append(all, path)
		}
	}
	if len(all) != 27+len(stock) || len(castNames) != len(stock) {
		t.Fatal("incomplete original or generated catalog")
	}
	for k := range stock {
		if castNames[k] == "" {
			t.Fatal("missing title")
		}
		a.web(t, "", "/assets/cast/"+k+".webp", 200)
	}
	if a.web(t, key, "/v1/admin/portrait/1", 200).Body.String() != string(body) {
		t.Fatal("portrait")
	}
	for _, q := range []string{"players", "games", "skins", "queue"} {
		raw := a.web(t, key, "/v1/admin?view="+q, 200).Body.String()
		for _, private := range []string{"mustStayPrivate", "privateStripe", "privateLease", "@example.test", sha, owner.ID, key} {
			if strings.Contains(raw, private) {
				t.Fatal("sensitive field in " + q)
			}
		}
	}
}
func TestAdminMatchPrivacy(t *testing.T) {
	a := testServer(t)
	owner, token := a.account("Captain")
	a.cfg.AdminUser = owner.ID
	key, _ := a.issue(owner, "web")
	url := "social?game=1&launch=" + id(16)
	a.call(200, token, url+"&phase=battle&mode=solo&field=100&alive=70&elapsed=38", nil)
	v := a.report(t, key, "view=games")["rows"].([]any)
	if len(v) != 1 || v[0].(obj)["alive"] != float64(70) {
		t.Fatal("solo report")
	}
	a.step.Add(26)
	if a.report(t, key, "view=games")["total"] != float64(0) {
		t.Fatal("stale solo")
	}
	a.call(200, token, url+"&phase=menu", nil)
	a.call(200, token, "party?game=1&wire=5", obj{"action": "queue", "skin": a.drawKey(token)})
	a.step.Add(13)
	a.lobby.tick()
	m := a.lobby.current[owner.ID]
	a.call(200, token, "party?game=1", obj{"action": "hosting", "match": m.id})
	a.call(200, token, url+"&phase=battle&field=32&alive=18&elapsed=42", nil)
	raw := a.web(t, key, "/v1/admin?view=games", 200).Body.String()
	for _, x := range []string{m.id, m.seats[0].Proof, m.seats[0].ticket, owner.ID, token, key} {
		if x == "" || strings.Contains(raw, x) {
			t.Fatal("private field in games")
		}
	}
	if !strings.Contains(raw, owner.Name) || !strings.Contains(raw, "battle") {
		t.Fatal("missing roster")
	}
	a.call(200, token, "party?game=1", obj{"action": "finish", "match": m.id})
	if a.report(t, key, "view=games")["total"] != float64(0) {
		t.Fatal("closed match in active list")
	}
	if a.roundtrip(http.MethodPost, "/v1/admin", token, []byte("{}"), nil).Code < 400 {
		t.Fatal("writeable admin")
	}
}
