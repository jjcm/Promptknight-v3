"""Test the offline Unreal comparison, including keyboard and zoomed touch layouts."""
from pathlib import Path
from playwright.sync_api import sync_playwright
import json
import sys

book=next((k for k in ("Landmarks","Mounts","Details") if "--"+k.lower() in sys.argv),"Carving")
path=Path(f'Proof/{book}.html').resolve().as_uri()
groups=json.loads(Path(f'Proof/Validation/Island/{book}.json').read_text())
front=groups[0]['views'][0][0]
sample=groups[1]['views'][0][0]
out=Path('Saved/QA')/book
out.mkdir(exist_ok=True,parents=True)
with sync_playwright() as api:
    app=api.chromium.launch(channel='chrome',headless=True,args=['--disable-background-networking','--mute-audio'])
    page=app.new_page(viewport={'width':1440,'height':960},has_touch=True)
    page.set_default_timeout(8000)
    failures=[]
    page.on('pageerror',lambda e:failures.append(str(e)))
    page.on('requestfailed',lambda r:failures.append((r.url,r.failure)) if r.failure!='net::ERR_ABORTED' else None)
    def wait(key):
        page.wait_for_function("""key=>['a','b'].every(slot=>{
          const img=document.getElementById(slot)
          return img.src.endsWith('/'+key+'-'+slot+'.webp')&&img.complete&&img.naturalWidth===(location.pathname.endsWith('Carving.html')?1920:location.pathname.endsWith('Mounts.html')?960:1600)&&img.naturalHeight*16===img.naturalWidth*9
        })&&!document.querySelector('#stage').className""",arg=key)
        assert page.locator('#strip [aria-current=true]').count()==1
    page.goto(path+'#'+sample)
    wait(sample)
    stage=page.locator('#stage')
    n=0
    for i,group in enumerate(groups):
        page.select_option('#sites',str(i))
        for j,(key,label) in enumerate(group['views']):
            page.locator('#strip button').nth(j).click()
            wait(key)
            assert page.url==path+'#'+key and page.locator('#title').inner_text()==label
            assert page.locator('#place').inner_text()==group['name']
            assert page.evaluate("()=>document.querySelector('#a').src!==document.querySelector('#b').src")
            n+=1
    page.keyboard.press('ArrowDown')
    wait(groups[-1]['views'][0][0])
    page.click('#next')
    wait(front)
    page.click('#prev')
    wait(groups[-1]['views'][0][0])
    page.goto(path+'#'+front)
    wait(front)
    for w,h in [(1440,960),(1280,720),(1024,768),(834,1112),(768,530),(428,926),(390,844),(320,650)]:
        page.set_viewport_size(dict(width=w,height=h))
        page.click('button[data-scale="1"]')
        page.click('button[data-cut="50"]')
        page.evaluate('()=>scrollTo(0,0)')
        page.wait_for_timeout(50)
        assert page.evaluate('()=>document.documentElement.scrollWidth<=innerWidth'),w
        page.screenshot(path=str(out/f'{w}.jpg'),quality=85,full_page=True)
        x,y,dx,dy=[stage.bounding_box()[k] for k in ('x','y','width','height')]
        assert dx>280 and abs(dx/dy-16/9)<.01,w
        page.mouse.move(x+dx*.5,y+dy*.5)
        page.mouse.down()
        page.mouse.move(x+dx*.76,y+dy*.5,steps=6)
        page.mouse.up()
        assert abs(int(stage.get_attribute('aria-valuenow'))-76)<=1
        page.keyboard.press('End')
        assert stage.get_attribute('aria-valuenow')=='100'
        page.keyboard.press('Home')
        assert stage.get_attribute('aria-valuenow')=='0'
        page.keyboard.press('ArrowRight')
        assert stage.get_attribute('aria-valuenow')=='5'
        page.locator('button[data-cut="50"]').tap()
        page.locator('button[data-scale="3"]').tap()
        x,y,dx,dy=[stage.bounding_box()[k] for k in ('x','y','width','height')]
        prior=page.locator('#a').get_attribute('style')
        page.mouse.move(x+.24*dx,y+.62*dy)
        page.mouse.down()
        page.mouse.move(x+.14*dx,y+.55*dy,steps=4)
        page.mouse.up()
        assert page.locator('#a').get_attribute('style')==page.locator('#b').get_attribute('style')!=prior,(w,x,y,prior,page.locator('#a').get_attribute('style'))
        assert stage.get_attribute('aria-valuenow')=='50'
        page.click('#focus')
        assert page.evaluate("()=>document.body.classList.contains('theatre')")
        assert page.evaluate('()=>document.querySelector("#focus").getBoundingClientRect().bottom<=innerHeight')
        page.keyboard.press('Escape')
        assert page.get_attribute('#focus','aria-pressed')=='false'
    assert not failures,failures
    app.close()
print(n,'matched pairs,',len(groups),'subjects, 8 layouts. Split, zoom, pan, route and keyboard checks passed.')
