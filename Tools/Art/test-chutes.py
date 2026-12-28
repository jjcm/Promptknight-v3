"""Check the offline player, the matched views, each cue, and the contact comparison."""

from pathlib import Path
from urllib.parse import unquote

from playwright.sync_api import sync_playwright

base = Path(__file__).resolve().parents[2]
site = (base / "Proof/Chutes.html").as_uri()
out = base / "Saved/QA/ChuteCheck"
out.mkdir(parents=True, exist_ok=True)
with sync_playwright() as pw:
    browser = pw.chromium.launch(
        channel="chrome",
        headless=True,
        args=["--disable-background-networking", "--mute-audio"],
    )
    page = browser.new_page(viewport={"width": 1400, "height": 936})
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.on(
        "requestfailed",
        lambda r: errors.append(r.url) if r.failure != "net::ERR_ABORTED" else None,
    )
    page.goto(site)
    page.evaluate("document.fonts.ready")
    page.wait_for_function("document.getElementById('film').readyState>=2")
    for url in page.locator("a").evaluate_all("a=>a.map(x=>x.href)"):
        assert Path(unquote(url[7:]).split("#")[0]).exists(), url

    def at(f):
        page.wait_for_function(
            "(n)=>{const m=document.querySelector('video:not([hidden])');return m.readyState>=2 && m.paused && !m.seeking && Math.abs(m.currentTime*30-n)<.10 && +document.querySelector('#seek').value===n;}",
            arg=f,
        )

    for frame in (29, 77, 284, 428):
        page.locator(f'[data-t="{frame}"]').click()
        at(frame)
    page.locator('[data-t="77"]').click()
    at(77)
    page.screenshot(path=out / "wide.jpg", quality=95)
    page.click("#sumi")
    at(77)
    page.keyboard.press("ArrowRight")
    at(78)
    page.click("#prev")
    at(77)
    page.select_option("#rate", ".5")
    page.click("#play")
    page.wait_for_function("+document.querySelector('#seek').value>81")
    page.click("#pair")
    page.wait_for_function(
        "!document.querySelector('#film').paused && document.querySelector('#orbit').paused"
    )
    page.click("#play")
    assert page.eval_on_selector("#film", "v=>v.playbackRate===.5 && v.paused")
    for key in ("boots", "paws", "arms", "lens"):
        page.click(f'[data-id="{key}"]')
        page.wait_for_function(
            "[...document.querySelectorAll('#compare img')].every(i=>i.complete && i.naturalWidth>0)"
        )
    page.locator("#split").press("Home")
    assert (
        page.locator("#compare").evaluate("e=>e.style.getPropertyValue('--cut')")
        == "0%"
    )
    page.locator("#split").press("End")
    assert (
        page.locator("#compare").evaluate("e=>e.style.getPropertyValue('--cut')")
        == "100%"
    )
    for width in [1600, 1280, 1141, 1024, 768, 640, 450, 412, 375, 320]:
        page.set_viewport_size({"width": width, "height": 856})
        page.evaluate("scrollTo(0,0)")
        assert page.evaluate("document.documentElement.scrollWidth<=innerWidth+1"), (
            width
        )
        if width == 375:
            page.screenshot(path=out / "phone.jpg", quality=95, full_page=True)
    page.goto(site + "?jump#paws")
    page.wait_for_function(
        "document.querySelector('[data-id=paws]').getAttribute('aria-pressed')==='true'"
    )
    assert not errors, errors
    print(
        "Two media sources, timestamps, keyboard step, rate, four contact overlays and ten widths OK."
    )
    browser.close()
