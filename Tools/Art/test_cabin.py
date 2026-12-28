"""Exercise the local side-by-side player at desktop, tablet and phone sizes."""
from pathlib import Path
import json
import hashlib
from playwright.sync_api import sync_playwright

ROOT=Path(__file__).resolve().parents[2]
archive=ROOT/'Proof'
folder=ROOT/'Saved/QA/RiderPlayer'
folder.mkdir(exist_ok=True)
report=json.loads((archive/'Validation/Island/Riders321.json').read_text())
assert report['frames']==2520 and report['hz']==60 and report['duration']==42
assert hashlib.sha256((archive/'Motors/Riders.mp4').read_bytes()).hexdigest()==report['sha256']
assert (archive/'Cabin.html').read_bytes()==Path(__file__).with_name('cabin.html').read_bytes()
address=(archive/'Cabin.html').as_uri()
with sync_playwright() as api:
    app=api.chromium.launch(channel='chrome',headless=True,args=['--disable-background-networking','--mute-audio'])
    p=app.new_page(viewport={'width':1536,'height':980})
    errors=[]
    p.on('pageerror',lambda e:errors.append(str(e)))
    p.on('requestfailed',lambda q:errors.append((q.url,q.failure)) if q.resource_type!='media' else None)
    p.set_default_timeout(8000)
    def wait(f=None):
        p.wait_for_function('''f=>{
            const v=document.querySelector("video")
            return v.readyState>=2&&!v.seeking&&(f===null||Math.floor(v.currentTime*60+.0001)===f)
        }''',arg=f)
    def check(mode):
        result=p.evaluate('''mode=>{
            const screen=document.querySelector('#screen'),v=document.querySelector('video')
            const rect=screen.getBoundingClientRect(),movie=v.getBoundingClientRect()
            const clip=[...document.querySelectorAll('button')].filter(b=>b.offsetWidth && b.scrollWidth>b.clientWidth+1)
            return [document.documentElement.scrollWidth<=innerWidth,screen.dataset.mode===mode,
                  Math.abs(rect.width/rect.height- (mode==='both'?32/9:16/9))<.003,
                  Math.abs(movie.width/rect.width-(mode==='both'?1:2))<.001,
                  Math.abs(movie.left-rect.left+(mode==='after'?rect.width:0))<1,
                  clip.map(b=>b.textContent),v.videoWidth,v.videoHeight,Math.round(v.duration*60)]
        }''',mode)
        assert result==[True]*5+[[],3200,900,2520],(p.viewport_size,result)
    p.goto(address)
    wait(201)
    p.evaluate('document.fonts.ready')
    assert p.locator('#crew button').count()==6
    assert p.evaluate('Array.from(document.images).every(i=>i.naturalWidth>0)')
    for i,entry in enumerate(report['takes']):
        p.locator('#crew button').nth(i).click()
        wait(i*420)
        assert p.locator('#name').text_content()==entry['title']
        assert p.locator('#crew button[aria-pressed=true]').count()==1
        p.locator('#next').click()
        wait(420*i+1)
        p.locator('#back').click()
        wait(i*420)
        assert p.url.endswith('#'+entry['name']+'/both/0')
    p.keyboard.press('2')
    wait(420)
    p.keyboard.press('ArrowRight')
    wait(421)
    p.locator('#scrub').focus()
    p.keyboard.press('ArrowLeft')
    wait(420)
    p.locator('#speed').select_option('.25')
    assert p.evaluate('document.querySelector("video").playbackRate')==.25
    p.locator('#sound').click()
    p.locator('#repeat').click()
    assert p.evaluate('!document.querySelector("video").muted')
    p.locator('#scrub').evaluate("(e)=>{e.value='837';e.dispatchEvent(new Event('input'))}")
    wait(837)
    p.locator('#play').click()
    p.wait_for_function('document.querySelector("video").currentTime<7.7')
    p.locator('#play').click()
    assert p.evaluate('document.querySelector("video").paused')
    p.locator('#repeat').click()
    p.locator('#sound').click()
    p.locator('#speed').select_option('1')
    p.locator('#expand').click()
    p.wait_for_function('!!document.fullscreenElement')
    p.locator('#expand').click()
    p.wait_for_function('!document.fullscreenElement')
    p.goto(address+'#twins/both/162')
    wait(162)
    for w,h in [(1920,1080),(1536,980),(1366,768),(1024,768),(820,1050),(650,920),(414,836),(375,812),(320,680)]:
        p.set_viewport_size(dict(width=w,height=h))
        for mode in ['both','before','after']:
            p.locator('button[data-mode='+mode+']').click()
            wait(162)
            check(mode)
            if w in (1536,1024,375,320) and mode!='before':
                p.evaluate('window.scrollTo(0,0)')
                p.screenshot(path=str(folder/f'{mode}-{w}.jpg'),quality=89,full_page=True)
        print('Checked',w,flush=True)
    p.goto('about:blank')
    p.goto(address)
    wait(201)
    check('after')
    p.goto(address+'#bugs/before/167')
    wait(1427)
    check('before')
    assert not errors,errors
    app.close()
print('Crew navigation, frame stepping, scrubbing, speed, sound, looping, fullscreen, links and all crops passed.')
