"""Verify the local climb viewer and all frame pairs without a web server."""
import json
from PIL import Image
from playwright.sync_api import sync_playwright
from roster import ROOT

PROOF=ROOT/'Proof'



def check(name='Climb'):
    grip=name=='Grip'
    assets='Grip' if grip else 'Sections'
    save=ROOT/'Saved/QA'/name
    save.mkdir(parents=True,exist_ok=True)
    src=(PROOF/(name+'.html')).as_uri()
    urls=[]
    frames=0
    with sync_playwright() as api:
        browser=api.chromium.launch(channel='chrome',args=['--mute-audio','--disable-background-networking'])
        page=browser.new_page(viewport=dict(width=1440,height=960))
        page.set_default_timeout(7000)
        page.on('pageerror',lambda exc:urls.append(str(exc)))
        page.on('requestfailed',lambda req:urls.append(req.url))
        page.on('console',lambda e:urls.append(e.text) if e.type=='error' else None)
        page.goto(src+('#high' if grip else '#sumi'))
        page.evaluate('document.fonts.ready')
        page.wait_for_function("()=>document.querySelector('#tick').dataset.frame==='"+('103' if grip else '74')+"'")
        shots=page.evaluate('shots')
        assert len(shots)==len(page.locator('#shots button').all())==(5 if grip else 9)
        assert page.locator('#name').inner_text().upper()==('BUOY BOLT' if grip else 'SUMI')
        assert (PROOF/assets/'Grip.mp4').stat().st_size>10000
        for i,s in enumerate(shots):
            tab=page.locator('#shots button').nth(i)
            tab.click()
            page.wait_for_function('()=>images.size===shot.end-shot.start+1 && [...images.values()].every(i=>i.naturalWidth===1824&&i.naturalHeight===513)')
            assert page.url==src+'#'+s['id']
            assert page.locator('#tick').get_attribute('data-frame')==str(s['mark'])
            assert page.locator('#message').text_content()==''
            assert tab.get_attribute('aria-pressed')=='true'
            assert page.locator('#save').get_attribute('href')==f'{assets}/Grip{i+1}.jpg'
            assert (PROOF/f'{assets}/Grip{i+1}.jpg').is_file()
            for t in range(s['start'],s['end']+1):
                with Image.open(PROOF/assets/'Frames'/f'{s["id"]}-{t}.webp') as view:
                    assert view.size==(1824,513)
                frames+=1
            page.locator('#next').click()
            assert page.locator('#tick').get_attribute('data-frame')==str(s['mark']+1)
            page.keyboard.press('ArrowLeft')
            assert page.locator('#tick').get_attribute('data-frame')==str(s['mark'])
            page.locator('#prev').click()
            assert page.locator('#tick').get_attribute('data-frame')==str(s['mark']-1)
            page.locator('#play').click()
            page.wait_for_function('()=>frame>shot.mark+1')
            page.keyboard.press('c')
            assert page.locator('#tick').get_attribute('data-frame')==str(s['mark'])
            assert page.locator('#play').get_attribute('aria-pressed')=='false'
        for width,height,idx in [(1440,930,0),(1215,846,1),(768,980,4),(390,844,4),(340,696,len(shots)-1)]:
            page.set_viewport_size(dict(width=width,height=height))
            page.locator('#shots button').nth(idx).click()
            page.wait_for_function('()=>images.size===shot.end-shot.start+1 && [...images.values()].every(i=>i.naturalWidth>0)')
            assert page.evaluate('document.documentElement.scrollWidth<=innerWidth'),width
            page.evaluate('window.scrollTo(0,0)')
            page.screenshot(path=save/f'{width}.png',full_page=True)
            boxes=[page.locator(q).bounding_box() for q in ['#old','#new']]
            if width<650:assert boxes[0]['y']+boxes[0]['height']<=boxes[1]['y']
            else:assert boxes[0]['x']+boxes[0]['width']<=boxes[1]['x']
            assert page.evaluate('()=>{const a=document.querySelector("#shots [aria-pressed=true]").getBoundingClientRect();return a.left>=0&&a.right<=innerWidth}')
        page.locator('#speed').select_option('1')
        page.locator('#seek').focus()
        page.keyboard.press('Home')
        assert page.locator('#tick').get_attribute('data-frame')==str(shots[-1]['start'])
        page.keyboard.press('End')
        assert page.locator('#tick').get_attribute('data-frame')==str(shots[-1]['end'])
        page.keyboard.press('Space')
        page.wait_for_function('()=>frame<shot.end')
        page.locator('#jump').click()
        assert page.locator('#tick').get_attribute('data-frame')==str(shots[-1]['mark'])
        assert not urls,urls[:6]
        browser.close()
    print('Passed',frames,'frame pairs,',len(shots),'chapters, 5 widths, step, scrub, speed, playback and key controls.')


if __name__=='__main__':
    check()
    check('Grip')
