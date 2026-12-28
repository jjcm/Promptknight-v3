"""Verify keyboard, gallery, measurements and actual file media at phone and desktop widths."""
from pathlib import Path
import sys
from playwright.sync_api import sync_playwright

url=Path('Proof/Island.html').resolve().as_uri()
dest=Path('Saved/QA')/(sys.argv[1] if len(sys.argv)>1 else 'Atlas')
dest.mkdir(exist_ok=True,parents=True)
with sync_playwright() as driver:
    browser=driver.chromium.launch(channel='chrome',headless=True,args=['--disable-background-networking','--mute-audio'])
    s=browser.new_page(reduced_motion='reduce')
    s.set_default_timeout(4800)
    issues=[]
    s.on('pageerror',lambda e:issues.append(str(e)))
    s.on('requestfailed',lambda r:issues.append((r.url.split('/')[-1],r.failure)) if r.failure!='net::ERR_ABORTED' else None)
    s.goto(url)
    s.evaluate('document.fonts.ready')
    def fit():
        s.evaluate("Promise.all([...document.images].map(i=>i.decode()))")
        assert not issues,issues
        assert s.evaluate("document.documentElement.scrollWidth<=innerWidth"),s.viewport_size
        assert s.evaluate("Array.from(document.links).every(a=>a.href.startsWith('file:'))")
    for w,h in [(1440,980),(1024,860),(840,1024),(640,850),(390,800),(320,680)]:
        s.set_viewport_size(dict(width=w,height=h))
        s.locator('[data-layer=towns]').click()
        s.select_option('#place','0')
        s.evaluate('scrollTo(0,0)')
        fit()
        s.screenshot(path=dest/f'{w}.png',full_page=True)
        for layer,count in [('towns',10),('bridges',14),('shore',22),('routes',12)]:
            s.locator('[data-layer='+layer+']').click()
            assert s.locator('#place option').count()==count
            for i in (range(count) if w==1440 else [count-1]):
                s.select_option('#place',str(i))
                if layer=='bridges':
                    key=s.evaluate('guide.bridges[selected].name')
                    assert s.get_attribute('#near a','href')=='Walks.html#'+key
                    assert (Path('Proof/Walks')/(key+'.mp4')).is_file()
                fit()
            s.locator('#next').click()
            assert s.input_value('#place')=='0'
            if layer=='bridges':
                assert s.locator('#climate').is_visible()
                for x in ('0','60','120'):
                    s.locator('#meter').fill(x)
                    assert s.locator('#percent span').count()>0
                    assert s.evaluate("Array.from(document.querySelectorAll('#percent span'),e=>parseInt(e.innerText.split(' ').pop())).reduce((a,b)=>a+b)===100")
                    assert s.locator('#lines circle').count()==1
                    fit()
                assert s.locator('#atM').inner_text()=='+240 m'
            else:
                assert not s.locator('#climate').is_visible()
            if layer=='routes':
                s.locator('#scrub').fill('930')
                s.locator('#go').click()
                s.locator('#go').click()
                assert s.locator('#routes button').count()==count
            else:
                s.locator('#zoom').click()
                assert s.locator('dialog').is_visible()
                s.keyboard.press('ArrowRight')
                fit()
                s.keyboard.press('Escape')
                assert not s.locator('dialog').is_visible()
            if w in (1440,390):s.locator('.dashboard').screenshot(path=dest/f'{w}-{layer}.png')
        s.locator('#detail').click()
        fit()
        s.locator('#detail').click()
        s.locator('[data-display=tiled]').click()
        assert 'Repeat' in s.get_attribute('#bed','src')
        s.locator('[data-display=real]').click()
        s.locator('#biomes button').nth(2).click()
        s.locator('#bedZoom').click()
        s.keyboard.press('ArrowLeft')
        s.keyboard.press('Escape')
        fit()
        for key,values in [('Strike',[160,70,0]),('Chest',[None,None]),('Arms',[160,70,0]),
                           ('Dash',[160,70,0]),('Loft',[190,100,10,0,0,0])]:
            s.locator(f'[data-film={key}]').click()
            s.wait_for_function("(k)=>movie.readyState>1 && movie.currentSrc.endsWith('/'+k+'.mp4')",arg=key)
            assert s.evaluate("movie.duration>2 && movie.videoWidth==1920 && movie.videoHeight==1080")
            assert s.evaluate("movie.error===null")
            ticks=s.locator('#impactRail button')
            assert ticks.count()==len(values)
            for i in (list(range(len(values)))+[0] if w==1440 else [len(values)-1,1]):
                tick=ticks.nth(i)
                frame=int(tick.get_attribute('data-frame'))
                tick.click()
                s.wait_for_function("f=>movie.paused&&!movie.seeking&&Math.floor(movie.currentTime*60)===f",arg=frame)
                assert tick.get_attribute('aria-pressed')=='true'
                hp=values[i]
                assert s.locator('#integrity').is_visible()==(hp is not None)
                if hp is not None:
                    assert s.inner_text('#condition')==(f'{hp} / {values[0]} HP' if hp else 'Broken')
                if key=='Loft' and i==1:
                    s.locator('#workshop').screenshot(path=dest/f'Loft{w}.png')
            fit()
        # Seek via playback controls, away from the buttons, then cross a
        # damage event in real time. The gauge must track pause and rewind.
        s.evaluate("movie.currentTime=.10")
        s.wait_for_function("()=>!movie.seeking && el('condition').textContent==='190 / 190 HP'")
        s.evaluate("movie.play()")
        s.wait_for_function("()=>el('condition').textContent==='100 / 190 HP'")
        s.locator('#roll').click()
        assert s.evaluate('movie.paused')
        s.locator('#sound').click()
        s.wait_for_function('()=>movie.muted')
        s.locator('#sound').click()
        s.select_option('#slow','0.25')
        assert s.evaluate("movie.playbackRate===.25 && !movie.muted")
        s.locator('#frames').focus()
        s.keyboard.press('Home')
        s.wait_for_function("()=>!movie.seeking && movie.currentTime<.01")
        s.keyboard.press('ArrowRight')
        s.wait_for_function("()=>!movie.seeking && Math.floor(movie.currentTime*60)===1")
        s.select_option('#slow','1')
        s.locator('#movie').click()
        s.wait_for_function('()=>!movie.paused')
        s.locator('#movie').click()
        s.wait_for_function('()=>movie.paused')
        print('Atlas',w,'passed',flush=True)
    s.goto(url+'#routes/7')
    assert s.input_value('#place')=='6'
    for link in s.locator('a[href]').evaluate_all('a=>a.map(x=>x.getAttribute("href"))'):
        if not link.startswith('#'):assert (Path('Proof')/link.split('#')[0]).is_file(),link
    assert not issues,issues
    browser.close()
