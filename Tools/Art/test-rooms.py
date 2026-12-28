"""Check all floor and landing coordinates, draws, media links, and keyboard controls offline."""
from pathlib import Path
import argparse
from playwright.sync_api import sync_playwright

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--preview',action='store_true')
p.add_argument('--without-photos',action='store_true')
args=p.parse_args()
dest=Path('Saved/QA/Rooms')
dest.mkdir(exist_ok=True,parents=True)
url=((dest if args.preview else Path('Proof'))/'Rooms.html').resolve().as_uri()

with sync_playwright() as driver:
    browser=driver.chromium.launch(channel='chrome',headless=True,args=['--disable-background-networking','--mute-audio'])
    s=browser.new_page(reduced_motion='reduce',viewport={'width':1440,'height':1000})
    s.set_default_timeout(5400)
    issues=[]
    s.on('pageerror',lambda e:issues.append(str(e)))
    s.on('requestfailed',lambda r:issues.append((r.url.split('/')[-1],r.failure)) if r.failure!='net::ERR_ABORTED' and not(args.without_photos and '/Rooms/' in r.url) else None)
    s.goto(url)
    s.evaluate('document.fonts.ready')
    assert not issues,issues
    def fit():
        s.evaluate("Promise.all([...document.images].filter(i=>i.id!=='photo'||!"+str(args.without_photos).lower()+").map(i=>i.decode()))")
        assert not issues,issues
        assert s.evaluate("document.documentElement.scrollWidth<=innerWidth"),s.viewport_size
        assert s.evaluate("Array.from(document.links).every(a=>a.href.startsWith('file:'))")
        assert s.locator('#floor [aria-pressed=true]').count()==1
        assert s.locator('#rooms [aria-pressed=true]').count()==1
        assert s.locator('#levels [aria-pressed=true]').count()==1
    fit()
    out=s.evaluate("""()=>{
      let seen=0, raised=0, bad=[]
      for (const q of list) {
        for(const wing of new Set(q.rooms.map(r=>r.wing))){
          if(q.guaranteed&&rooms.some(m=>!q.rooms.some(r=>r.wing===wing&&m.rooms.includes(r.id))))bad.push([q.id,wing,'Empty building'])
        }
        for (const r of q.rooms) {
          seen++
          if (r.land) raised++
          const at=q.floors.find(x=>x.f===r.floor)
          for (const p of [r.pos,r.land].filter(Boolean)){
            const s=212/Math.max(q.span,450)
            if (Math.abs(p[0]*s)>242 || Math.abs(p[1]*s)>325) bad.push([q.id,r.id,p,q.span])
          }
          const pinned=q.guaranteed&&q.rooms.filter(s=>s.wing===r.wing).length===1
          if (!at||!r.ways.length||!(r.rate>0&&r.rate<=100)||(r.rate===100)!==pinned||!rooms.some(m=>m.rooms.includes(r.id))||rooms.every(m=>m.rooms.includes(r.id))!==pinned)bad.push([q.id,r.id,'Missing draw, floor or route'])
          if (r.land&&(!r.hp||!at.shape.some(box=>box[1]===r.slab)))bad.push([q.id,r.id,'Support',r.slab,r.hp])
        }
      }
      return {seen,raised,bad,n:list.length}
    }""")
    print(out['n'],'sites',out['seen'],'rooms',out['raised'],'raised',len(out['bad']),'issues')
    assert not out['bad'],out['bad'][:10]
    assert s.locator('#house option').count()==out['n']
    if not args.without_photos:
        # Decode a few at a time to keep the working set small on the artist's Mac.
        s.evaluate("""async()=>{for(let i=0;i<list.length;i+=4) await Promise.all(list.slice(i,i+4).map(q=>{
          const photo=new Image();photo.src='Island/Rooms/'+q.id+'.jpg';return photo.decode()
        }))}""")
    for w,h in [(1440,1000),(1060,860),(840,940),(640,860),(390,840),(320,698)]:
        s.set_viewport_size(dict(width=w,height=h))
        fit()
        if w in (1440,390):s.screenshot(path=dest/f'atlas-{w}.png',full_page=True)
        s.locator('#part').select_option(index=1)
        assert ' HP' in s.locator('#reading').inner_text()
        assert s.locator('polygon.picked').count()>0
        s.locator('#part').select_option(index=0)
        assert s.locator('polygon.picked').count()==0
        a=s.locator('#state').inner_text()
        s.locator('#draw').click()
        assert a!=s.locator('#state').inner_text() and s.locator('#collapse').is_enabled()
        b=s.locator('#seed').inner_text()
        s.locator('#next').click()
        assert b!=s.locator('#seed').inner_text()
        s.locator('#previous').click()
        assert b==s.locator('#seed').inner_text()
        s.locator('#collapse').click()
        fit()
        assert s.locator('#routes').is_disabled() and 'dropped' in s.locator('#note').inner_text()
        if w==1440:s.screenshot(path=dest/'drop.png')
        s.locator('#collapse').click()
        s.locator('#levels button').first.click()
        assert s.locator('#collapse').is_disabled()
        s.locator('#levels button').last.click()
        s.locator('#floor [aria-pressed=true]').press('Enter')
        assert s.locator('#collapse').is_enabled()
        s.locator('#routes').click()
        fit()
        s.locator('#routes').click()
    before=s.url
    s.reload()
    fit()
    assert s.url==before,(before,s.url)
    s.locator('#house').select_option('S00')
    fit()
    assert s.locator('#rooms button').count()==1
    s.locator('#map').click(position={'x':40,'y':37})
    fit()
    assert s.locator('#house').input_value()!='S00'
    print('Passed controls, map, landing, link restoration, keyboard and six screen sizes')
    browser.close()
