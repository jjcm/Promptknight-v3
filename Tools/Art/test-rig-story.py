"""Run the offline story on a local Chrome, including software-rendering fallback."""
import argparse
import io
from PIL import Image, ImageChops
from pathlib import Path
from playwright.sync_api import sync_playwright

parser=argparse.ArgumentParser()
parser.add_argument('--output',default='Saved/QA/Journal/preview')
parser.add_argument('--quick',action='store_true')
options=parser.parse_args()
entry=Path('Proof/FromPrompt.html').resolve()
out=Path(options.output)
out.mkdir(parents=True,exist_ok=True)


def compare_frames(a,b):
    # Check the rendered canvas too. A blank WebGL drawing buffer can
    # leave a convincing stage, frame number and working controls.
    first,second=[Image.open(io.BytesIO(x)).convert('RGB') for x in (a,b)]
    assert first.size==second.size
    changed=ImageChops.difference(first,second).convert('L').histogram()
    assert sum(changed[10:])>sum(changed)*.01, 'Unexpectedly static surface'


def session(browser,full=True,no_msaa=False):
    p=browser.new_page(viewport=dict(width=1460,height=942),reduced_motion='reduce')
    errors=[]
    p.on('pageerror',lambda err:errors.append(str(err)))
    p.on('console',lambda msg:print(msg.type,msg.text[:168]) if msg.type in ('error','warning') else None)
    p.on('request',lambda req:errors.append('external dependency') if req.url.startswith(('http:','https:')) else None)
    if no_msaa:
        p.add_init_script("""{
          const get = HTMLCanvasElement.prototype.getContext
          HTMLCanvasElement.prototype.getContext=function(type, options){
            if(type==='webgl2'&&options?.antialias)return null
            return get.call(this,type,options)
          }
        }""")
    p.goto(entry.as_uri(),wait_until='load')
    p.evaluate('document.fonts.ready')
    p.wait_for_function("['porter','manta'].every(i=>document.getElementById(i).dataset.state)",timeout=25000)
    status=p.evaluate("['porter','manta'].map(i=>document.getElementById(i).dataset.state)")
    assert not errors,errors
    print(status)
    p.wait_for_timeout(180)
    if not full:
        assert status==['fallback']*2
        assert p.locator('.alternate:visible').count()==2
        assert p.locator('button.transport:visible').count()==0
        return
    assert status==['ready']*2, 'Expected two WebGL viewers'
    assert p.evaluate("[...document.querySelectorAll('.figure')].every(c=>c.getContext('webgl2') && !c.getContext('webgl2').isContextLost())")
    if no_msaa:
        assert p.evaluate("[...document.querySelectorAll('.figure')].every(c=>!c.getContext('webgl2').getContextAttributes().antialias)")
        print('Both figures rendered without multisampling.')
        return
    p.screenshot(path=out/'start.png')
    for w,h in ((1460,942),(920,850),(819,943),(430,884),(390,844),(355,760),(320,712)):
        p.set_viewport_size(dict(width=w,height=h))
        p.wait_for_timeout(140)
        over=p.evaluate("""[...document.querySelectorAll('main button,main a,h1,h2,main video,header a,header nav,footer a,.viewer,.stat,.timeline')].filter(e=>{
            const r=e.getBoundingClientRect()
            return r.width>0&&(r.left<-2||r.right>innerWidth+2)
        }).map(e=>[e.tagName,e.className,e.textContent.slice(0,28)])""")
        assert not over,(w,over)
        if w in (1460,819,390,320):p.screenshot(path=out/f'story{w}.png',full_page=True)
        for selector in ('#porter .choice','#manta .choice','.timeline'):
            el=p.locator(selector).first
            assert el.evaluate('n=>n.scrollWidth<=n.clientWidth+1'),(selector,w)
        print('checked',w)
    p.set_viewport_size(dict(width=1440,height=940))
    p.get_by_role('button',name='Inspect first fit').click()
    p.wait_for_function("document.querySelector('#porter .frame').textContent.startsWith('019')")
    assert '23 joints' in p.locator('#porter .count').inner_text().lower()
    p.locator('#porter .viewer').screenshot(path=out/'stress.png')
    before=p.locator('#porter .figure').screenshot()
    p.get_by_role('button',name='Inspect repair').click()
    p.wait_for_timeout(105)
    p.locator('#porter .viewer').screenshot(path=out/'repair.png')
    compare_frames(before,p.locator('#porter .figure').screenshot())
    p.locator('#porter [data-layer="1"]').click()
    p.locator('#porter .figure').press('ArrowLeft')
    p.locator('#porter .viewer').screenshot(path=out/'bones.png')
    p.locator('#manta').scroll_into_view_if_needed()
    start=p.locator('#manta .figure').screenshot()
    p.locator('#manta input').fill('75')
    p.wait_for_function("Math.abs(document.querySelector('#pair').currentTime-75/24)<.05 && !document.querySelector('#pair').seeking")
    p.wait_for_timeout(100)
    p.locator('#manta').screenshot(path=out/'manta.png')
    compare_frames(start,p.locator('#manta .figure').screenshot())
    p.locator('#manta .transport').click()
    p.wait_for_function("document.querySelector('#pair').currentTime>3.3")
    p.locator('#manta .transport').click()
    assert p.locator('#pair').evaluate('v=>v.paused')
    p.locator('#grip video').scroll_into_view_if_needed()
    p.locator('#grip video').evaluate('v=>v.currentTime=.78')
    p.wait_for_function("document.querySelector('#grip video').videoWidth>0&&!document.querySelector('#grip video').seeking")
    if not options.quick:assert (entry.parent.parent/'Skills/prompt-to-rig.zip').is_file()
    assert not errors,errors
    assert p.evaluate("[...document.querySelectorAll('.figure')].every(c=>!c.getContext('webgl2').isContextLost())")
    if not options.quick:
        with p.expect_download() as received:
            p.get_by_role('link',name='Download the skill').click()
        local=entry.parent.parent/'Skills/prompt-to-rig.zip'
        assert received.value.path().read_bytes()==local.read_bytes()
        p.locator('#porter .figure').evaluate("c=>c.getContext('webgl2').getExtension('WEBGL_lose_context').loseContext()")
        p.locator('#porter .alternate').wait_for(state='visible')
        assert p.locator('#porter [data-replay]:visible').count()==0
        assert p.locator('#manta').get_attribute('data-state')=='ready'
    assert not errors,errors
    print('Passed two comparisons, GPU heat, joint overlay, synchronized scrubbing and film playback.')


with sync_playwright() as pw:
    def run(full,no_msaa=False):
        args=['--disable-background-networking','--mute-audio']
        if not full:args.append('--disable-webgl')
        browser=pw.chromium.launch(channel='chrome',headless=True,args=args)
        try:session(browser,full,no_msaa)
        finally:browser.close()
    run(True)
    if not options.quick:
        run(True,True)
        run(False)
