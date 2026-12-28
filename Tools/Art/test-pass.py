"""Check every chapter and terrain control in the standalone pass replay."""

from pathlib import Path

from playwright.sync_api import sync_playwright

base = Path(__file__).resolve().parents[2]
page_path = base / "Proof/Pass.html"
for width, height in ((1440, 960), (390, 844), (980, 774), (320, 686)):
    with sync_playwright() as driver:
        browser = driver.chromium.launch(
            channel="chrome",
            headless=True,
            args=["--disable-background-networking", "--mute-audio"],
        )
        s = browser.new_page(
            reduced_motion="reduce", viewport={"width": width, "height": height}
        )
        s.set_default_timeout(8000)
        fails = []
        s.on("pageerror", lambda e, fails=fails: fails.append(str(e)))
        s.on(
            "requestfailed",
            lambda r, fails=fails: (
                fails.append((r.url.split("/")[-1], r.failure))
                if r.failure != "net::ERR_ABORTED"
                else None
            ),
        )
        s.goto(page_path.as_uri() + "#slide")
        s.wait_for_function("v.readyState>=2&&!v.seeking&&current===T.slide")
        s.evaluate("document.fonts.ready")
        assert s.locator("#c").get_attribute("class") == "active"
        assert s.locator("#w").get_attribute("class") == "active"
        assert s.evaluate(
            "v.videoWidth===1600&&Math.abs(v.duration-run.frames/fps)<1/fps"
        )
        assert s.evaluate("Array.from(document.images).every(i=>i.naturalWidth>0)")
        assert s.evaluate(
            "Array.from(document.links).every(a=>a.href.startsWith('file:'))"
        )
        assert s.evaluate("document.documentElement.scrollWidth<=innerWidth")
        assert not s.evaluate(
            "[...document.querySelectorAll('button,.stages,.frame')].some(k=>k.scrollWidth>k.clientWidth+1)"
        )
        s.screenshot(path=base / "Saved/QA" / f"pass-{width}.png", full_page=True)
        s.locator("#next").click()
        s.wait_for_function("!v.seeking&&current===T.slide+1")
        assert not s.locator("#c").get_attribute("class")
        s.locator("#prev").click()
        s.wait_for_function("!v.seeking&&current===T.slide")
        assert s.locator("#c").get_attribute("class") == "active"
        controls = s.locator("#chapters button")
        assert controls.count() == 9
        for i in range(controls.count()):
            controls.nth(i).click()
            s.wait_for_function("i=>!v.seeking&&current===T[chapters[i][0]]", arg=i)
            assert controls.nth(i).get_attribute("aria-current") == "true"
            assert s.locator("#caption").inner_text()
        for chapter, up in [("climb", True), ("slide", False)]:
            s.locator("#go-" + chapter).click()
            s.locator("#chart").scroll_into_view_if_needed()
            box = s.locator("#chart").bounding_box()
            x, y = box["x"], box["y"] + box["height"] * 0.45
            s.mouse.move(x + box["width"] * 0.2, y)
            s.mouse.down()
            s.mouse.move(x + box["width"] * 0.5, y, steps=5)
            s.mouse.up()
            s.wait_for_function("!v.seeking&&Math.abs(tape[current][0]-71)<1.3")
            assert s.evaluate("current<T.crest") == up
            s.locator("#chart").press("ArrowLeft")
            s.wait_for_function("!v.seeking&&Math.abs(tape[current][0]-68)<1.7")
        s.locator("#rate").select_option(value="0.5")
        assert s.evaluate("v.playbackRate===.5")
        start = s.evaluate("current")
        s.locator("#toggle").click()
        s.wait_for_function("first=>current>first+4&&!v.paused", arg=start)
        s.locator("#toggle").click()
        assert s.evaluate("v.paused")
        s.locator("#split").press("Home")
        assert s.evaluate(
            "getComputedStyle($('photo')).getPropertyValue('--lineX')==='0%'"
        )
        s.locator("#split").press("End")
        assert s.evaluate(
            "getComputedStyle($('photo')).getPropertyValue('--lineX')==='100%'"
        )
        assert not fails, fails
        browser.close()
        print(
            width,
            "px, all chapters, one-frame crouch, profile, speed and comparison OK",
        )
