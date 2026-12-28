"""Verify the recorded hill transits and chalet run, controls, speed readout and offline access."""
from pathlib import Path
from playwright.sync_api import sync_playwright

root=Path(__file__).resolve().parents[2]
url=(root/'Proof/Hills.html').as_uri()
destination=root/'Saved/QA'
with sync_playwright() as driver:
    browser=driver.chromium.launch(channel='chrome',headless=True,args=['--disable-background-networking','--mute-audio'])
    s=browser.new_page(reduced_motion='reduce',viewport={'width':1440,'height':960})
    s.set_default_timeout(6400)
    faults=[]
    s.on('pageerror',lambda e:faults.append(str(e)))
    s.on('requestfailed',lambda r:faults.append((r.url.split('/')[-1],r.failure)) if r.failure!='net::ERR_ABORTED' else None)
    s.goto(url+'#slide')
    s.wait_for_function('movie.readyState>=2')
    assert s.locator('#down').get_attribute('aria-pressed')=='true'
    assert s.locator('#regions tr').count()==8
    if s.evaluate('Boolean(data.starts)'):
        assert s.locator('#starts tr').count()==4 and s.locator('#runs').is_visible()
        assert s.evaluate("data.starts.entry.every(r=>r.completed===r.runs&&!r.stallTicks)")
        assert s.evaluate("data.starts.entry.reduce((n,r)=>n+r.runs,0)===data.starts.all.runs")
    assert s.evaluate("Array.from(document.links).every(a=>a.href.startsWith('file:'))")
    for width in (1440,1024,921,900,631,600,390,320):
        s.set_viewport_size(dict(width=width,height=960))
        for name in ('up','down','trip'):
            s.locator('#'+name).click()
            s.wait_for_function('movie.readyState>=2&&Math.abs(movie.duration-f.seconds)<.06')
            assert s.evaluate("document.documentElement.scrollWidth<=innerWidth"),width
            assert s.locator('#clip').get_attribute('href').endswith('.mp4')
            assert s.locator('#courseInfo').is_visible()==(name=='trip')
            if name=='trip':
                for index,label in enumerate(('Chalet','Chest','Board','Climb','Brake','Exit','Slide','Stand')):
                    button=s.locator('#marks button').nth(index)
                    assert button.inner_text()==label
                    button.click()
                    s.wait_for_function('i=>!movie.seeking && Math.abs(movie.currentTime*f.fps-Number(id("marks").children[i].dataset.at))<.08',arg=index)
                    assert s.locator('#marks button.current').inner_text()==label
                    assert s.evaluate('document.documentElement.scrollWidth<=innerWidth'),(width,label)
                    assert s.locator('#state').inner_text().strip()
                    if label in ('Exit','Slide','Brake','Climb'):
                        assert {'Exit':'E','Slide':'C','Brake':'Space','Climb':'W'}[label] in s.locator('#input').inner_text()
                for key in ('chest','board','start','end','exit','drive'):
                    s.evaluate('key=>jump(f[key])',key)
                    s.wait_for_function('key=>!movie.seeking&&Math.abs(movie.currentTime*f.fps-f[key])<.08',arg=key)
                    assert s.evaluate('key=>+speed.textContent===+f.samples[f[key]][2].toFixed(1)',key)
                    if key in ('chest','board','exit'):
                        assert 'E' in s.locator('#input').inner_text()
            else:
                s.locator('#marks button').nth(1).click()
                s.wait_for_function("!movie.seeking && movie.currentTime>1 && +speed.textContent>1")
                state=s.locator('#state').inner_text().lower()
                assert state==('driving' if name=='up' else 'sliding'),state
            if width in (1440,390):
                s.screenshot(path=destination/('hills-%d-%s.png'%(width,name)),full_page=True)
            s.locator('#seek').focus()
            s.keyboard.press('End')
            s.wait_for_function('movie.currentTime > movie.duration-.12 && !movie.seeking')
            if name!='up':assert s.locator('#state').inner_text().lower()==('running' if name=='down' else 'level ground')
            s.locator('#marks button').first.click()
            s.wait_for_function('movie.currentTime < 2 && !movie.seeking')
            t=s.evaluate('movie.currentTime')
            s.keyboard.press('ArrowRight')
            s.wait_for_function('(t)=>movie.currentTime>t+.012',arg=t)
            assert not faults,faults
    s.goto('about:blank')
    s.goto(url+'#chalet')
    s.wait_for_function('movie.readyState>=2 && mode===2')
    assert s.evaluate('scrollY===0')
    s.evaluate('movie.play()')
    s.wait_for_function('movie.currentTime>1.1')
    assert 'Hills.html#chalet' in s.url and not faults
    browser.close()
    print('Passed 8 widths, three films, eight chapters, seek, telemetry, deep link, playback and keyboard')
