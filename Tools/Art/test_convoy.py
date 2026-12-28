"""Run the local four-seat proof with real Chrome file playback."""
from pathlib import Path
import json
from playwright.sync_api import sync_playwright
root=Path(__file__).resolve().parents[2]
folder=root/'Saved/QA/Roof322/Browser'
folder.mkdir(parents=True,exist_ok=True)
report=json.loads((root/'Proof/Validation/Island/Convoy322.json').read_text())
proof=report['clips']
address=(root/'Proof/Convoy.html').as_uri()
errors=[]
sizes=[(1440,940),(1920,1080),(1170,720),(920,790),(768,1024),(430,890),(375,812),(320,672)]
with sync_playwright() as p:
    browser=p.chromium.launch(channel='chrome',args=['--mute-audio','--disable-background-networking'],headless=True)
    page=browser.new_page()
    page.on('pageerror',lambda msg:errors.append(str(msg)))
    page.on('requestfailed',lambda request:errors.append(request.url) if 'ERR_ABORTED' not in (request.failure or '') else None)
    def ready():
        page.wait_for_function("reel.readyState>=2&&!reel.seeking&&reel.videoWidth==2560",timeout=8000)
    def frame(target):
        page.wait_for_function('expected=>!reel.seeking&&Math.abs(reel.currentTime*30-expected)<0.6',arg=target)
    page.goto(address+'#1/all/204')
    ready()
    frame(204)
    assert not errors,errors
    assert page.locator('#problem').is_hidden()
    assert page.locator('#rounds button').count()==len(proof['trips'])
    for w,h in sizes:
        page.set_viewport_size(dict(width=w,height=h))
        page.keyboard.press('0')
        page.evaluate('window.scrollTo(0,0)')
        page.evaluate('document.fonts.ready')
        info=page.evaluate("""()=>({width:document.documentElement.scrollWidth,height:document.documentElement.scrollHeight,
        clips:[...document.querySelectorAll('button,h1,header')].filter(el=>el.scrollWidth>el.clientWidth+2).map(el=>el.innerText),
        frame:document.querySelector('#frame').getBoundingClientRect().height})""")
        print(w,h,info)
        page.screenshot(path=folder/f'view{w}.png',full_page=True)
        assert info['width']<=w+1 and not info['clips'] and info['frame']>=160,info
        for i in range(5):
            page.locator('#seats button').nth(i).click()
            ready()
            assert f'/{["all","driver","front","left","right"][i]}/' in page.url
            assert page.locator('#seats button[aria-pressed="true"]').count()==1
        if w==1440:page.screenshot(path=folder/'side.png',full_page=True)
    page.set_viewport_size(dict(width=1350,height=800))
    for i,trip in enumerate(proof['trips']):
        page.locator('#rounds button').nth(i).click()
        ready()
        assert page.evaluate('reel.src').endswith(trip['name']+'.mp4')
        assert page.locator('#seats small').all_text_contents()==[a['name'] for a in trip['crew']]
        for j,k in enumerate([3,148,201,295]):
            page.locator('#marks button').nth(j).click()
            frame(k)
        page.locator('#back').click()
        frame(294)
        page.keyboard.press('ArrowRight')
        frame(295)
        page.locator('#toggle').click()
        page.wait_for_function('!reel.paused&&reel.currentTime>9.9')
        page.locator('#toggle').click()
        assert page.evaluate('reel.paused')
        page.locator('#pace').click()
        assert page.evaluate('reel.playbackRate') in (.5,1,2)
    for n in range(5):
        page.keyboard.press(str(n))
        assert page.evaluate("document.querySelector('#seats button:nth-child("+str(n+1)+")').getAttribute('aria-pressed')")=='true'
    page.locator('#expand').click()
    page.wait_for_function('!!document.fullscreenElement')
    page.keyboard.press('f')
    page.wait_for_function('!document.fullscreenElement')
    assert not errors,errors
    browser.close()
    print('Passed',len(sizes),'layouts,',len(proof['trips']),'replays, five camera choices, deep links, seeking, play/pause and fullscreen')
