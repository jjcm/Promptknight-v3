"""Open the local field guide in Chrome and test every route from real video."""
import argparse
import json
from pathlib import Path
from playwright.sync_api import sync_playwright


def check(root,folder,preview):
    folder.mkdir(exist_ok=True,parents=True)
    guide=root/'Walks.html'
    assert guide.is_file()
    summary=json.loads((root/'Validation/Island/Films.json').read_bytes())
    if not preview:assert summary['fps']==[60] and len(summary['films'])==14
    problems=[]
    with sync_playwright() as app:
        browser=app.chromium.launch(channel='chrome',args=['--disable-background-networking','--mute-audio'])
        s=browser.new_page(reduced_motion='reduce',viewport=dict(width=1440,height=900))
        s.set_default_timeout(13000)
        s.on('pageerror',lambda e:problems.append(str(e)))
        s.on('requestfailed',lambda r:problems.append((r.url.split('/')[-1],r.failure))
             if r.failure!='net::ERR_ABORTED' else None)
        s.goto(guide.resolve().as_uri())
        s.evaluate('document.fonts.ready')
        keys=s.evaluate('sequence.map(r=>r.key)')
        assert keys and len(set(keys))==len(keys)==s.locator('#tiles button').count()
        assert keys==[f['key'] for f in summary['films']]
        assert s.evaluate('data.all.frames')==summary['frames']
        def visible():
            assert s.evaluate("document.documentElement.scrollWidth<=innerWidth"),s.viewport_size
            assert s.evaluate("Array.from(document.links).every(a=>a.href.startsWith('file:'))")
            assert not problems,problems

        def frame():
            s.wait_for_function("video.readyState>=2 && !video.seeking && pending===null && Math.abs(video.currentTime*current.hz-mark)<.6")
            assert s.evaluate("mark===+el('seek').value && !Number.isNaN(+el('height').textContent)")
            assert s.evaluate("video.paused && current.rows[mark].slice(2).reduce((s,x)=>s+x,0)===10000")
            assert s.evaluate("handles.every(({k,text})=>text.textContent===(current.rows[mark][k+2]/100).toFixed(1)+'%')")
            assert not problems,problems

        for j,name in enumerate(keys):
            s.locator('#tiles button').nth(j).click()
            s.wait_for_function('video.readyState>=1 && current.key===location.hash.slice(1) && !!video.duration')
            assert s.evaluate('current.key')==name
            assert s.evaluate("el('toAtlas').href.endsWith('Island.html#bridges/'+current.atlasIndex)")
            assert s.evaluate("Math.abs(video.duration-current.frames/current.hz)<.1 && video.videoWidth===1920")
            assert s.locator("#tiles [aria-current='true']").count()==1
            first=s.get_attribute('#scout','transform')
            s.click('#cross')
            frame()
            assert s.evaluate("mark===current.joinFrame")
            assert s.get_attribute('#scout','transform')!=first
            assert s.evaluate("Math.abs(current.rows[mark][current.pair[0]+2]-current.rows[mark][current.pair[1]+2])<100")
            s.click('#forth')
            frame()
            assert s.evaluate("mark===current.joinFrame+1")
            s.click('#back')
            frame()
            assert s.evaluate("mark===current.joinFrame")
            s.evaluate('document.activeElement.blur()')
            s.keyboard.press('End')
            frame()
            assert s.evaluate('mark===current.frames-1')
            s.keyboard.press('Home')
            frame()
            assert s.evaluate('mark===0')
            visible()
            print(name,s.evaluate('current.frames'),'frames checked at both ends and across the join',flush=True)
        s.click('#next')
        assert s.evaluate('active')==0
        s.click('#prev')
        assert s.evaluate('active')==len(keys)-1
        s.select_option('#rate','0.5')
        s.click('#volume')
        s.click('#play')
        s.wait_for_function('mark>4 && !video.paused && !video.muted && video.playbackRate===0.5')
        s.click('#play')
        s.wait_for_function('video.paused')
        s.click('#volume')
        s.click('#next')
        s.click('#cross')
        frame()
        s.click('#zoommap')
        assert s.get_attribute('#zoommap','aria-pressed')=='true'
        for w in [1440,1040,800,428,390,320]:
            s.set_viewport_size({'width':w,'height':911})
            s.evaluate("Promise.all([...document.images].map(i=>i.decode()))")
            s.evaluate("window.scrollTo(0,0)")
            visible()
            s.screenshot(path=folder/f'width{w}.jpg',quality=90)
        s.click('#zoommap')
        assert s.get_attribute('#zoommap','aria-pressed')=='false'
        s.select_option('#rate','1')
        s.evaluate('document.activeElement.blur()')
        s.keyboard.press('ArrowRight')
        frame()
        assert s.evaluate('mark===Math.min(current.frames-1,current.joinFrame+current.hz*5)')
        visible()
        browser.close()
    print('Checked',len(keys),'clips, keyboard, frame stepping, sound toggle, live tracking, phone and desktop')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--preview',action='store_true')
    parser.add_argument('--shots',default='Crossings')
    options=parser.parse_args()
    base=Path('Saved/QA/Walks/Proof' if options.preview else 'Proof')
    check(base,Path('Saved/QA')/options.shots,options.preview)
