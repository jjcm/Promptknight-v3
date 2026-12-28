"""Exercise the island guide from disk, including keyboard and touch widths."""
import argparse
from pathlib import Path
from playwright.sync_api import sync_playwright

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--preview',action='store_true')
args=p.parse_args()
folder=Path('Saved/QA/Lookouts')
folder.mkdir(exist_ok=True,parents=True)
url=Path('Proof/Lookouts.html').resolve().as_uri()
with sync_playwright() as api:
    browser=api.chromium.launch(channel='chrome',headless=True,args=['--disable-background-networking','--mute-audio'])
    page=browser.new_page(viewport={'width':1380,'height':940})
    page.set_default_timeout(12000)
    issues=[]
    page.on('pageerror',lambda e:issues.append(str(e)))
    page.on('requestfailed',lambda r:issues.append((r.url,r.failure)) if r.failure!='net::ERR_ABORTED' else None)
    page.goto(url)
    page.evaluate('document.fonts.ready')
    page.evaluate("new Promise((resolve,reject)=>{let a=new Image();a.onload=resolve;a.onerror=reject;a.src='Lookouts/Lantern.webp'})")
    def fit():
        page.evaluate("Promise.all([...document.images].map(i=>i.decode()))")
        assert not issues,issues
        assert page.evaluate("document.documentElement.scrollWidth<=innerWidth"),page.viewport_size
        assert page.evaluate("Array.from(document.links).every(a=>a.href.startsWith('file:'))")
        for block in ['#pins','#biomes','#places']:
            assert page.locator(block+' [aria-pressed=true]').count()==1,block
    for w,h in [(1380,940),(1440,830),(1120,810),(1030,820),(904,880),(801,834),(760,776),(515,866),(390,765),(320,640)]:
        page.set_viewport_size(dict(width=w,height=h))
        fit()
        if w in (1380,801,390,320):
            actual=page.evaluate("document.documentElement.scrollHeight")
            page.set_viewport_size(dict(width=w,height=actual))
            page.evaluate("new Promise(r=>requestAnimationFrame(()=>requestAnimationFrame(r)))")
            page.screenshot(path=folder/f'sites-{w}.png')
            page.set_viewport_size(dict(width=w,height=h))
        page.locator('#zoom').click()
        assert page.locator('#pins button:visible').count()<48
        assert page.locator('#pins [aria-pressed=true]').is_visible()
        page.locator('#zoom').click()
        assert page.locator('#pins button:visible').count()==48
        page.locator('#right').click()
        page.locator('#left').click()
        fit()
    page.set_viewport_size(dict(width=1380,height=940))
    page.evaluate('window.scrollTo(0,0)')
    assert page.locator('#pins button').count()==page.locator('#compact option').count()==48
    assert page.locator('#biomes button').count()==8
    page.locator('#biomes button').nth(2).click()
    assert page.locator('h1').inner_text().lower()=='rainspire'
    page.keyboard.press('ArrowRight')
    assert page.url.endswith('#42/0/gate')
    page.keyboard.press('ArrowDown')
    assert page.url.endswith('#52/0/front')
    page.reload()
    assert page.url.endswith('#52/0/front')
    page.locator('#places button').last.click()
    assert page.url.endswith('#62/2/front')
    total=page.evaluate("""async()=>{
     let visited=0,views=0,films=0
     for(const s of all){
       pin.get(s).click()
       if(active!==s||!byId('floors').href.endsWith(s.house+'/'+(s.room||1)))throw Error(key(s))
       for(const v of s.views){
         visit(s,label(v),false)
         await plate.decode()
         if(!plate.src.endsWith(v+'.jpg')||plate.naturalWidth!==1536||plate.naturalHeight!==864)throw Error(v)
         ++views
       }
       if(s.movie)++films
       ++visited
     }
     return [visited,views,films]
    }""")
    print('Locations, views, climbs',total)
    assert total[:2]==[48,160] and (args.preview or total[2]==8)
    for kind in page.evaluate('all.filter(s=>s.movie).map(s=>s.movie)'):
        page.goto(url+f'#{kind}/0/run')
        page.wait_for_function("view==='run'&&active.kind==="+str(kind)+"&&video.readyState>=2")
        page.wait_for_function('seenFrame>0')
        assert page.evaluate("Math.abs(video.duration-active.frames/active.fps)<.06")
        page.locator('#lid').click()
        page.wait_for_function("video.paused&&!video.seeking&&seenFrame===active.opened")
        page.locator('#prev').click()
        page.wait_for_function("!video.seeking&&seenFrame===active.opened-1")
        assert 'Chest open' not in page.locator('#progress').inner_text()
        page.locator('#next').click()
        page.wait_for_function("!video.seeking&&seenFrame===active.opened")
        assert 'Chest open' in page.locator('#progress').inner_text()
        assert page.evaluate("video.muted")
        page.keyboard.press('m')
        assert not page.evaluate('video.muted')
        page.locator('#sound').click()
        if kind==41:
            page.screenshot(path=folder/'watch.png',full_page=True)
            for w in [320,390,836]:
                page.set_viewport_size(dict(width=w,height=765))
                fit()
            page.set_viewport_size(dict(width=1380,height=940))
        page.keyboard.press('Escape')
        page.wait_for_function("view==='front'")
        fit()
    assert not issues,issues
    print('Passed all local links, ten screen sizes, map, photos, seeks and sound controls')
    browser.close()
