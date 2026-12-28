"""Play every Unreal cut and paired H3 / tracker view offline on Chrome."""
import json
import sys
from pathlib import Path

from playwright.sync_api import sync_playwright

from crab_review import ROOT, SAVED, sha


def check(which='Crab'):
    proof=ROOT/'Proof'
    url=(proof/(which+'.html')).resolve().as_uri()
    summary=json.loads((proof/'Validation'/(which+'.json')).read_bytes())
    dest=proof/summary.get('folder','Studio/Crab')
    versions=summary['editions']
    count=len(versions)
    if which=='Crab':assert count==3
    else:
        assert count in (3,4,5)
        assert [v['measured']for v in versions]==[3,4,3,5,3][:count]
    clips=versions[-1]['chapters']
    frames=summary['editions'][0]['frames']
    folder=SAVED/'QA'/(which+'Theater')
    folder.mkdir(exist_ok=True)
    for row in summary['editions']:
        for label,filename in row['media'].items():
            assert sha(dest/filename)==row['mediaHash'][label]
    for source in summary['sources'].values():
        for key in ('camera','track'):
            assert sha(dest/source[key])==source[key+'SHA']
    errors=[]
    with sync_playwright() as pw:
        browser=pw.chromium.launch(channel='chrome',args=['--disable-background-networking','--mute-audio'])
        s=browser.new_page(viewport={'width':1440,'height':960},reduced_motion='reduce')
        s.set_default_timeout(7000)
        s.on('pageerror',lambda e:errors.append(str(e)))
        s.on('requestfailed',lambda r:errors.append((r.url,r.failure)) if r.failure!='net::ERR_ABORTED' else None)
        s.goto(url)
        s.evaluate('document.fonts.ready')
        def exact():
            s.wait_for_function("!!active&&active.readyState>=2&&!active.seeking&&Math.abs(active.currentTime-seconds(local))<.012")
            assert s.evaluate("Number(cursor.value)===local && active.paused&&by('poster').hidden")
            assert s.evaluate("active.videoWidth===1920 && movies.filter(v=>v.classList.contains('shown')).length===1")
            assert not errors,errors
        def source():
            s.wait_for_function("[camera,tracking].every(v=>v.readyState>=2&&!v.seeking)")
            assert s.evaluate('camera.videoWidth===1024 && tracking.videoWidth===1280')
        def fits():
            assert s.evaluate('document.documentElement.scrollWidth<=innerWidth')
            assert s.evaluate("Array.from(document.links).every(a=>a.href.startsWith('file:'))")
            assert not errors,errors
        exact()
        s.wait_for_function("Array.from(document.images).every(img=>img.complete&&img.naturalWidth>0)")
        assert s.evaluate(f'shot===4 && edition==={count-1}')
        assert s.locator('#editions button').count()==count and s.locator('#reel button').count()==len(clips)==16
        for w,h in [(1440,960),(1152,840),(1024,840),(770,930),(630,870),(390,835),(320,672)]:
            s.set_viewport_size(dict(width=w,height=h))
            s.locator('#cursor').fill('132')
            for i in range(count):
                s.locator('#editions button').nth(i).click()
                exact()
                assert s.evaluate('local===132')
                assert s.locator('#chart').is_visible()==bool(versions[i]['grips'])
                fits()
            s.evaluate('window.scrollTo(0,0)')
            s.screenshot(path=folder/f'width{w}.jpg',quality=94,full_page=True)
        s.set_viewport_size(dict(width=1320,height=910))
        for i,clip in enumerate(clips):
            s.locator('#reel button').nth(i).click()
            exact()
            source()
            assert s.evaluate('sourceKey')==versions[-1].get('prefix','')+clip['take']
            if which=='Starclaw':
                for selection,build in enumerate(versions):
                    s.locator('#editions button').nth(selection).click()
                    exact()
                    source()
                    trial=build['chapters'][i]
                    code=build['prefix']+trial['take']
                    assert s.evaluate('sourceKey')==code
                    assert s.evaluate('camera.src').endswith(summary['sources'][code]['camera'])
                    assert s.evaluate('tracking.src').endswith(summary['sources'][code]['track'])
                    assert s.locator('#shotName').inner_text()==trial['title']
            assert s.locator('#shotName').inner_text()==clip['title']
            assert s.evaluate('Math.round(active.duration*60)')==frames
            s.locator('#sourceCursor').fill('65')
            source()
            assert s.evaluate('Math.abs(camera.currentTime-tracking.currentTime)<.002 && Math.floor(tracking.currentTime*24)===65')
            s.locator('#cursor').fill(str(clip['count']-2))
            exact()
            s.click('#next')
            exact()
            assert s.evaluate('local')==clip['count']-1
            s.click('#back')
            exact()
            assert s.evaluate('local')==clip['count']-2
            fits()
        s.click('#nextShot')
        exact()
        assert s.evaluate('shot===0')
        s.select_option('#rate','.5')
        s.click('#play')
        s.wait_for_function('!active.paused && local>=5 && active.playbackRate===.5')
        s.click('#play')
        exact()
        s.click('#sourcePlay')
        s.wait_for_function("Number(by('sourceCursor').value)>5&&!tracking.paused&&!camera.paused")
        s.click('#sourcePlay')
        source()
        assert s.evaluate("camera.paused&&tracking.paused")
        s.select_option('#rate','1')
        s.locator('#cursor').fill(str(clips[0]['count']-6))
        exact()
        s.click('#play')
        s.wait_for_function("local>1&&local<30&&!active.paused")
        s.click('#play')
        exact()
        s.click('#loop')
        s.locator('#cursor').fill(str(clips[0]['count']-6))
        s.click('#play')
        s.wait_for_function("shot===1&&local>1&&!active.paused")
        s.click('#play')
        exact()
        s.keyboard.press('1')
        exact()
        assert s.evaluate('edition===0')
        s.keyboard.press(str(count))
        exact()
        assert s.evaluate(f'edition==={count-1}')
        s.goto(url+'#6/2')
        s.wait_for_function('shot===5 && edition===1')
        exact()
        for path in s.locator('a').evaluate_all('nodes=>nodes.map(q=>q.getAttribute("href"))'):
            assert (proof/path.split('#')[0]).is_file(),path
        assert not errors,errors
        print(which,'passed',count,'builds, 16 shots,',len(summary['sources']),'source pairs and 7 widths, transport controls, looping, direct links')
        browser.close()


if __name__=='__main__':
    check('Starclaw' if '--starclaw' in sys.argv[1:] else 'Crab')
