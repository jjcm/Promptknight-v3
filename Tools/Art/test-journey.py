"""Exercise the local match replay, including its maps and both media files."""
import json
import math
import sys
from pathlib import Path
from playwright.sync_api import sync_playwright
from journey import ROOT, SAVED, PROOF, digest, read, check_media, telemetry, survey, edition, combat


def check(explore,spike=False,encore=False):
    page,folder,study=edition(explore,spike,encore)
    data=read(PROOF/'Validation'/(study+'.json'))
    assert data['explore']==explore
    if spike:
        proof=read(PROOF/'Validation/Timing/SpikeCap/Motion.json')
        assert data['bundle']==proof['selected']['trial']['bundle']
        assert data['field']==100 and data['sourceVideos']==42
    rate=data['rate']
    report=SAVED/'QA'/study
    report.mkdir(exist_ok=True,parents=True)
    src=SAVED/'Plates'/data['tag']
    receipt=read(src/'receipt.json')
    assert abs(data['mix']-data['frames']/rate)<.08
    for k in ('seed','place','score','kept','blended','frames','rate','seconds','tempo','mix'):
        assert receipt[k]==data[k]
    assert data['mapSha']==digest(ROOT/'Content/Archipelago/Lantern.pni')
    for stem,field,frames in [('Match','sha','frames'),('Highlights','summarySha','summaryFrames')]:
        p=PROOF/'Play'/folder/(stem+'.mp4')
        assert digest(p)==data[field]
        check_media(p,data[frames],rate)
    full,markers=telemetry(src/'take.log',rate)
    assert data['markers']==markers
    assert data['field']==max(x[5] for x in full)
    if 'FirstChest' in markers:
        assert any(x['kind']=='loot' for x in data['chapters'])
        assert any(a<=markers['FirstChest']<b for a,b in data['spans'])
    for k,v in survey(full,rate).items():assert v==data[k],k
    if explore:
        assert all(len(row)==20 and row[16]>=0 and row[19]>=0 for row in data['path'])
        assert all(0<n<=data['score'] for n,f in combat(markers,data))
    url=(PROOF/(page+'.html')).as_uri()
    errors=[]
    with sync_playwright() as app:
        browser=app.chromium.launch(channel='chrome',args=['--disable-background-networking','--mute-audio'])
        tab=browser.new_page(viewport={'width':1440,'height':958},reduced_motion='reduce')
        tab.set_default_timeout(11000)
        tab.on('pageerror',lambda e:errors.append(str(e)))
        tab.on('response',lambda r:errors.append('HTTP '+r.url) if r.url.startswith('http') else None)
        tab.goto(url)
        tab.wait_for_function('film.readyState>=1 && Array.from(document.images).every(i=>i.naturalWidth)')
        tab.evaluate('document.fonts.ready')
        assert str(data['field']-1)+' bots' in tab.locator('#story').text_content()
        assert data['skin']==tab.locator('#name').text_content()
        for width in (320,375,430,740,900,1080,1440):
            tab.set_viewport_size({'width':width,'height':918})
            assert tab.evaluate('document.documentElement.scrollWidth<=innerWidth'),width
            assert tab.evaluate('Array.from(document.querySelectorAll("button,.stats,.headingText,.deck")).every(e=>e.offsetWidth===0||e.scrollWidth<=e.clientWidth+2)'),width
            tab.evaluate('()=>new Promise(resolve=>requestAnimationFrame(()=>requestAnimationFrame(()=>resolve(true))))')
            if width in (375,1440):tab.screenshot(path=report/f'replay{width}.jpg',quality=90,full_page=True)
        tab.locator('#curtain').click()
        tab.wait_for_function('film.currentTime>.32')
        tab.locator('#toggle').click()
        assert tab.evaluate('film.paused')
        tab.locator('#mute').click()
        assert tab.evaluate('film.muted')
        tab.locator('#speed').click()
        assert tab.evaluate('film.playbackRate')==1.5
        for n,(a,b) in enumerate(data['spans']):
            f=sum(hi-lo for lo,hi in data['spans'][:n])
            assert tab.evaluate('pos=>[source(pos[0]),source(pos[1])]',[f,f+b-a-1])==[a,b-1]
        for n,ev in enumerate(data['chapters']):
            tab.locator('#marks button').nth(n).click()
            tab.wait_for_function('x=>full&&!changing&&film.readyState>=2&&!film.seeking&&Math.abs(film.currentTime-x)<.8',arg=ev['frame']/rate)
            tab.evaluate('film.pause()')
            assert tab.evaluate('document.querySelector("#marks [aria-current=true]").innerText').endswith(ev['label'])
            assert round(tab.evaluate('Number(scrub.value)'))-ev['frame'] in range(-1,51)
        for w in (320,375,430,740,900,1080):
            tab.set_viewport_size({'width':w,'height':850})
            for n,ev in enumerate(data['chapters']):
                tab.locator('#marks button').nth(n).click()
                tab.wait_for_function('x=>full&&!changing&&film.readyState>=2&&!film.seeking&&Math.abs(film.currentTime-x)<.8',arg=ev['frame']/rate)
                tab.evaluate('film.pause()')
                assert tab.evaluate('document.querySelector("#marks [aria-current=true]").innerText').endswith(ev['label'])
        tab.locator('#next').click()
        tab.wait_for_function('!film.seeking')
        frame=tab.evaluate('Number(scrub.value)')
        tab.locator('#back').click()
        tab.wait_for_function('!film.seeking')
        assert tab.evaluate('Number(scrub.value)')==frame-1
        tab.locator('#short').click()
        tab.wait_for_function('!changing && !full && film.readyState>=1')
        tab.locator('#route').click()
        tab.wait_for_function('full && !changing && film.currentTime>1 && film.readyState>=2')
        tab.evaluate('film.pause()')
        tab.goto(url+'#'+str(markers['Land']))
        tab.reload()
        tab.wait_for_function('full && !changing && film.readyState>=2 && !film.seeking')
        assert abs(tab.evaluate('film.currentTime')-markers['Land']/rate)<.04
        assert tab.evaluate('film.paused')
        for path in tab.locator("a").evaluate_all('els=>els.map(e=>e.getAttribute("href"))'):
            assert (PROOF/path.split('#')[0]).is_file(),path
        for f in [full[0][0],full[len(full)//2][0],full[-1][0]]:
            sample=next(r for r in full if r[0]==f)
            px,py=tab.evaluate('x=>{draw(x);return ["cx","cy"].map(n=>+by("lead").getAttribute(n))}',f)
            assert math.hypot(px-500-1000*sample[2]/data['width'],py-500+1000*sample[1]/data['width'])<.001
            if explore:
                current,goal=tab.evaluate('["zone","goal"].map(id=>["cx","cy","r"].map(k=>+by(id).getAttribute(k)))')
                for j,(x,y,r) in enumerate((current,goal)):
                    ox,oy,radius=sample[13+j*3:16+j*3]
                    if j and radius>=sample[15]-100:radius=0
                    assert math.hypot(x-500-1000*oy/data['width'],y-500+1000*ox/data['width'])<.001
                    assert math.isclose(r,radius*1000/data['width'],abs_tol=.001)
        browser.close()
    assert not errors,errors
    print('Played both reels and checked',len(data['chapters']),'chapters,',len(full),'position samples,',len(data['spans']),'cuts and 7 screen widths.')


if __name__=='__main__':
    encore='--encore' in sys.argv[1:]
    spike=encore or '--spike' in sys.argv[1:]
    check('--explore' in sys.argv[1:] or spike,spike,encore)
