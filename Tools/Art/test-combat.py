"""Exercise the local replay at desktop and phone widths, with all media offline."""
from pathlib import Path
from playwright.sync_api import sync_playwright

root=Path(__file__).resolve().parents[2]
folder=root/'Saved/QA/CombatPreview'
folder.mkdir(exist_ok=True,parents=True)
url=(root/'Proof/Combat.html').as_uri()
with sync_playwright() as ctx:
    browser=ctx.chromium.launch(channel='chrome',args=['--mute-audio','--disable-background-networking'])
    page=browser.new_page(viewport=dict(width=1440,height=932))
    page.set_default_timeout(20000)
    errors=[]
    page.on('pageerror',lambda err:errors.append(str(err)))
    page.on('request',lambda request:errors.append(request.url) if request.url.startswith(('http:','https:')) else None)
    page.goto(url)
    page.wait_for_function('movie.readyState>0')
    page.evaluate('document.fonts.ready')
    page.screenshot(path=folder/'Start.png',full_page=True)
    frames=0
    keys=page.evaluate('clips.map(c=>c.key)')
    assert keys==['Shatter','Duel','Armory','Lab']
    for name in keys:
        page.locator(f'nav [data-name="{name}"]').click()
        page.wait_for_function(f"clip.key==='{name}' && movie.readyState>0 && !movie.error")
        assert page.locator('#error').is_hidden()
        assert page.evaluate('Math.abs(movie.duration-clip.frames/clip.fps)<.05')
        points=page.evaluate('clip.rows.map(r=>r.frame)')
        if name in ('Shatter','Lab'):
            assert len(points)==(5 if name=='Shatter' else 39)
            assert page.locator('#stops').is_visible()
        else:assert page.locator('#stops').is_hidden()
        for index,n in enumerate(points):
            page.locator('.jump').nth(index).click()
            page.wait_for_function(f'!movie.seeking && movie.paused && Math.floor(movie.currentTime*clip.fps)==={n} && shown==={n} && here==={index}')
            assert page.evaluate('document.querySelector(".note h2").textContent===clip.rows[here].title')
            frames+=1
            if index==1:page.screenshot(path=folder/(name+'.png'),full_page=True)
            if name in ('Shatter','Lab'):
                for action,stop in enumerate(page.evaluate('clip.rows[here].stops')):
                    button=page.locator('#stops button').nth(action)
                    button.click()
                    page.wait_for_function(f'!movie.seeking && movie.paused && shown==={stop} && here==={index}')
                    assert button.get_attribute('aria-pressed')=='true'
                page.locator('.jump').nth(index).click()
                page.wait_for_function(f'!movie.seeking && shown==={n}')
        page.keyboard.press('ArrowLeft')
        page.wait_for_function(f'!movie.seeking && shown==={n-1}')
        page.locator('#forward').click()
        page.wait_for_function(f'!movie.seeking && shown==={n}')
        page.keyboard.press('m')
        assert page.evaluate('movie.muted')==(name!='Lab')
        page.keyboard.press('m')
        page.locator('#speed').select_option('0.25')
        page.locator('#toggle').click()
        page.wait_for_function(f"!movie.paused && movie.playbackRate===.25 && shown>{n+1}")
        page.locator('#toggle').click()
        assert page.evaluate('movie.paused')
        page.locator('#speed').select_option('1')
        page.reload()
        page.wait_for_function(f"clip.key==='{name}' && here==={index} && !movie.seeking && shown==={n}")
        print(name,len(points),'verified frames, seek, step, play, mute and direct link',flush=True)
    assert page.locator('#cast option').count()==39
    assert page.locator('#ear').is_disabled()
    assert page.locator('#alt').is_visible()
    for idx in range(5):
        page.locator('#cast').select_option(str(idx))
        page.wait_for_function(f'here==={idx} && !movie.seeking')
        page.locator('#stops button').nth(2).click()
        page.wait_for_function('shown===clip.rows[here].stops[2] && !movie.seeking')
        before=page.evaluate('shown')
        mate=page.evaluate('clip.rows[here].alternate')
        page.locator('#alt').click()
        page.wait_for_function(f'!movie.seeking && here==={mate} && shown===clip.rows[here].stops[2]')
        assert page.locator('#alt').inner_text()=='See TRELLIS.2'
        page.locator('#alt').click()
        page.wait_for_function(f'!movie.seeking && here==={idx} && shown==={before}')
    page.locator('#cast').select_option('14')
    assert page.locator('#alt').is_hidden()
    # Check a chapter boundary, including wrapping the final skin.
    for choice in (14,38):
        page.locator('#cast').select_option(str(choice))
        page.wait_for_function(f'!movie.seeking && here==={choice}')
        page.locator('#loop').click()
        page.wait_for_function('repeat && !movie.paused')
        page.evaluate('movie.currentTime=(clip.rows[here].start+clip.span-20)/clip.fps')
        page.wait_for_function('!movie.seeking && shown-clip.rows[here].start>140')
        page.wait_for_function(f'here==={choice} && !movie.paused && shown-clip.rows[here].start<70')
        page.locator('#loop').click()
        page.locator('#toggle').click()
        assert page.evaluate('movie.paused && !repeat')
    print('Verified 5 model pairs at the same phase and 2 loops',flush=True)
    if 'Shatter' in keys:
        page.locator('nav [data-name="Shatter"]').click()
        page.wait_for_function("clip.key==='Shatter' && movie.readyState>0")
        page.locator('#expand').click()
        page.wait_for_function('!!document.fullscreenElement')
        page.keyboard.press('f')
        page.wait_for_function('!document.fullscreenElement')
    for w in (1280,1024,912,820,600,393,320):
        page.set_viewport_size(dict(width=w,height=852))
        page.evaluate('document.fonts.ready')
        assert page.evaluate('document.documentElement.scrollWidth==innerWidth'),w
        assert page.evaluate('(()=>{const nav=document.querySelector("nav").getBoundingClientRect(),brand=document.querySelector(".brand").getBoundingClientRect(),save=document.querySelector("#save").getBoundingClientRect(); return nav.top>=brand.bottom || nav.left>=brand.right && nav.right<=save.left})()'),w
        assert page.evaluate('document.querySelector(".time").scrollWidth<=player.clientWidth'),w
        if w in (1024,393):
            page.locator('.jump').first.click()
            page.wait_for_function('!movie.seeking && here===0')
            page.screenshot(path=folder/(str(w)+'.png'),full_page=True)
    page.locator('nav [data-name="Lab"]').click()
    page.wait_for_function("clip.key==='Lab' && movie.readyState>0")
    for w in (320,393,702,910,1024):
        page.set_viewport_size(dict(width=w,height=852))
        assert page.evaluate('document.documentElement.scrollWidth==innerWidth'),w
        for idx in (0,9,38):
            page.locator('#cast').select_option(str(idx))
            page.wait_for_function(f'!movie.seeking && here==={idx}')
            assert page.evaluate('document.documentElement.scrollWidth==innerWidth')
        if w==393:
            page.screenshot(path=folder/'LabPhone.png')
            for choice in range(5):
                page.locator('#cast').select_option(str(choice))
                page.wait_for_function(f'!movie.seeking && here==={choice}')
                page.locator('#stops button').last.click()
                page.wait_for_function('!movie.seeking && shown===clip.rows[here].stops.at(-1)')
                mate=page.evaluate('clip.rows[here].alternate')
                page.locator('#alt').click()
                page.wait_for_function(f'!movie.seeking && here==={mate} && shown===clip.rows[here].stops.at(-1)')
    assert not errors,errors
    print(frames,'moments and 7 additional viewport widths passed')
    browser.close()
