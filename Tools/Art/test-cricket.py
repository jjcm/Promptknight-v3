"""Exercise every local movie, cut, keyboard shortcut and cost control in Chrome."""
from pathlib import Path
import json,subprocess
from playwright.sync_api import sync_playwright

root=Path(__file__).resolve().parents[2]
page=root/'Proof/Cricket.html'
out=root/'Saved/QA/CricketViewer'
out.mkdir(exist_ok=True,parents=True)
with sync_playwright() as p:
    browser=p.chromium.launch(channel='chrome',headless=True)
    tab=browser.new_page(viewport=dict(width=1440,height=920),reduced_motion='reduce')
    errors=[]
    tab.on('pageerror',lambda x:errors.append(str(x)))
    tab.on('console',lambda msg:errors.append(msg.text) if msg.type=='error' else None)
    tab.set_default_timeout(5000)
    tab.goto(page.as_uri())
    def settled(frame=None):
        tab.wait_for_function("reel.readyState >= 2 && !reel.seeking")
        assert tab.evaluate('reel.videoWidth===1920 && reel.videoHeight===1080')
        if frame is not None:
            tab.wait_for_function("f=>Math.abs(reel.currentTime*60-f)<.55 && +seek.value===f",arg=frame)
    def check_size(size,label):
        w,h=size
        tab.set_viewport_size(dict(width=w,height=h))
        tab.evaluate('document.fonts.ready')
        tab.evaluate('window.scrollTo(0,0)')
        # Avoid repeated viewport tiles from the hardware video compositor.
        tab.set_viewport_size(dict(width=w,height=tab.evaluate("document.documentElement.scrollHeight")))
        tab.screenshot(path=out/f'{label}{w}.png',animations='disabled')
        tab.set_viewport_size(dict(width=w,height=h))
        assert tab.evaluate('document.documentElement.scrollWidth<=innerWidth'),w
        assert tab.evaluate("Array.from(document.querySelectorAll('button, .bar, .slider, .panel, aside')).every(b=>b.scrollWidth<=b.clientWidth+1)")
    def price(c,e):
        tab.evaluate("([a,b])=>{for(const [i,n] of [[count,a],[extra,b]]) {i.value=n;i.dispatchEvent(new Event('input'));}}",[c,e])
        return tab.locator('#dollars').inner_text()
    settled(0)
    assert tab.locator('#dollars').inner_text()=='$5.43'
    assert tab.locator('#price768').inner_text()=='$8.69'
    for size in [(1440,935),(1024,820),(768,1024),(390,844),(320,660)]:check_size(size,'green')
    assert price(42,1)=='$5.56'
    assert price(15,0)=='$1.94'
    assert '$0.06' in tab.locator('#remaining').inner_text()
    assert price(48,16)=='$7.76'
    assert tab.locator('#extra').input_value()=='12'
    assert price(1,0)=='$0.13'
    tab.click('#reset')
    assert tab.locator('#dollars').inner_text()=='$5.43'
    tab.set_viewport_size(dict(width=1440,height=950))
    tab.click('#cover')
    tab.wait_for_function('reel.currentTime>.12')
    tab.click('#toggle')
    tab.wait_for_function('reel.paused')
    tab.select_option('#rate','0.25')
    assert tab.evaluate('reel.playbackRate===.25')
    tab.locator('#chapters button').nth(4).click()
    settled(531)
    tab.click('#next')
    settled(532)
    tab.keyboard.press('ArrowLeft')
    settled(531)
    tab.click('#prev')
    settled(530)
    tab.keyboard.press('ArrowRight')
    settled(531)
    tab.click('h1')
    tab.keyboard.press('Space')
    tab.wait_for_function('!reel.paused')
    tab.keyboard.press('Space')
    tab.wait_for_function('reel.paused')
    for i,name in [(0,'cricket'),(4,'antennae'),(5,'blue'),(6,'puffer'),(1,'weapons'),(3,'fit'),(2,'sprint')]:
        tab.locator('#films button').nth(i).click()
        settled()
        if i:assert tab.url.endswith('#'+name)
        assert tab.evaluate('reel.playbackRate===.25')
        assert tab.evaluate('Math.round(reel.duration*60)===Number(seek.max)+1')
        data=page.parent/tab.get_attribute('#data','href')
        assert json.loads(data.read_bytes())
        path=page.parent/tab.get_attribute('#file','href')
        rate=subprocess.check_output(['ffprobe','-v','error','-select_streams','v:0','-show_entries','stream=avg_frame_rate,nb_frames','-of','json',str(path)])
        meta=json.loads(rate)['streams'][0]
        assert meta['avg_frame_rate']=='60/1'
        assert int(meta['nb_frames'])==dict(sprint=540,weapons=900).get(name,1420)
        if name=='sprint':frames=[0,180,360]
        elif name=='weapons':frames=[0,180,360,540,720]
        else:frames=[0,114,243,387,531,639,760,847,982,1192]
        for j,frame in enumerate(frames):
            tab.locator('#chapters button').nth(j).click()
            settled(frame)
            assert tab.locator('#chapters button').nth(j).get_attribute('aria-pressed')=='true'
        tab.locator('#seek').press("End")
        settled(int(meta['nb_frames'])-1)
        assert tab.is_disabled('#next')
        tab.locator('#seek').press("Home")
        settled(0)
        assert tab.is_disabled('#prev')
        print(name,meta['nb_frames'],'frames, all cuts and controls passed')
    check_size((1440,950),'stride')
    check_size((390,844),'stride')
    tab.goto(page.as_uri()+'#jump')
    settled(1279)
    tab.wait_for_function('sample.readyState>=2 && !sample.seeking && Math.floor(sample.currentTime*24)===39')
    tab.click('#next')
    settled(1280)
    tab.click('#match')
    settled(1279)
    check_size((1440,920),'jump')
    check_size((390,844),'jump')
    tab.goto(page.as_uri()+'#antennae')
    # Switching between clips with matched cuts preserves the current frame.
    settled(1279)
    assert 'Antennae.mp4' in tab.evaluate('reel.src')
    tab.locator('#chapters button').first.click()
    settled(0)
    tab.click('#toggle')
    tab.wait_for_function('reel.currentTime>.05')
    tab.locator('#films button').nth(5).click()
    tab.wait_for_function("!reel.paused && reel.currentTime>.12 && reel.src.endsWith('Chirp.mp4')")
    assert not errors,errors
    browser.close()
    print('All 7 reels, 58 cuts, frame stepping, cost controls and desktop to 320px checks passed.')
