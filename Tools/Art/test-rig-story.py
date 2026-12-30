"""Run the offline story on a local Chrome, including software-rendering fallback."""
import argparse
import io
import time
from PIL import Image, ImageChops
from pathlib import Path
from playwright.sync_api import sync_playwright

parser=argparse.ArgumentParser()
parser.add_argument('--output',default='Saved/QA/Journal/preview')
parser.add_argument('--quick',action='store_true')
parser.add_argument('--url',help='Check the hosted version of the same page')
parser.add_argument('--cover',action='store_true',help='Capture the 1200 by 630 sharing preview')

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


def until(page, condition, timeout=12000):
    # wait_for_function installs an in-page evaluator that the live site's
    # content policy rejects. Poll from the test process instead.
    deadline=time.monotonic()+timeout/1000
    while not page.evaluate(condition):
        if time.monotonic()>deadline:
            raise AssertionError('Timed out waiting for '+condition)
        page.wait_for_timeout(60)


def session(browser,full=True,no_msaa=False):
    p=browser.new_page(viewport=dict(width=1460,height=942),reduced_motion='reduce')
    errors=[]
    p.on('pageerror',lambda err:errors.append(str(err)))
    p.on('console',lambda msg:print(msg.type,msg.text[:168]) if msg.type in ('error','warning') else None)
    from urllib.parse import urlsplit
    url=options.url or entry.as_uri()
    def sent(req):
        remote=urlsplit(req.url)
        origin=urlsplit(url)
        if remote.scheme in ('http','https') and (remote.scheme,remote.netloc)!=(origin.scheme,origin.netloc):
            errors.append('external dependency')
    p.on('request',sent)
    p.on('response',lambda res:errors.append(res.status) if res.status>=400 else None)
    p.add_init_script("window.policy=[];document.addEventListener('securitypolicyviolation',e=>policy.push(e.violatedDirective))")
    if no_msaa:
        p.add_init_script("""{
          const get = HTMLCanvasElement.prototype.getContext
          HTMLCanvasElement.prototype.getContext=function(type, options){
            if(type==='webgl2'&&options?.antialias)return null
            return get.call(this,type,options)
          }
        }""")
    p.goto(url,wait_until='load')
    p.evaluate('document.fonts.ready')
    until(p,"['porter','manta'].every(i=>document.getElementById(i).dataset.state)",timeout=25000)
    status=p.evaluate("['porter','manta'].map(i=>document.getElementById(i).dataset.state)")
    assert not errors,errors
    print(status)
    p.wait_for_timeout(180)
    if not full:
        assert status==['fallback']*2
        assert p.locator('.alternate:visible').count()==2
        assert p.locator(':is(#porter,#manta) button.transport:visible').count()==0
        assert p.locator('#stride button.transport:visible').count()==1
        stride=p.locator('#stride')
        stride.locator('.jump').click()
        until(p,"document.querySelector('#stride video').paused&&!document.querySelector('#stride video').seeking")
        assert stride.locator('input').input_value()=='31'
        return
    assert status==['ready']*2, 'Expected two WebGL viewers'
    assert p.evaluate("[...document.querySelectorAll('.figure')].every(c=>c.getContext('webgl2') && !c.getContext('webgl2').isContextLost())")
    if no_msaa:
        assert p.evaluate("[...document.querySelectorAll('.figure')].every(c=>!c.getContext('webgl2').getContextAttributes().antialias)")
        print('Both figures rendered without multisampling.')
        return
    if options.cover and not options.url:
        # Render the article itself, framed for an unfurled link.
        cover=p.add_style_tag(content="""
          header.shell{position:absolute;left:72px;top:86px;z-index:1;border:none;width:auto}
          .hero>.grid:first-child{display:block;width:100%;height:650px}
          .hero .viewer{position:absolute;top:12px;right:6px;width:668px}
          .hero .stage{height:559px}
          .hero .intro{position:absolute;top:208px;left:72px;max-width:530px;z-index:1}
          h1{font-size:101px;margin:0 0 38px -10px}
          .hero .lead{font-size:21px;max-width:490px}
          .hero .stage~*,.hero .heading,.hero .reset,.hero .drag,.hero .jump,header nav,
          .hero blockquote,.hero .eyebrow,header .download{display:none}
        """)
        p.set_viewport_size(dict(width=1200,height=630))
        p.wait_for_timeout(400)
        p.screenshot(path=out/'share.png')
        cover.evaluate('element=>element.remove()')
        p.set_viewport_size(dict(width=1460,height=942))
        p.wait_for_timeout(260)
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
    until(p,"document.querySelector('#porter .frame').textContent.startsWith('019')")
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
    until(p,"Math.abs(document.querySelector('#pair').currentTime-75/24)<.05 && !document.querySelector('#pair').seeking")
    p.wait_for_timeout(100)
    p.locator('#manta').screenshot(path=out/'manta.png')
    compare_frames(start,p.locator('#manta .figure').screenshot())
    p.locator('#manta .transport').click()
    until(p,"document.querySelector('#pair').currentTime>3.3")
    p.locator('#manta .transport').click()
    assert p.locator('#pair').evaluate('v=>v.paused')
    # The matching recordings share a single video track. Exercise a cold
    # seek with preload off before either optional clip is played.
    hammer=p.get_by_role('tab',name='Hammer')
    wings=p.get_by_role('tab',name='Wings')
    swap=p.get_by_role('tab',name='Weapon swap')
    assert hammer.get_attribute('aria-selected')=='true'
    assert p.locator('#wings video,#swap video,#crouch video,#knees video,#sprint video').evaluate_all('vs=>vs.every(v=>v.readyState===0)')
    p.locator('#hammer video').scroll_into_view_if_needed()
    p.locator('#hammer video').evaluate('v=>v.currentTime=.78')
    until(p,"document.querySelector('#hammer video').videoWidth>0&&!document.querySelector('#hammer video').seeking")
    hammer.press('ArrowRight')
    assert swap.get_attribute('aria-selected')=='true'
    assert p.evaluate("document.activeElement.id==='tab-swap' && location.hash==='#swap'")
    assert p.locator('#hammer video').evaluate('v=>v.paused')
    s=p.locator('#swap')
    s.locator('.jump').click()
    until(p,"document.querySelector('#swap video').readyState>=2&&!document.querySelector('#swap video').seeking")
    assert s.locator('.frame').inner_text()=='Tick 181'
    assert s.locator('input').input_value()=='45'
    snap=s.locator('video').evaluate('v=>v.currentTime')
    assert abs(snap-(45+.35)/12)<.001
    compare=s.locator('video').screenshot()
    s.locator('input').press('ArrowLeft')
    until(p,"document.querySelector('#swap .frame').textContent==='Tick 180'&&!document.querySelector('#swap video').seeking")
    assert abs(snap-s.locator('video').evaluate('v=>v.currentTime')-1/12)<.001
    assert compare!=s.locator('video').screenshot()
    s.locator('.jump').click()
    until(p,"document.querySelector('#swap .frame').textContent==='Tick 181'&&!document.querySelector('#swap video').seeking")
    p.locator('#grip').screenshot(path=out/'swap.png')
    s.locator('.transport').click()
    until(p,"document.querySelector('#swap video').currentTime>4")
    wings.click()
    assert s.locator('video').evaluate('v=>v.paused')
    p.locator('#wings .jump').click()
    until(p,"document.querySelector('#wings video').readyState>=2&&!document.querySelector('#wings video').seeking")
    assert abs(p.locator('#wings video').evaluate('v=>v.currentTime')-(182+.35)/30)<.001
    assert p.locator('#wings .frame').inner_text()=='183 / 397'
    for w in (1440,819,390,320):
        p.set_viewport_size(dict(width=w,height=850))
        assert p.locator('#grip .tests, #grip .choice, #wings .timeline').evaluate_all(
            'items=>items.every(n=>n.scrollWidth<=n.clientWidth+1&&n.getBoundingClientRect().right<=innerWidth+1)'),w
        p.locator('#grip').screenshot(path=out/f'wings{w}.png')
    wings.press('ArrowRight')
    crouch=p.locator('#crouch')
    assert p.evaluate("document.activeElement.id==='tab-crouch' && location.hash==='#crouch'")
    crouch.locator('.jump').click()
    until(p,"document.querySelector('#crouch video').readyState>=2&&!document.querySelector('#crouch video').seeking")
    assert abs(crouch.locator('video').evaluate('v=>v.currentTime')-(33+.35)/16)<.001
    assert crouch.locator('.frame').inner_text()=='34 / 64'
    crouch.locator('input').press('ArrowRight')
    until(p,"document.querySelector('#crouch .frame').textContent==='35 / 64'&&!document.querySelector('#crouch video').seeking")
    for w in (320,350,390,768,1440):
        p.set_viewport_size(dict(width=w,height=900))
        assert p.locator('#grip .choice,#crouch .timeline,#crouch .readings div').evaluate_all(
            'items=>items.every(n=>n.scrollWidth<=n.clientWidth+1&&n.getBoundingClientRect().right<=innerWidth+1)'),w
        if w in (320,390,1440):p.locator('#grip').screenshot(path=out/f'crouch{w}.png')
    p.get_by_role('tab',name='Crouch').press('ArrowRight')
    knees=p.locator('#knees')
    assert p.evaluate("document.activeElement.id==='tab-knees' && location.hash==='#knees'")
    knees.locator('.jump').click()
    until(p,"document.querySelector('#knees video').readyState>=2&&!document.querySelector('#knees video').seeking")
    assert abs(knees.locator('video').evaluate('v=>v.currentTime')-4.935)<.001
    assert knees.locator('.frame').inner_text()=='50 / 57'
    for w in (320,350,390,420,432,500,540,768,1440):
        p.set_viewport_size(dict(width=w,height=930))
        assert p.locator('#grip .choice,#knees .timeline,#knees .readings div').evaluate_all(
            'items=>items.every(n=>n.scrollWidth<=n.clientWidth+1&&n.getBoundingClientRect().right<=innerWidth+1)'),w
        if w in (320,390,1440):p.locator('#grip').screenshot(path=out/f'knees{w}.png')
    before=knees.locator('video').screenshot()
    knees.locator('input').press('ArrowRight')
    until(p,"document.querySelector('#knees .frame').textContent==='51 / 57'&&!document.querySelector('#knees video').seeking")
    compare_frames(before,knees.locator('video').screenshot())
    p.get_by_role('tab',name='Knees').press('ArrowRight')
    sprint=p.locator('#sprint')
    assert p.evaluate("document.activeElement.id==='tab-sprint' && location.hash==='#sprint'")
    sprint.locator('.jump').click()
    until(p,"document.querySelector('#sprint video').readyState>=2&&!document.querySelector('#sprint video').seeking")
    assert abs(sprint.locator('video').evaluate('v=>v.currentTime')-(14+.35)/16)<.001
    assert sprint.locator('.frame').inner_text()=='15 / 56'
    for w in (320,350,390,420,432,500,520,521,570,600,601,768,960,1440):
        p.set_viewport_size(dict(width=w,height=930))
        assert p.locator('#grip .choice,#grip .choice button,#sprint .timeline,#sprint .readings div').evaluate_all(
            'items=>items.every(n=>n.scrollWidth<=n.clientWidth+1&&n.getBoundingClientRect().right<=innerWidth+1)'),w
        if w in (320,390,768,1440):p.locator('#grip').screenshot(path=out/f'sprint{w}.png')
    before=sprint.locator('video').screenshot()
    sprint.locator('input').press('ArrowRight')
    until(p,"document.querySelector('#sprint .frame').textContent==='16 / 56'&&!document.querySelector('#sprint video').seeking")
    compare_frames(before,sprint.locator('video').screenshot())
    p.set_viewport_size(dict(width=320,height=850))
    p.get_by_role('tab',name='Sprint').press('Home')
    assert hammer.get_attribute('aria-selected')=='true'
    p.evaluate("location.hash='swap'")
    until(p,"document.querySelector('#tab-swap').getAttribute('aria-selected')==='true'")
    assert s.locator('.timeline').evaluate('n=>n.scrollWidth<=n.clientWidth+1')
    p.locator('#grip').screenshot(path=out/'swap320.png')
    p.set_viewport_size(dict(width=1440,height=940))
    hammer.click()
    stride=p.locator('#stride')
    stride.locator('.jump').click()
    until(p,"document.querySelector('#stride video').paused && !document.querySelector('#stride video').seeking")
    frame=stride.locator('input')
    assert frame.input_value()=='31' and stride.locator('.frame').inner_text()=='32 / 96'
    before=stride.locator('video').evaluate('v=>v.currentTime')
    frame.press('ArrowLeft')
    until(p,"document.querySelector('#stride input').value==='30'&&!document.querySelector('#stride video').seeking")
    assert abs(before-stride.locator('video').evaluate('v=>v.currentTime')-1/24)<.001
    stride.locator('.transport').click()
    until(p,"document.querySelector('#stride video').currentTime>1.6")
    stride.locator('.transport').click()
    assert stride.locator('video').evaluate('v=>v.paused&&v.videoWidth===1392')
    stride.locator('.jump').click()
    until(p,"!document.querySelector('#stride video').seeking")
    stride.screenshot(path=out/'stride.png')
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
    assert p.evaluate('window.policy')==[], 'Content policy violation'
    p.get_by_role('link',name='Compare both fits frame by frame').click()
    # The peak stills are served in the HTML. Wait until the subsequent frame
    # set has installed the controls before decoding or switching frames.
    p.locator('#play').wait_for(state='visible')
    p.locator('#before[src]').wait_for(state='visible')
    p.evaluate('Promise.all([...document.images].map(i=>i.decode()))')
    assert p.locator('#left').inner_text() == '3.63×'
    p.locator('#skin').click()
    p.locator('#prev').click()
    assert p.locator('#timeline').input_value() == '36'
    p.locator('#heat').click()
    p.locator('#peak').click()
    p.evaluate('Promise.all([...document.images].map(i=>i.decode()))')
    assert p.locator('#timeline').input_value() == '0'
    assert not errors, errors
    assert p.evaluate('window.policy')==[], 'Content policy violation on recovery report'
    if options.url and not no_msaa:
        # The first frame, measurements and return link must also work on
        # slow connections when the interactive playback cannot load.
        still=browser.new_page(java_script_enabled=False,viewport=dict(width=350,height=800))
        still.goto(p.url,wait_until='load')
        assert still.locator('#left').inner_text()=='3.63×' and still.locator('#right').inner_text()=='1.31×'
        assert still.locator('button:visible, input:visible').count()==0
        assert still.locator('img[src]').count()==2
        assert still.evaluate('Array.from(document.images).every(i=>i.naturalWidth && i.complete)')
        assert still.evaluate('document.documentElement.scrollWidth<=innerWidth')
        assert still.locator('a[href="/rigging#repair"]').is_visible()
        still.locator('summary').click()
        with still.expect_download() as report:
            still.locator('a[download]').click()
        assert report.value.path().read_bytes()==(entry.parent/'FromPrompt/recovery.json').read_bytes()
        still.screenshot(path=out/'stills350.png',full_page=True)
        still.goto(url+'#wings',wait_until='load')
        assert still.locator('#grip [role=tablist]').is_hidden()
        assert still.locator('#grip article:visible video[controls]:visible').count()==6
        assert still.evaluate('document.documentElement.scrollWidth<=innerWidth')
        still.close()
        # Deep links should arrive at the right study, with other recordings
        # still unloaded. Stop and resume playback using the same buttons.
        linked=browser.new_page(viewport=dict(width=390,height=840),reduced_motion='no-preference')
        linked.goto(url+'#wings',wait_until='load')
        linked.evaluate('document.fonts.ready')
        until(linked,"document.querySelector('#tab-wings').getAttribute('aria-selected')==='true'")
        linked.locator('#wings video').scroll_into_view_if_needed()
        until(linked,"document.querySelector('#wings video').currentTime>.12")
        assert linked.locator('#swap video').evaluate('v=>v.paused&&v.readyState===0')
        linked.locator('#wings .jump').click()
        until(linked,"document.querySelector('#wings video').paused&&!document.querySelector('#wings video').seeking")
        assert linked.locator('#wings .frame').inner_text()=='183 / 397'
        linked.get_by_role('tab',name='Weapon swap').click()
        linked.locator('#swap video').scroll_into_view_if_needed()
        until(linked,"document.querySelector('#swap video').currentTime>.12")
        assert linked.locator('#wings video').evaluate('v=>v.paused')
        linked.close()
    print('Passed comparisons, recovery report, GPU heat, joint overlay, synchronized scrubbing and film playback.')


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
