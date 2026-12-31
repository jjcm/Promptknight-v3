package main

import (
	"bytes"
	"encoding/base64"
	"fmt"
	"image"
	"image/draw"
	"image/jpeg"
	"image/png"
	"net/http/httptest"
	"os"
	"os/exec"
	"path/filepath"
	"testing"
	"time"
)

// Optional end-to-end client run. Nothing in this fixture can reach a live
// release, player account or generation queue. Its worker key dies with it.
func TestBrowserPreview(t *testing.T) {
	if os.Getenv("PK_TEST_BROWSER") != "1" {
		t.Skip("set PK_TEST_BROWSER=1 with Playwright and Chrome installed")
	}
	a := testServer(t)
	a.step.Store(time.Now().Unix())
	ui := httptest.NewUnstartedServer(a.h)
	a.cfg.Origin = "http://" + ui.Listener.Addr().String()
	for _, v := range []distribution{macBuild, linuxBuild, windowsBuild} {
		b := []byte("PromptKnight local test archive")
		if v.platform == "linux" {
			b = []byte("PromptKnight local linux archive")
		} else if v.platform == "windows" {
			b = []byte("PromptKnight local windows archive")
		}
		tag := digest(b)
		a.files.Store("/release/"+tag+v.extension, b)
		version := "0.8.5"
		if v.platform == "windows" {
			version = "0.8.6"
		}
		if err := os.WriteFile(filepath.Join(a.cfg.State, v.manifest), encode(release{version, tag, int64(len(b)), false}), 0600); err != nil {
			t.Fatal(err)
		}
	}
	ui.Start()
	defer ui.Close()
	py := os.Getenv("PK_TEST_PYTHON")
	if py == "" {
		py = "python3"
	}
	check := exec.Command(py, "ops/preview.py", "--fixture", "-", "--output", "WebOvernight", "--flow", "--download")
	check.Stdin = bytes.NewReader(encode(obj{"origin": ui.URL, "free": a.cfg.FreeKey}))
	report, err := check.CombinedOutput()
	if err != nil {
		t.Fatalf("%v\n%s", err, report)
	}
	t.Log(string(report))
}

func TestAdminBrowser(t *testing.T) {
	if os.Getenv("PK_TEST_BROWSER") != "1" {
		t.Skip("opt in with PK_TEST_BROWSER=1")
	}
	a := testServer(t)
	a.step.Store(time.Now().Unix())
	ui := httptest.NewUnstartedServer(a.h)
	a.cfg.Origin = "https://" + ui.Listener.Addr().String()
	owner, _ := a.account("Captain")
	a.cfg.AdminUser = owner.ID
	web, err := a.issue(owner, "web")
	if err != nil {
		t.Fatal(err)
	}
	execSQL := func(sql string, args ...any) {
		if _, e := a.db.Exec(sql, args...); e != nil {
			t.Fatal(e)
		}
	}
	names := []string{"Firefly", "Zephyr", "Moonstone", "Willow", "Fjord", "Acorn", "Harbor", "BlueJay", "NightOwl", "Sunny", "Briar", "Reef", "Crane", "Starfish"}
	stockKeys := orderedKeys(stock)
	for i := 0; i < 30; i++ {
		username := fmt.Sprintf("Lighthouse_%07d", i)
		if i < len(names) {
			username = names[i]
		}
		p, token := a.account(username)
		for j := 0; j < i%9+1; j++ {
			match := id(16)
			execSQL("INSERT INTO rounds VALUES(?,?,'solo',?,?,?,'sol')", match, p.ID, 1+(i+j)%6, 2+i%5, a.sec()-int64(100*i+j))
			execSQL("INSERT INTO weapon_samples VALUES(?,?,?,99)", match, p.ID, "0.8.4")
			execSQL("INSERT INTO weapon_usage VALUES(?,?,0,?,?,?,?,?,?,0)", match, p.ID, (i*7+j)%75, 21+i+j*4, 9+j, 222+i*7, 1+j%3, 2+i%5)
			execSQL("INSERT INTO weapon_usage VALUES(?,?,1,20,2010,402,8040,4,53,1)", match, p.ID)
		}
		url := "social?game=1&launch=" + id(16)
		if i < 3 {
			a.call(200, token, url+"&phase=battle&mode=solo&field=100&alive=71&elapsed=97", nil)
		} else if i < 6 {
			a.call(200, token, url+"&phase=menu", nil)
		} else if i < 8 {
			a.call(200, token, "social", nil)
		}
		if i <= 3 || i == 26 {
			lane, status := "free", "queued"
			if i == 0 || i == 3 {
				status = "working"
			}
			if i == 3 {
				lane = "rapid"
			}
			execSQL(`insert into skins(id,uid,prompt,rig,lane,state,created,queued,began,remaining,touched,progress,label)
        values(?,?,?,'auto',?,?,?,?,?,320,?,0.46,'Fitting movement')`, "p"+id(16), p.ID, "A silver owl with a blue scarf and a tiny lantern", lane, status, a.sec(), a.sec(), a.sec(), a.sec())
		}
		if i <= 8 || i == 26 {
			k := stockKeys[i]
			pic, e := os.ReadFile(filepath.Join(a.cfg.Web, "assets", "cast", k+".webp"))
			if e != nil {
				t.Fatal(e)
			}
			sha := digest(pic)
			a.files.Store("/portrait/"+sha+".png", pic)
			execSQL(`insert into skins(id,uid,prompt,rig,lane,state,created,title,ownership,portrait)
       values(?,?,?,'auto','free','ready',?,?,?,?)`, "p"+id(16), p.ID, "A silver owl. <script>test</script> Firefly", a.sec()-int64(1000*i), castNames[k], []string{"kept", "trial", "blended"}[i%3], sha)
		}
	}
	execSQL(`INSERT INTO skin_grades(skin,grade,animations)
        SELECT id,'imperfect','fire_pistol,swing' FROM skins WHERE state='ready' AND ownership='trial' ORDER BY seq DESC LIMIT 1`)
	// One prior failure now has a successful retry. Its latest status
	// should stay out of the gallery of failures.
	execSQL(`insert into studio_retries(skin,initial) select id,?
        from skins where state='ready' order by seq limit 1`,
		`{"revision":89,"phase":"exhausted","astra":["cannot_repair"]}`)
	// A failed motion pass still has its last fitted model and partial tracks.
	var thumb, reel bytes.Buffer
	if err := png.Encode(&thumb, image.NewRGBA(image.Rect(0, 0, 256, 256))); err != nil {
		t.Fatal(err)
	}
	if err := jpeg.Encode(&reel, image.NewRGBA(image.Rect(0, 0, 1280, 1024)), nil); err != nil {
		t.Fatal(err)
	}
	clip := "run"
	if path := os.Getenv("PK_TEST_REEL"); path != "" {
		data, err := os.ReadFile(path)
		if err != nil {
			t.Fatal(err)
		}
		im, err := jpeg.Decode(bytes.NewReader(data))
		if err != nil || im.Bounds() != image.Rect(0, 0, 1280, 1024) {
			t.Fatal("Expected an offline 20-frame contact sheet")
		}
		reel.Reset()
		reel.Write(data)
		thumb.Reset()
		still := image.NewRGBA(image.Rect(0, 0, 256, 256))
		draw.Draw(still, still.Bounds(), im, image.Point{}, draw.Src)
		if err := png.Encode(&thumb, still); err != nil {
			t.Fatal(err)
		}
	}
	failed := "p" + id(16)
	execSQL(`INSERT INTO skins(id,uid,prompt,rig,lane,state,created,touched,progress,label,title)
 VALUES(?,?,?,'auto','free','failed',?,?,0.94,'Motion check failed','Mister Paws')`, failed, owner.ID, "A black and white cat in a yellow raincoat.", a.sec()-500, a.sec())
	execSQL(`INSERT INTO studio_reports(skin,report,art,thumb,reel,clip) VALUES(?,?,'bind',?,?,?)`, failed,
		`{"revision":91,"phase":"exhausted","step":"finish","rig":"quadruped","failure":"swing","checks":["shaft_clearance","slip"],"planned":24,"films":24,"tracked":21,"astra":["swing_arc","swing_side","cannot_repair"]}`, thumb.Bytes(), reel.Bytes(), clip)
	// Two different built-in corgi thumbnails stand in for private inputs.
	// Neither the screenshots nor the local test server need player data.
	photoPNG := func(name string) []byte {
		data, err := os.ReadFile(filepath.Join(a.cfg.Web, "assets", "cast", name+".webp"))
		if err != nil {
			t.Fatal(err)
		}
		src, _, err := image.Decode(bytes.NewReader(data))
		if err != nil {
			t.Fatal(err)
		}
		var out bytes.Buffer
		if err = png.Encode(&out, src); err != nil {
			t.Fatal(err)
		}
		return out.Bytes()
	}
	normalized, err := normalizeImage(base64.StdEncoding.EncodeToString(photoPNG("dash_meshy")))
	if err != nil {
		t.Fatal(err)
	}
	concept := photoPNG("dash")
	execSQL(`INSERT INTO studio_inputs(skin,original,has_reference,photo,sketch,sketch_sha)
		SELECT id,?,1,?,?,? FROM skins WHERE state='working'`, "A corgi pilot in goggles and a leather flight jacket.", adminPhoto(normalized), concept, digest(concept))
	execSQL(`INSERT INTO studio_inputs(skin,original,has_reference,photo,sketch,sketch_sha,earlier,earlier_sha) VALUES(?,?,1,?,?,?,?,?)`, failed,
		"A black and white cat in a yellow raincoat.", adminPhoto(normalized), concept, digest(concept), thumb.Bytes(), digest(thumb.Bytes()))
	for _, lane := range []string{"free", "rapid"} {
		execSQL("INSERT INTO workers(lane,seen) VALUES(?,?)", lane, a.sec())
	}
	execSQL("UPDATE skins SET began=?,remaining=30 WHERE state='working' AND lane='free'", a.sec()-7200)
	ui.StartTLS()
	defer ui.Close()
	py := os.Getenv("PK_TEST_PYTHON")
	if py == "" {
		py = "python3"
	}
	cmd := exec.Command(py, "ops/admin_preview.py")
	cmd.Stdin = bytes.NewReader(encode(obj{"origin": ui.URL, "cookie": web}))
	report, err := cmd.CombinedOutput()
	if err != nil {
		t.Fatalf("%v\n%s", err, report)
	}
	t.Log(string(report))
}

func TestRiggingBrowser(t *testing.T) {
	if os.Getenv("PK_TEST_BROWSER") != "1" {
		t.Skip("set PK_TEST_BROWSER=1 with Playwright and Chrome installed")
	}
	py := os.Getenv("PK_TEST_PYTHON")
	if py == "" {
		py = "python3"
	}
	a := testServer(t)
	a.cfg.Web = filepath.Join(t.TempDir(), "story")
	if report, err := exec.Command(py, "-IB", "ops/rig_story.py", a.cfg.Web).CombinedOutput(); err != nil {
		t.Fatalf("%v\n%s", err, report)
	}
	ui := httptest.NewUnstartedServer(a.h)
	a.cfg.Origin = "http://" + ui.Listener.Addr().String()
	ui.Start()
	defer ui.Close()
	check := exec.Command(py, "-IBu", "Tools/Art/test-rig-story.py", "--url", ui.URL+"/rigging", "--output", "Saved/QA/Journal/served")
	check.Dir = ".."
	if report, err := check.CombinedOutput(); err != nil {
		t.Fatalf("%v\n%s", err, report)
	} else {
		t.Log(string(report))
	}
}

func TestLeaderboardBrowser(t *testing.T) {
	if os.Getenv("PK_TEST_BROWSER") != "1" {
		t.Skip("set PK_TEST_BROWSER=1 with Playwright and Chrome installed")
	}
	a := testServer(t)
	a.step.Store(time.Now().Unix())
	ui := httptest.NewUnstartedServer(a.h)
	a.cfg.Origin = "https://" + ui.Listener.Addr().String()
	names := []string{"BlueJay", "Moonstone", "Fjord", "Starfish", "Sparrow", "Acorn", "Reef", "Willow", "Osprey", "NightOwl", "Lighthouse_Anna", "Captain_Storm"}
	var cookie string
	for i := 0; i < boardSize+3; i++ {
		name := fmt.Sprintf("Lighthouse_%07d", i)
		if i < len(names) {
			name = names[i]
		}
		p, _ := a.account(name)
		if i == 0 {
			a.cfg.AdminUser = p.ID
			var err error
			if cookie, err = a.issue(p, "web"); err != nil {
				t.Fatal(err)
			}
		}
		cast := []string{"sol", "sol", "kiko", "guest_mango", "sumi", "guest_fox", "kite", "guest_pea", "guest_ice", "dash", "guest_bulk"}
		for j := 0; j < (37 - i); j++ {
			mode := "party"
			if j%3 == 1 {
				mode = "solo"
			}
			place := 2 + (j*i+3)%70
			if j < (29-i)/2 {
				place = 1
			}
			if _, err := a.db.Exec("INSERT INTO rounds VALUES(?,?,?,?,?,?,?)", id(16), p.ID, mode, place, (i+j+4)%10, a.sec()-int64(45000*j), cast[(j+i)%len(cast)]); err != nil {
				t.Fatal(err)
			}
		}
	}
	ui.StartTLS()
	defer ui.Close()
	py := os.Getenv("PK_TEST_PYTHON")
	if py == "" {
		py = "python3"
	}
	check := exec.Command(py, "ops/leaderboard_preview.py")
	check.Stdin = bytes.NewReader(encode(obj{"origin": ui.URL, "web": cookie}))
	out, err := check.CombinedOutput()
	if err != nil {
		t.Fatalf("%v\n%s", err, out)
	}
	t.Log(string(out))
}
