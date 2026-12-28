"""Check the offline island guide in a fresh headless browser."""
from pathlib import Path

from playwright.sync_api import sync_playwright

root = Path(__file__).resolve().parents[2]
guide = (root / 'Proof' / 'Excursion.html').as_uri()
out = root / 'Saved/QA/Guide'
out.mkdir(parents=True, exist_ok=True)
with sync_playwright() as p:
    browser = p.chromium.launch(channel='chrome', headless=True)
    try:
        for width, height in ((1440,900), (1024,688), (390,844), (320,568)):
            page = browser.new_page(viewport=dict(width=width, height=height))
            errors = []
            page.on('pageerror', lambda e: errors.append(str(e)))
            page.on('requestfailed', lambda r: errors.append(r.url))
            page.goto(guide)
            page.evaluate('document.fonts.ready')
            keys = page.evaluate('shots.map(s=>s.key)')
            assert len(keys) == len(set(keys)) >= 30
            assert page.title().startswith('All aboard')
            assert page.evaluate('[...document.fonts].every(f=>f.status==="loaded")')
            samples = 0
            overhang = 0
            for key in keys:
                page.wait_for_function('key=>document.querySelector("#view").src.endsWith("/"+key+".jpg")', arg=key)
                page.evaluate('document.querySelector("#view").decode()')
                values = page.evaluate('''()=>{
                    const selected=[...document.querySelectorAll('[aria-pressed=true]')];
                    const visible=selected.every(b=>{const r=b.getBoundingClientRect();return r.x>=0&&r.right<=innerWidth+1;});
                    return [document.documentElement.scrollWidth, selected.length,visible,Math.ceil(document.querySelector('.info').clientHeight-document.querySelector('.scene').clientHeight)]
                }''')
                assert values[0] <= width and values[1:3] == [2, True], (width,key,values)
                overhang = max(overhang,values[3])
                if key in ['express', 'service', 'sunfire']:
                    page.screenshot(path=out / f'{key}-{width}.png',full_page=True)
                audio = page.locator('#listen')
                if audio.is_visible():
                    samples += 1
                    assert audio.get_attribute('aria-label').startswith('Play ')
                    assert audio.locator('#wave i').count() == 40
                    if width == 1440 or key == 'express':
                        audio.click()
                        page.wait_for_function('!player.paused && player.currentTime>0 && player.readyState>=2')
                        assert page.evaluate('Math.abs(player.duration-mixes[shots[pos].key].duration)<.1')
                        if key == 'express':
                            audio.click()
                            page.wait_for_function("player.paused && !listen.classList.contains('on')")
                            audio.click()
                            page.wait_for_function('!player.paused')
                page.keyboard.press('ArrowRight')
                page.wait_for_function("player.paused && !listen.classList.contains('on')")
            assert samples == page.evaluate('Object.keys(mixes).length') >= 12
            page.wait_for_url(guide+'#express')
            page.locator('#prev').click()
            page.wait_for_url(guide+'#sunfire')
            page.get_by_role('button',name='Roads',exact=True).click()
            page.wait_for_url(guide+'#caravan')
            page.get_by_role('button',name='Dust Devil',exact=True).click()
            page.wait_for_url(guide+'#devil')
            page.reload()
            page.wait_for_function("""document.querySelector('#topic').textContent==='Dust Devil'""")
            print(width,len(keys),'views,',samples,'sounds, overhang',overhang,'errors',len(errors))
            assert not errors,errors
            page.close()
    finally:
        browser.close()
