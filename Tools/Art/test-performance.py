"""Review every shot marker, local resource and player control in an isolated browser."""

from pathlib import Path
from playwright.sync_api import sync_playwright
import sys
import json

root = Path("Saved/QA/Performance")
root.mkdir(exist_ok=True, parents=True)
url = Path("Proof/Performance.html").resolve().as_uri()
data = json.load(open("Proof/Validation/Debut.json"))
with sync_playwright() as ctx:
    browser = ctx.chromium.launch(
        channel="chrome",
        headless=True,
        args=["--mute-audio", "--disable-background-networking"],
    )
    p = browser.new_page(viewport=dict(width=1440, height=965))
    errors = []
    p.on("pageerror", lambda ex: errors.append(str(ex)))
    p.on(
        "requestfailed",
        lambda r: (
            errors.append((r.url, r.failure)) if not r.url.endswith("mp4") else None
        ),
    )
    p.goto(url)

    def ready():
        p.wait_for_function("movie.readyState>=2 && !movie.seeking", timeout=15000)
        assert not errors, errors
        assert abs(p.evaluate("movie.currentTime*60-frame")) < 1.0

    ready()
    p.evaluate("document.fonts.ready")
    p.screenshot(path=root / "desktop.png", full_page=True)
    p.locator("#play").click()
    p.wait_for_function("frame>8")
    p.locator("#play").click()
    p.locator("#toggleLoop").click()
    p.locator("#speed").click()
    p.locator("#sound").click()
    assert p.evaluate(
        "movie.paused && loop===1 && movie.playbackRate===.5 && movie.muted"
    )
    p.keyboard.press("2")
    ready()
    p.screenshot(path=root / "sumi.png")
    p.locator("#prev").click()
    ready()
    assert p.evaluate("frame===shot.frame+shot.frames-1")
    p.locator("#nextFrame").click()
    ready()
    assert p.evaluate("frame===shot.frame")
    p.locator("#toggleLoop").click()
    p.keyboard.press("ArrowLeft")
    ready()
    assert p.evaluate("frame===role.frame+role.frames-1")
    p.locator("#toggleLoop").click()
    p.keyboard.press("ArrowRight")
    ready()
    assert p.evaluate("role.key==='dash' && frame===shot.frame")
    for idx, row in enumerate(data["cast"]):
        p.locator("#cast button").nth(idx).click()
        ready()
        assert p.evaluate("role.name") == row["name"]
        assert p.locator("#cast button[aria-current=true]").count() == 1
        for j, take in enumerate(row["shots"]):
            p.locator("#shots button").nth(j).click()
            ready()
            assert p.evaluate("frame") == take["frame"]
            assert p.locator("#shots button[aria-current=true]").count() == 1
            if take.get("source"):
                assert (
                    p.locator("#source")
                    .get_attribute("href")
                    .startswith(
                        "Capture.html#" + row["key"] + "/" + take["clip"] + "/f"
                    )
                )
        for link in p.evaluate(
            'Array.from(document.links,e=>e.getAttribute("href")).filter(Boolean)'
        ):
            if link.startswith("#"):
                assert p.locator(link).count() == 1
                continue
            path = link.split("#")[0]
            if path.startswith("file:"):
                from urllib.parse import unquote, urlsplit

                dest = Path(unquote(urlsplit(path).path))
            else:
                dest = Path("Proof") / path
            assert dest.is_file(), link
    p.goto(url+"#expressions")
    p.wait_for_function("faces.readyState>=1 && faces.paused && !swapping")
    p.locator("#blinkWin").click()
    p.locator("#blinkNext").click()
    p.keyboard.press("ArrowRight")
    p.wait_for_function("atFace===193 && !faces.seeking")
    p.locator("#blinkRate").click()
    for target, name in [("takeTwo","Kiko"), ("takeThree","Take")]:
        p.locator("#"+target).click()
        p.wait_for_function("!swapping && !faces.seeking && faces.readyState>=2")
        assert p.evaluate("faces.src").endswith(name+".mp4")
        assert p.evaluate("faces.paused && faces.playbackRate===.5 && Math.abs(faces.currentTime*60-193)<1")
        p.locator("#expressions").screenshot(path=root / (name+".png"))
    p.locator("#blinkPlay").click()
    p.wait_for_function("atFace>202 && !faces.paused && movie.paused")
    p.locator("#blinkPlay").click()
    p.locator("#blinkIdle").click()
    p.wait_for_function("atFace===0 && faces.paused")
    p.locator("#blinkPrev").click()
    p.wait_for_function("atFace===419 && !faces.seeking")
    p.locator("#takeFix").click()
    p.wait_for_function("!swapping && !faces.seeking && faces.readyState>=2 && atFace===648")
    assert p.evaluate("faces.src").endswith("Recovery.mp4")
    assert p.evaluate("dial.max==='648' && Math.abs(faces.currentTime*60-648)<1")
    p.locator("#blinkNext").click()
    p.wait_for_function("atFace===0 && !faces.seeking")
    for label, start in [('blinkSprint',195),('blinkAim',300),('blinkWin',420)]:
        p.locator("#"+label).click()
        p.wait_for_function(f"atFace==={start} && !faces.seeking")
        assert p.locator("#"+label).get_attribute("aria-current")=="true"
    p.locator("#expressions").screenshot(path=root/"Recovery.png")
    for label, name, slug in [('takeSailor','Sailor','sailor'),('takeLifeguard','Lifeguard','lifeguard')]:
        p.locator("#"+label).click()
        p.wait_for_function("!swapping && !faces.seeking && faces.readyState>=2 && atFace===420")
        assert p.evaluate("faces.src").endswith(name+".mp4")
        assert p.evaluate("location.hash")=="#expressions/"+slug
        assert p.evaluate("Math.round(faces.duration*60)===649 && faces.playbackRate===.5")
        p.locator("#expressions").screenshot(path=root/(name+".png"))
    p.locator("#takeHands").click()
    p.wait_for_function("!swapping && !faces.seeking && faces.readyState>=2 && atFace===0")
    assert p.evaluate("dial.max==='973' && Math.round(faces.duration*60)===974")
    for label, start in [('blinkSprint',180),('blinkAim',469),('blinkWin',720)]:
        p.locator("#"+label).click()
        p.wait_for_function(f"atFace==={start} && !faces.seeking")
        assert p.locator("#"+label).get_attribute("aria-current")=="true"
    assert "Landings" in p.locator("#blinkWin").inner_text()
    p.locator("#expressions").screenshot(path=root/"Contact.png")
    p.locator("#takeTwo").click()
    p.wait_for_function("atFace===191 && !swapping && !faces.seeking")
    assert p.locator("#blinkAim").is_hidden()
    p.goto(url+"#expressions/hands")
    p.wait_for_function("cutName==='Contact' && !swapping && !faces.seeking && atFace===720")
    p.reload()
    p.wait_for_function("cutName==='Contact' && !swapping && !faces.seeking && atFace===0")
    assert p.evaluate("faces.src").endswith("Contact.mp4")
    p.locator("#takeTurns").click()
    p.wait_for_function("cutName==='Footwork' && !swapping && !faces.seeking && faces.readyState>=2")
    assert p.evaluate("dial.max==='1199' && Math.round(faces.duration*60)===1200")
    assert p.evaluate("location.hash")=="#expressions/footwork"
    p.locator("#blinkAim").click()
    p.wait_for_function("atFace===600 && !faces.seeking")
    p.locator("#expressions").screenshot(path=root/"Footwork.png")
    p.locator("#takeCurls").click()
    p.wait_for_function("cutName==='Curls' && !swapping && !faces.seeking && faces.readyState>=2")
    assert p.evaluate("dial.max==='959' && Math.round(faces.duration*60)===960")
    assert p.evaluate("location.hash")=="#expressions/tentacles"
    p.locator("#blinkSprint").click()
    p.wait_for_function("atFace===240 && !faces.seeking")
    p.locator("#expressions").screenshot(path=root/"Tentacles.png")
    p.locator("#takeDetails").click()
    p.wait_for_function("cutName==='Details' && !swapping && !faces.seeking && faces.readyState>=2")
    assert p.evaluate("dial.max==='959' && Math.round(faces.duration*60)===960")
    assert p.evaluate("location.hash")=="#expressions/detail"
    for cue,frame in zip(['Idle','Sprint','Aim','Win','Extra'],[0,210,422,619,785]):
        p.locator("#blink"+cue).click()
        p.wait_for_function(f"atFace==={frame} && !faces.seeking")
    p.locator("#expressions").screenshot(path=root/"Detail.png")
    p.locator("#takeHands").click()
    p.wait_for_function("cutName==='Contact' && !swapping && !faces.seeking && atFace===0")
    p.locator("#takeTurns").click()
    p.wait_for_function("cutName==='Footwork' && !swapping && !faces.seeking && atFace===600")
    p.locator("#takeThree").click()
    p.wait_for_function("cutName==='Take' && !swapping && !faces.seeking")
    p.locator("#cast button").nth(0).click()
    p.keyboard.press("[")
    ready()
    assert p.evaluate("role===roles[roles.length-1]")
    p.keyboard.press("]")
    ready()
    assert p.evaluate("role===roles[0]")
    for i in range(10):
        p.locator("#next").click()
        p.wait_for_function(
            'document.getElementById("frame").naturalWidth>0', timeout=5000
        )
    p.goto(url + "#sumi/reload_smg")
    p.wait_for_function("shot.clip==='reload_smg'")
    ready()
    for w, h in [
        (1280, 800),
        (1160, 812),
        (998, 880),
        (740, 960),
        (414, 912),
        (390, 844),
        (330, 730),
    ]:
        p.set_viewport_size(dict(width=w, height=h))
        p.evaluate("window.scrollTo(0,0)")
        p.wait_for_timeout(140)
        print(
            w,
            p.evaluate("document.documentElement.scrollWidth"),
            p.locator("#actor").inner_text(),
            flush=True,
        )
        p.screenshot(path=root / (str(w) + ".png"), full_page=w == 390)
        assert p.evaluate("document.documentElement.scrollWidth<=innerWidth+1")
        for r in data["cast"]:
            p.evaluate("i=>jump(i)", r["frame"])
            assert p.evaluate("document.documentElement.scrollWidth<=innerWidth+1"), r[
                "name"
            ]
    assert not errors, errors
    print("Every frame marker, transport, GLB and local link passed")
    browser.close()
