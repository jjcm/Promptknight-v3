"""Make sure pausing the reel opens the exact edit in the two-camera viewer."""

from pathlib import Path
from playwright.sync_api import sync_playwright
import sys

path = Path("Proof").resolve()
dest = Path("Saved/QA/Performance")
dest.mkdir(parents=True, exist_ok=True)
with sync_playwright() as ctx:
    driver = ctx.chromium.launch(
        headless=True,
        channel="chrome",
        args=["--mute-audio", "--disable-background-networking"],
    )
    a = driver.new_page()
    b = driver.new_page(viewport=dict(width=1400, height=987))
    problems = []
    a.on("pageerror", lambda e: problems.append(str(e)))
    b.on("pageerror", lambda e: problems.append(str(e)))
    a.goto((path / "Performance.html").as_uri())
    a.wait_for_function("movie.readyState>1 && !movie.seeking")
    cases = [
        (k, v)
        for k, v in [
            ("sumi/reload_smg", 51),
            ("sol/run/2", 35),
            ("dash/reload_pistol", 27),
            ("kiko/fire_shotgun", 53),
            ("kite/win", 35),
        ]
    ]
    for key, amount in cases:
        a.goto((path / "Performance.html").as_uri() + "#" + key)
        a.wait_for_function(
            'k=>role.key==k.split("/")[0]&&shot.clip==k.split("/")[1]', arg=key
        )
        a.evaluate("offset=>jump(shot.frame+offset)", amount)
        a.wait_for_function("movie.readyState>1 && !movie.seeking")
        for el in ["source", "compare"] if "--both" in sys.argv else ["source"]:
            target = a.locator("#" + el).evaluate("e=>e.href")
            pin = int(target.split("/f")[-1])
            b.goto(target)
            if el == "source":
                b.wait_for_function(
                    'k=>ready && !video.seeking && video.readyState>=2 && record.skin===k.split("/")[0] && shot.clip===k.split("/")[1] && edit.source===record.source && gameFrame===+k.split("/")[2]',
                    arg="/".join(key.split("/")[:2] + [str(pin)]),
                    timeout=15000,
                )
                assert b.evaluate(
                    "video.paused && !playing && desired===match(gameFrame) && rawFrame===desired"
                )
                assert b.evaluate(
                    "Math.abs(video.currentTime*60-(shot.start+gameFrame))<.55"
                )
            else:
                b.wait_for_function(
                    "k=>now.key===k&&player.readyState>=2&&!player.seeking&&!pending",
                    arg=key.split("/")[0],
                    timeout=15000,
                )
                assert b.evaluate(
                    "f=>Math.abs(player.currentTime*60-active[at].start-f)<.55&&player.paused",
                    pin,
                )
            if key.startswith("sumi"):
                b.screenshot(path=dest / (el + "-smg.png"))
            print(el, key, pin, flush=True)
    driver.close()
    assert not problems, problems
