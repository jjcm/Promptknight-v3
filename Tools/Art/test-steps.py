"""Exercise the assembled film study via local files, online access disabled."""
from pathlib import Path
from playwright.sync_api import sync_playwright

url = Path("Proof/Steps.html").resolve().as_uri()
dest = Path("Saved/QA/StepScreen")
dest.mkdir(exist_ok=True)
with sync_playwright() as p:
    b = p.chromium.launch(channel="chrome", headless=True, args=["--disable-background-networking", "--mute-audio"])
    s = b.new_page(reduced_motion="reduce", viewport={"width": 1440, "height": 1060})
    s.context.set_offline(True)
    errors = []
    s.on("pageerror", lambda err: errors.append(str(err)))
    s.goto(url+"#pearl/swing/33")
    s.evaluate("document.fonts.ready")
    for w, h in [(1440, 1060), (768, 990), (390, 844), (320, 740)]:
        s.set_viewport_size({"width": w, "height": h})
        s.wait_for_function("clip.readyState>=2 && !clip.seeking && Math.abs(clip.currentTime-32.2/24)<.012")
        assert s.locator("#frame").inner_text() == "033"
        assert s.evaluate("document.documentElement.scrollWidth<=window.innerWidth"), w
        s.screenshot(path=dest/f"{w}.png", full_page=True)
    s.set_viewport_size({"width": 1340, "height": 810})
    s.locator("#next").click()
    assert s.locator("#frame").inner_text() == "034"
    s.keyboard.press("ArrowLeft")
    assert s.locator("#frame").inner_text() == "033"
    s.locator('[data-speed=".5"]').click()
    assert s.evaluate("clip.playbackRate==.5")
    s.locator("#play").click()
    s.wait_for_function("clip.currentTime>1.55 && !clip.paused")
    s.locator("#play").click()
    assert s.evaluate("clip.paused")
    n = 0
    for button in s.locator("#cast button").all():
        button.click()
        assert button.get_attribute("aria-pressed") == "true"
        for option in s.locator("#take option").all():
            name = option.get_attribute("value")
            s.locator("#take").select_option(name)
            s.wait_for_function("clip.readyState>=2 && !clip.seeking")
            assert s.evaluate("clip.videoWidth==1536 && clip.videoHeight==432 && Math.abs(clip.duration-124/24)<.002")
            assert s.evaluate("document.getElementById('failure').hidden")
            assert s.evaluate("clip.paused && clip.playbackRate==.5")
            s.locator("#scrub").press("End")
            s.wait_for_function("!clip.seeking && clip.currentTime>5.1")
            assert s.locator("#frame").inner_text() == "124"
            n += 1
    assert n in (35, 79, 123, 165, 205, 247, 289) and not errors, (n, errors)
    for button in s.locator('#cast button[data-whole]').all():
        button.click()
        link = s.locator("#screen")
        assert link.get_attribute('href') == s.locator('#watch').get_attribute('href')
        assert (Path('Proof') / link.get_attribute('href')).is_file()
        assert 'nan' not in s.locator('#where').inner_text().lower()
        if button.get_attribute("data-key") == "coral":
            assert s.locator("#wider").is_visible()
            assert (Path("Proof") / s.locator("#alternate").get_attribute("href")).is_file()
        else:
            assert not s.locator("#wider").is_visible()
    if n >= 205:
        for name in ("swing", "run", "walk", "left", "right"):
            s.locator('#cast button[data-key="shell"]').click()
            s.locator("#take").select_option(name)
            s.wait_for_function("clip.readyState>=2 && !clip.seeking")
            s.locator("#scrub").press("End")
            s.wait_for_function("!clip.seeking && clip.currentTime>5.1")
            s.locator("#retry").click()
            s.wait_for_function("clip.readyState>=2 && !clip.seeking && clip.currentTime>5.1")
            assert s.url.endswith("#shell/" + name + "/124/retry"), s.url
            assert s.evaluate("clip.currentSrc.includes('shell-retry-') && clip.paused")
            assert "RETAKE" in s.locator("#rightShot").inner_text().upper()
            assert "nan" not in s.locator("#note").inner_text().lower()
            s.locator("#retry").click()
            s.wait_for_function("clip.readyState>=2 && !clip.seeking && clip.currentTime>5.1")
            assert not s.evaluate("clip.currentSrc.includes('shell-retry-')")
        s.goto(url+"#shell/swing/71/retry")
        s.wait_for_function("clip.currentSrc.includes('shell-retry-swing') && !clip.seeking && Math.abs(clip.currentTime-70.2/24)<.012")
        for w in (1440, 768, 390, 320):
            s.set_viewport_size({"width": w, "height": 970})
            assert s.evaluate("document.documentElement.scrollWidth<=window.innerWidth"), w
            s.screenshot(path=dest / f"retry{w}.png", full_page=True)
        print("All five selected body retakes played. Reload, frame and mode switches passed.")
    if n >= 247:
        s.goto(url+"#jade/fall/62/retry")
        s.wait_for_function("clip.currentSrc.includes('jade-retry-fall') && !clip.seeking && Math.abs(clip.currentTime-61.2/24)<.012")
        assert s.locator("#retry").get_attribute("aria-pressed") == "true"
        s.locator("#retry").click()
        s.wait_for_function("clip.currentSrc.includes('jade-fall') && !clip.seeking && Math.abs(clip.currentTime-61.2/24)<.012")
        print("Jadeflow retake and first take kept the same frame.")
    if n >= 289:
        for action in ("glide", "stop", "sprint", "down"):
            s.goto(url + "#spike/" + action + "/83/retry")
            s.wait_for_function("clip.currentSrc.includes('spike-retry-"+action+"') && !clip.seeking && Math.abs(clip.currentTime-82.2/24)<.012")
            assert s.locator("#retry").get_attribute("aria-pressed") == "true"
        print("Spike Cap selections played, including glide's second reshoot.")
    assert not errors, errors
    print("All", n, "synchronized pairs seek and play offline. Four widths passed.")
    b.close()
