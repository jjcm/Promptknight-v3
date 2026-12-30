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
	for _, path := range []string{"/admin", "/v1/admin", "/v1/admin/portrait/1", "/v1/admin/studio/1", "/v1/admin/studio/1/preview", "/v1/admin/studio/1/reel"} {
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

func TestAdminFailureStages(t *testing.T) {
	a := testServer(t)
	owner, _ := a.account("Captain")
	a.cfg.AdminUser = owner.ID
	key, _ := a.issue(owner, "web")
	player, _ := a.account("Scout")
	request := "p" + id(16)
	must := func(query string, args ...any) {
		if _, err := a.db.Exec(query, args...); err != nil {
			t.Fatal(err)
		}
	}
	must(`INSERT INTO skins(id,uid,prompt,rig,lane,state,created,queued,expires,lease,progress,label)
 VALUES(?,?,?,'auto','free','working',?,?,?,?,0.12,'Fitting')`, request, player.ID, "Paper glider", a.sec(), a.sec(), a.sec()+240, "privateLease")
	var seq int
	if err := a.db.QueryRow("SELECT seq FROM skins WHERE id=?", request).Scan(&seq); err != nil {
		t.Fatal(err)
	}
	path := fmt.Sprintf("/v1/admin/studio/%d", seq)
	must("INSERT INTO previews(skin,step,art,thumb) VALUES(?,?,?,?)", request, "rig", "bind", []byte("last fit"))
	if rows := a.report(t, key, "view=failed")["rows"].([]any); len(rows) != 0 {
		t.Fatal("reported working request")
	}
	motion := studioReport{Checks: []string{"palm_gap_cm", "palm_gap_cm", "swap", "private", "slip", "gun_accel_cm_per_60hz_step2"}}
	if got := motion.clean().Checks; len(got) != 3 || got[0] != "palm_gap_cm" || got[1] != "slip" || got[2] != "gun_accel_cm_per_60hz_step2" {
		t.Fatalf("unexpected motion checks %v", got)
	}
	note := studioReport{Step: "rig", Rig: "biped", Failure: "rig", Films: 0, Revision: 90, Meshes: 3, Checks: []string{"stretch", "stretch", "privateScript"}, Local: []string{"open_pose"}, Astra: []string{"privateScript", "cannot_repair"}}
	if e := a.noteStudio(request, "free", "privateLease", a.sec(), note); e != nil {
		t.Fatal(e)
	}
	if e := a.noteStudio(request, "free", "wrong", a.sec(), studioReport{Step: "ready"}); e != nil {
		t.Fatal(e)
	}
	must("UPDATE skins SET state='failed',label='Skeleton fit failed' WHERE id=?", request)
	if rows := a.report(t, key, "view=failed")["rows"].([]any); len(rows) != 1 || rows[0].(obj)["image"] != path+"/preview" {
		t.Fatal(rows)
	}
	detail := a.web(t, key, path, 200).Body.String()
	for _, v := range []string{request, "privateLease", "privateScript", "/jobs/"} {
		if strings.Contains(detail, v) {
			t.Fatal("unexpected field", v)
		}
	}
	for _, v := range []string{`"step":"rig"`, `"checks":["stretch"]`, "cannot_repair", "open_pose"} {
		if !strings.Contains(detail, v) {
			t.Fatal("missing", v)
		}
	}
	if a.web(t, key, path+"/preview", 200).Body.String() != "last fit" {
		t.Fatal("lost thumbnail")
	}
	a.web(t, key, path+"/reel", 404)
	must("UPDATE skins SET state='refunded' WHERE id=?", request)
	if a.report(t, key, "view=failed&filter=refunded")["total"] != float64(1) {
		t.Fatal("missing refund")
	}
	if a.report(t, key, "view=failed&filter=failed")["total"] != float64(0) {
		t.Fatal("refund double counted")
	}
	must("UPDATE skins SET state='canceled' WHERE id=?", request)
	a.web(t, key, path+"/preview", 404)
	if a.report(t, key, "view=failed")["total"] != float64(0) {
		t.Fatal("canceled request retained")
	}
}

func TestAdminRepairCohort(t *testing.T) {
	a := testServer(t)
	owner, _ := a.account("Captain")
	a.cfg.AdminUser = owner.ID
	key, _ := a.issue(owner, "web")
	add := func(state, report string) {
		k := "p" + id(16)
		_, err := a.db.Exec(`insert into skins(id,uid,prompt,rig,lane,state,created,finished)
            values(?,?,'test','auto','free',?,?,?)`, k, owner.ID, state, a.sec(), a.sec())
		if err != nil {
			t.Fatal(err)
		}
		if _, err = a.db.Exec("insert into studio_reports(skin,report) values(?,?)", k, report); err != nil {
			t.Fatal(err)
		}
	}
	add("ready", `{"revision":91}`)
	add("ready", `{"revision":89,"local":["swing_arc"],"phase":"recovered"}`)
	add("ready", `{"revision":90,"astra":["swing_side","swing_arc"],"phase":"recovered"}`)
	add("refunded", `{"revision":91,"astra":["swing_side","cannot_repair"],"phase":"exhausted"}`)
	add("failed", `{"revision":91,"policy":true,"phase":"exhausted","astra":["cannot_repair"]}`)
	add("failed", `{"revision":89}`)
	add("ready", `{"revision":87}`)
	add("working", `{"revision":91,"phase":"assess"}`)
	add("canceled", `{"revision":91}`)
	p := a.report(t, key, "view=failed&filter=failed")["repairs"].(obj)
	for label, want := range map[string]float64{"seen": 7, "eligible": 4, "local": 1, "handed": 2, "unresolved": 1} {
		if p[label] != want {
			t.Fatal(label, p)
		}
	}
	for i := 0; i < 100; i++ {
		add("ready", `{"revision":91}`)
	}
	p = a.report(t, key, "view=failed")["repairs"].(obj)
	if p["eligible"] != float64(100) || p["unresolved"] != float64(0) {
		t.Fatal(p)
	}
}

func TestAdminManualRetriesKeepOriginalFailure(t *testing.T) {
	a := testServer(t)
	owner, _ := a.account("Cobalt")
	a.cfg.AdminUser = owner.ID
	key, _ := a.issue(owner, "web")
	run := func(sql string, args ...any) {
		t.Helper()
		if _, err := a.db.Exec(sql, args...); err != nil {
			t.Fatal(err)
		}
	}
	check := func(eligible, rescued, anotherFailure, pending, canceled float64) {
		t.Helper()
		p := a.report(t, key, "view=failed")["repairs"].(obj)
		if p["seen"] != float64(1) || p["eligible"] != eligible || p["unresolved"] != eligible || p["handed"] != eligible || p["local"] != float64(0) {
			t.Fatalf("first pass changed %v", p)
		}
		q := p["retries"].(obj)
		if q["recovered"] != rescued || q["failed"] != anotherFailure || q["pending"] != pending || q["canceled"] != canceled {
			t.Fatalf("wrong retry counts %v", q)
		}
	}
	request := "p" + id(16)
	run(`insert into skins(id,uid,prompt,rig,lane,state,created,finished)
        values(?,?,'test','auto','free','failed',1,3)`, request, owner.ID)
	run(`insert into studio_reports(skin,report,thumb,reel) values(?,?,x'1234',x'0123')`, request,
		`{"revision":89,"phase":"exhausted","astra":["open_pose","cannot_repair"]}`)
	check(1, 0, 0, 0, 0)
	run("update skins set state='queued',finished=0 where id=?", request)
	check(1, 0, 0, 1, 0)
	run("update skins set state='working' where id=?", request)
	run(`insert into studio_reports(skin,report) values(?,?)`, request, `{"revision":98,"policy":true}`)
	run("update skins set state='failed',finished=8 where id=?", request)
	check(1, 0, 1, 0, 0)
	run("update skins set state='queued',finished=0 where id=?", request)
	check(1, 0, 0, 1, 0)
	run("update skins set state='working' where id=?", request)
	// A lapsed lease must leave both records intact.
	run(`insert into studio_reports(skin,report) values(?,?)`, request, `{"revision":99,"phase":"recovered","local":["retry_saved"]}`)
	run("update skins set state='queued' where id=?", request)
	check(1, 0, 0, 1, 0)
	run("update skins set state='ready',finished=11 where id=?", request)
	check(1, 1, 0, 0, 0)
	run("delete from skins where id=?", request)
	var left int
	if err := a.db.QueryRow("select count(*) from studio_retries").Scan(&left); err != nil || left != 0 {
		t.Fatal("orphaned replay record", left, err)
	}

	// An older failure with no repair metadata cannot enter the sample as
	// an unassisted success. Cancellation of an attempted replay is separate.
	run(`insert into skins(id,uid,prompt,rig,lane,state,created,finished)
        values(?,?,'older','auto','free','failed',1,3)`, request, owner.ID)
	run("update skins set state='queued' where id=?", request)
	run(`insert into studio_reports(skin,report) values(?,?)`, request, `{"revision":99}`)
	run("update skins set state='ready' where id=?", request)
	check(0, 1, 0, 0, 0)
	run("update skins set state='canceled' where id=?", request)
	check(0, 0, 0, 0, 1)
}
