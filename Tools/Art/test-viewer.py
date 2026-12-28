"""Exercise the local read-only viewer against its files in an isolated browser."""
from pathlib import Path
from playwright.sync_api import sync_playwright
import sys
url=Path("Proof/Comparison.html").resolve().as_uri()
folder=Path('Saved/QA/Viewer')
folder.mkdir(exist_ok=True,parents=True)
with sync_playwright() as driver:
    b=driver.chromium.launch(channel='chrome',headless=True,args=['--disable-background-networking','--mute-audio'])
    p=b.new_page(viewport={'width':1424,'height':970},device_scale_factor=1)
    problems=[]
    p.on('pageerror',lambda err:problems.append(str(err)))
    p.on('requestfailed',lambda r:problems.append((r.url,r.failure)) if not r.url.endswith('mp4') else None)
    p.goto(url)
    p.wait_for_function('document.querySelector("video").readyState>=2',timeout=15000)
    if problems:print(problems[:8])
    p.evaluate('document.fonts.ready')
    p.locator('#cast button').nth(1).click()
    p.wait_for_function('document.querySelector("video").currentTime>0')
    p.wait_for_timeout(420)
    p.locator('#actions button:visible').last.click()
    p.wait_for_timeout(260)
    p.locator('.prev').click()
    p.wait_for_function('document.querySelector("video").paused && !document.querySelector("video").seeking')
    p.wait_for_timeout(250)
    p.screenshot(path=folder/'review.png',full_page=True)
    for i in range(5):
        p.keyboard.press(str(i+1))
        p.wait_for_function('!pending && document.querySelector("video").readyState >= 2 && !document.querySelector("video").seeking')
        p.locator('.next').click()
        p.wait_for_function('document.querySelector("video").paused && !document.querySelector("video").seeking')
        name=p.locator('#name').text_content()
        count=p.locator('#downloads a').count()
        print(name,p.locator('#clock').text_content(),count,'downloads',flush=True)
        assert name==['Sol','Sumi','Dash','Kiko','Kite'][i] and count>=1
    if p.locator('#groups').is_visible():
        assert p.locator('#actions button').count()==52
        assert p.locator('#groups button').count()==7
        p.goto(url+'#sumi/aim_smg')
        p.wait_for_function('!pending && now.key==="sumi" && active[at].clip==="aim_smg" && !player.seeking')
        p.locator('.prev').click()
        p.wait_for_function('player.paused && !player.seeking')
        p.locator('#seek').evaluate('(el)=>{ el.value=Math.round(+el.max*.62);el.dispatchEvent(new Event("input")) }')
        p.wait_for_function('player.paused && !player.seeking')
        p.keyboard.press('1')
        p.wait_for_function('!pending && now.key==="sol" && active[at].clip==="aim_smg" && !player.seeking')
        assert p.evaluate('player.paused && Math.abs(seek.value/seek.max-.62)<.025')
        p.locator('#groups button').get_by_text('Sniper',exact=True).click()
        p.wait_for_function('active[at].clip==="aim_sniper" && !player.seeking')
        p.locator('#actions button:visible').get_by_text('Reload',exact=True).click()
        p.wait_for_function('active[at].clip==="reload_sniper" && !player.seeking')
        for i in range(7):
            p.locator('#groups button').nth(i).click()
            assert p.locator('#actions button:visible').count() in (6,10,12)
            p.wait_for_function('!player.seeking')
        p.locator('#groups button').first.click()
        p.locator('#actions button:visible').get_by_text('Gameplay',exact=True).click()
        p.wait_for_function('!player.seeking && active[at].clip==="drive"')
        assert p.locator('#seek').get_attribute('max')=='719'
        p.locator('.next').click()
        p.wait_for_function('player.paused && !player.seeking')
        print('52 actions, group links, normalized time and pause verified')
    for res in [390,768,1024,1280,1440,1920]:
        p.set_viewport_size({'width':res,'height':854})
        p.wait_for_timeout(110)
        assert p.evaluate('document.documentElement.scrollWidth<=innerWidth'),res
        if res in (390,1024):p.screenshot(path=folder/(str(res)+'.png'))
    p.locator('#speed').click()
    assert p.locator('#clip').evaluate('(el) =>el.playbackRate')==.5
    assert not problems,problems
    b.close()
