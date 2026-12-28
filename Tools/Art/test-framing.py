"""Exercise local file mode, matched seeking and all eighteen camera groups."""
from playwright.sync_api import sync_playwright
from framing_page import PROOF,ROOT,REPORT,sr


def check():
    capture=ROOT/'Saved/QA/Framing'
    errors=[]
    with sync_playwright() as p:
        chrome=p.chromium.launch(channel='chrome',args=['--disable-background-networking','--mute-audio'])
        page=chrome.new_page(viewport={'width':1440,'height':1040},reduced_motion='reduce')
        page.on('pageerror',lambda error:errors.append(str(error)))
        page.goto((PROOF/'Framing.html').as_uri()+'#1/left/79/0')
        def settled():
            page.wait_for_function("ready && !running && !waiting && videos.length===3 && videos.every(v=>v.readyState>=2 && !v.seeking && Math.abs(v.currentTime-stamp(frame))<.01)",timeout=5000)
            assert not page.locator('#warning').is_visible()
            assert not errors,errors
        ev=page.evaluate
        settled()
        assert ev('[actor,motion,frame,angle]')==[0,3,78,0]
        page.screenshot(path=capture/'page.png')
        for w in [1440,1180,1040,865,777,693,570,414,363,320]:
            page.set_viewport_size(dict(width=w,height=1078))
            assert ev('document.documentElement.scrollWidth<=innerWidth'),w
            if w==414:page.screenshot(path=capture/'small.png')
        page.set_viewport_size(dict(width=1410,height=840))
        for a in range(3):
            page.locator('#cast').select_option(str(a))
            settled()
            for i in range(6):
                page.locator('#actions button').nth(i).click()
                settled()
                assert ev('[actor,motion,frame]')==[a,i,0]
                page.locator('#seek').fill('64')
                settled()
                page.locator('#next').click()
                settled()
                assert ev('frame')==65
                page.keyboard.press('ArrowLeft')
                settled()
                assert ev('frame')==64
        for i in (1,2,0):
            page.locator('#angles button').nth(i).click()
            assert ev('angle')==i
            assert ev('videos[0].getBoundingClientRect().width>=document.querySelector(".stage").getBoundingClientRect().width-1')
            assert ev("""videos.every(v=>{
              const a=v.getBoundingClientRect(),box=v.parentElement.getBoundingClientRect();
              return Math.abs(a.height-box.height)<1 && Math.abs(a.width-16*a.height/9)<1 &&
                Math.abs(a.top-box.top)<1 && (angle===2?Math.abs(a.right-box.right)<1:Math.abs(a.left-box.left)<1);
            })""")
            if i:page.screenshot(path=capture/('angle%d.png'%i))
        page.locator('#speed').select_option('.5')
        page.locator('#play').click()
        page.wait_for_function("frame>68 && running")
        page.locator('#play').click()
        settled()
        assert ev('videos.every(v=>v.paused)')
        page.locator('#seek').fill('123')
        settled()
        page.locator('#play').click()
        page.wait_for_function("frame<20 && running")
        page.locator('#prev').click()
        settled()
        assert ev('study.clips')==sr.read(REPORT)['clips']
        chrome.close()
    print('54 films, 18 groups, 10 widths, 3 angles, matched seeks, stepping and playback passed')


if __name__=='__main__':check()
