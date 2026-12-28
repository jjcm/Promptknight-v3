"""Open the movement player from disk, check the clips, timing, comparisons and layouts."""
from pathlib import Path
import json, argparse
from playwright.sync_api import sync_playwright
from roster import ROOT
from travel import inspect,PROOF

def main(quick):
    reels=inspect(media=not quick)
    caps=ROOT/'Saved/QA/Travel'
    caps.mkdir(exist_ok=True,parents=True)
    issues=[]
    with sync_playwright() as p:
        browser=p.chromium.launch(channel='chrome',args=['--disable-background-networking','--disable-gpu','--mute-audio'])
        page=browser.new_page(viewport={'width':1440,'height':960}, reduced_motion='reduce')
        page.on('pageerror',lambda e:issues.append(str(e)))
        page.on('requestfailed',lambda r:issues.append(r.url+' '+str(r.failure)) if 'ERR_ABORTED' not in str(r.failure) else None)
        page.set_default_timeout(30000)
        def wait():
            page.wait_for_function('''()=>!busy&&!fault&&!run&&visible().every(v=>!v.seeking && v.readyState>=2 && Math.floor(v.currentTime*fps)===frame)''')
        def key(k):
            page.keyboard.press(k)
            wait()
        def click(k):
            print('click',k,flush=True)
            page.locator('#'+k).click()
            wait()
        def check_size(w):
            page.set_viewport_size(dict(width=w,height=990))
            page.wait_for_timeout(90)
            metrics=page.evaluate('''()=>[document.documentElement.scrollWidth,
                Array.from(document.querySelectorAll('.toolbar,.controls,.readouts,.title,header>div,.actions,.filters,.player,#pickSide,.action')).filter(e=>e.clientWidth && e.scrollWidth>e.clientWidth+1).map(e=>e.id||e.className)]''')
            assert metrics==[w,[]],(w,metrics)
        def snap(name):
            page.screenshot(path=caps/(name+'.png'),full_page=True)
        try:
            file=(PROOF/'Travel.html').as_uri()
            page.goto(file)
            wait()
            page.evaluate("document.fonts.ready")
            snap('open')
            print('single',page.evaluate('[primary,second,frame]'),flush=True)
            for w in [320,375,460,539,550,715,765,850,992,1010,1220,1440]:check_size(w)
            key('ArrowRight')
            assert page.evaluate('frame')==1
            page.locator('#range').evaluate("e=>{e.value=119;e.dispatchEvent(new Event('input'));e.dispatchEvent(new Event('change'))}")
            wait()
            click('pair')
            assert page.evaluate('[primary,second,frame]')==['sol','sol_meshy',119]
            snap('match')
            click('swap')
            assert page.evaluate('[primary,second,frame]')==['sol_meshy','sol',119]
            click('right')
            page.locator('[data-skin="dash"]').click()
            wait()
            page.locator('#search').fill('octopus')
            page.locator('[data-skin="sumi"]').click()
            wait()
            assert page.evaluate('[primary,second,frame]')==['sol_meshy','sumi',119]
            page.locator('#search').fill('zzzzzz')
            page.locator('#empty button').click()
            assert page.locator('.person').count()==39
            page.select_option('#shapes','Serpent')
            assert page.locator('.person').count()==2
            page.select_option('#shapes','')
            for w in [320,375,460,539,550,715,765,850,992,1010,1220,1440]:
                check_size(w)
                if w==375:snap('mobile')
            click('fit')
            snap('fit')
            click('mute')
            assert page.evaluate('!a.muted&&b.muted')
            page.select_option('#rate','0.5')
            click('loop')
            page.locator('[data-chapter="3"]').click()
            page.wait_for_function("run&&frame>165&&Math.abs(a.currentTime-b.currentTime)<.06")
            page.keyboard.press('Space')
            wait()
            assert page.evaluate("selected===3&&loop&&frame>=158&&a.playbackRate===.5")
            snap('steering')
            click('loop')
            click('help')
            assert page.locator('dialog').is_visible()
            page.keyboard.press('Escape')
            click('compare')
            assert not page.locator('#other').is_visible()
            key('End')
            assert page.evaluate('frame===283')
            key('Home')
            assert page.evaluate('frame===0')
            print('controls ok',flush=True)
            for i,k in enumerate(reels['cast']):
                if quick and k not in ('sumi','guest_moss'):continue
                peer='dash'if k!='dash'else 'kite'
                n=[9,38,119,204,282][i%5]
                page.goto(file+f'#{k}/{peer}/{n}')
                page.wait_for_function('v=>primary===v[0]&&second===v[1]&&frame===v[2]',arg=[k,peer,n])
                wait()
                assert page.evaluate("a.videoWidth===1152 && b.videoWidth===1152 && a.paused && b.paused")
                key('ArrowRight')
                assert page.evaluate('frame')==n+1
                assert not issues,issues
            assert not issues,issues
            print('file links and sync ok',flush=True)
        except Exception:
            print('page issues',issues,'state',page.evaluate("()=>[location.hash, $('status').textContent,busy,run,frame,selected,loop,visible().map(v=>[v.currentTime,v.paused,v.playbackRate,v.seeking,v.readyState])]"),flush=True)
            snap('error')
            raise
        finally:browser.close()

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--quick',action='store_true')
    main(p.parse_args().quick)
