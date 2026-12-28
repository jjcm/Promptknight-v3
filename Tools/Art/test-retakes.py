"""Exercise the same player the studio uses, including all three matched reels."""
from pathlib import Path
from playwright.sync_api import sync_playwright

root=Path(__file__).resolve().parents[2]
dest=root/'Saved/QA/Retakes'
dest.mkdir(parents=True,exist_ok=True)
with sync_playwright() as p:
    browser=p.chromium.launch(channel='chrome',headless=True,args=['--disable-background-networking','--mute-audio'])
    s=browser.new_page(reduced_motion='reduce')
    s.set_default_timeout(7000)
    errors=[]
    s.on('pageerror',lambda e:errors.append(str(e)))
    s.on('requestfailed',lambda r:errors.append(str(r.failure))if r.failure!='net::ERR_ABORTED' else None)
    s.goto((root/'Proof/Retakes.html').as_uri())
    s.evaluate('document.fonts.ready')
    def wait_film():
        s.wait_for_function("ready && v.readyState>=2 && !v.seeking && Math.abs(frame()-Number(bar.value))<=1")
        assert not errors,errors
    for w in (1440,1040,840,660,390,320):
        s.set_viewport_size(dict(width=w,height=960))
        for i,k in enumerate(('mango','biscuit','lagoon')):
            s.locator('#subjects button').nth(i).click()
            s.wait_for_function('s.key=="'+k+'"')
            wait_film()
            assert s.evaluate("document.documentElement.scrollWidth")<=w,w
            assert s.evaluate("v.videoWidth")==(3312 if k=='biscuit' else 2208)
            assert s.evaluate("v.videoHeight===864 && Math.round(60*v.duration)===614")
            assert s.locator('#labels strong.chosen').count()==1
            assert s.locator('#clips button').count()==7
            assert s.evaluate("Array.from(document.links).every(a=>a.href.startsWith('file:///'))")
            if i==0:
                s.screenshot(path=dest/f'{w}.png',full_page=True)
            s.locator('#clips button').nth(4).click()
            wait_film()
            assert s.input_value('#scrub')=='315'
            s.locator('#next').click()
            wait_film()
            assert s.input_value('#scrub')=='316'
            s.locator('#zoom').click()
            assert s.locator('canvas').is_visible()
            if w in (390,1440):s.screenshot(path=dest/f'{w}-{k}.png',full_page=True)
            s.locator('#back').click()
            wait_film()
            assert s.input_value('#scrub')=='315'
            s.locator('#zoom').click()
            assert not s.locator('canvas').is_visible()
        print(w,'all three films and layouts passed',flush=True)
    s.evaluate("document.activeElement.blur()")
    s.keyboard.press('ArrowLeft')
    wait_film()
    assert s.input_value('#scrub')=='314'
    s.locator('#loop').click()
    s.locator('#rate').click()
    assert s.evaluate("v.playbackRate===.5")
    s.locator('#play').click()
    s.wait_for_function('!v.paused && frame()>260 && frame()<307')
    s.locator('#play').click()
    s.locator('#loop').click()
    s.locator('#full').click()
    s.wait_for_function('!!document.fullscreenElement')
    s.locator('#full').click()
    s.wait_for_function('!document.fullscreenElement')
    assert not errors,errors
    browser.close()
    print('Single frame, speed, clip loop, playback and fullscreen passed')
