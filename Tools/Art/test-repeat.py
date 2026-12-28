"""Replay local footage and check both measured peaks in every action."""
from playwright.sync_api import sync_playwright
from replay_page import PROOF, payload

def main():
    records=payload()
    errors=[]
    with sync_playwright() as p:
        b=p.chromium.launch(channel='chrome',args=['--disable-background-networking','--mute-audio'])
        page=b.new_page(viewport=dict(width=1440,height=1110),reduced_motion='reduce')
        page.set_default_timeout(7500)
        page.on('pageerror',lambda exc:errors.append(str(exc)))
        page.on('request',lambda q:errors.append(q.url) if not q.url.startswith('file:') else None)
        page.goto((PROOF/'Repeat.html').resolve().as_uri()+'#5/turn/33')
        check=page.evaluate
        click=lambda k:page.locator('#'+k).click()
        def ready():
            page.wait_for_function("()=>!!shot && video.readyState>=2 && !waiting && !video.seeking && !running && document.fonts.status==='loaded'")
            assert not page.locator('#warning').is_visible()
        ready()
        assert check('[reel.cast,shot.id,position]')==[5,'turn',32]
        assert page.locator('#results tr').count()==len(records['tests'])==10
        assert page.locator('#results tr.best td').nth(1).inner_text()=='123.4'
        for w in (1440,1150,967,880,740,615,480,375,320):
            page.set_viewport_size(dict(width=w,height=1200))
            assert check('document.documentElement.scrollWidth<=innerWidth'),w
            assert check("""Array.from(document.querySelectorAll('button,.head,.tools,.stat,.sketch,header,.tag,.hint'))
                           .filter(el=>el.offsetWidth && el.scrollWidth>el.clientWidth+3).length===0"""),w
        page.set_viewport_size(dict(width=1340,height=1090))
        for i,r in enumerate(records['reels']):
            page.locator('#casts button').nth(i).click()
            ready()
            assert check("reel.cast")==r['cast'] and page.locator('#list button').count()==8
            assert check("video.currentSrc.endsWith(reel.file)")
            assert (PROOF/page.locator('#data').get_attribute('href')).is_file()
            for k,s in enumerate(r['shots']):
                page.locator('#list button').nth(k).click()
                for mode,btn in enumerate(('first','last')):
                    click(btn)
                    ready()
                    point=check("[shot.id,position,Math.floor(video.currentTime*60),Number(document.querySelector('#scrub').value)]")
                    idx=s['crest'][mode]
                    assert point==[s['id'],idx,s['frame']+idx,idx],(r['cast'],k,point,idx)
                    for side,name in enumerate(('old','new')):
                        raw=float(page.locator('#'+name).inner_text())
                        assert abs(raw-max(s['track'][side][idx]))<=.05001
                    assert page.url.endswith('#'+str(r['cast'])+'/'+s['id']+'/'+str(idx+1))
        for i in range(4):
            which=page.locator('#screen button').nth(i)
            which.click()
            assert check("solo")==i
            assert page.locator('#screen button:visible').count()==1
            assert check("video.getBoundingClientRect().width > 1.99 * screenBox.getBoundingClientRect().width")
            if i%2:page.keyboard.press('Escape')
            else:which.click()
            assert check("solo")==-1 and page.locator('#screen button:visible').count()==4
        bar=page.locator('#scrub')
        bar.fill('9')
        ready()
        assert check("position")==9
        click('back')
        assert check("position")==8
        click('next')
        page.keyboard.press('Shift+ArrowRight')
        assert check('position')==14
        page.keyboard.press('ArrowLeft')
        assert check('position')==13
        page.locator('#speed').select_option('1')
        click('play')
        page.wait_for_function("()=>running && position>19 && !video.paused && video.playbackRate===1")
        click('play')
        ready()
        # The last shot ends at the end of the source MP4. Test both loop
        # modes and a second loop whose cut falls inside the file.
        for loop,idx,target in [('one',7,7),('all',7,0),('one',0,0),('all',0,1)]:
            page.locator('#loop').select_option(loop)
            page.locator('#list button').nth(idx).click()
            bar.fill(str(check('shot.frames-6')))
            ready()
            click('play')
            page.wait_for_function('i=>running && reel.shots[i]===shot && position<25 && !video.paused && !video.seeking',arg=target)
            click('play')
            ready()
        assert not errors,errors
        b.close()
    print('3 sculpts, 24 clips, 48 peaks, 4 views, 9 widths, loop and reel playback passed')

if __name__=='__main__':main()
