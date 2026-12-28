"""Check the two maps against recorded samples, controls, seeking and responsive layouts."""
from pathlib import Path
import json,sys
from playwright.sync_api import sync_playwright

root=Path(__file__).resolve().parents[2]
solo='--solo' in sys.argv
title,proof=('Solo','SoloOpening') if solo else ('Flights','LandingPace')
report=json.loads((root/f'Proof/Validation/Island/{proof}.json').read_text())
qa=root/f'Saved/QA/{title}'
qa.mkdir(exist_ok=True,parents=True)
with sync_playwright() as pw:
    app=pw.chromium.launch(channel='chrome',headless=True,args=['--disable-background-networking','--mute-audio'])
    page=app.new_page(viewport={'width':1370,'height':928})
    failures=[]
    page.on('pageerror',lambda e:failures.append(str(e)))
    page.on('requestfailed',lambda req:failures.append(req.url))
    page.goto((root/f'Proof/{title}.html').as_uri())
    page.wait_for_function("ready && map.naturalWidth>0")
    page.evaluate('document.fonts.ready')
    data=page.evaluate('meta')
    assert data['selected']==report['primary']
    assert len(data['seeds'])==report['sampleCount']
    field=data.get('field',32)
    tested=0
    for k,seed in enumerate(data['seeds']):
        page.select_option('#seed',str(seed))
        page.wait_for_function("n=>ready&&seed===n",arg=seed)
        for count in data['routes'][1:]:
            if solo:assert page.input_value('#route')==str(count)
            else:page.select_option('#route',str(count))
            page.wait_for_function('n=>ready&&right===n',arg=count)
            for t in [0,30,120,360,540]:
                page.locator('[data-t="%d"]'%t).click()
                assert page.evaluate('elapsed')==t
                numbers=page.evaluate("['aliveA','aliveB'].map(i=>Number(by(i).textContent))")
                for n,sites in zip(numbers,[data['routes'][0],count]):
                    r=report['groups'][str(sites)]['runs'][k]
                    assert r['seed']==seed and r['route']==(18 if solo else sites)
                    if t==0:assert n==r['field']==field
                    lo,hi=[next(v for s,v in reversed(r['knockouts']) if s<=t+dt) for dt in (-3,3)] if t>0 else (field,field)
                    assert hi<=n<=lo,(t,n,lo,hi)
                tested+=1
            page.locator('#finale').click()
            assert int(page.inner_text('#aliveB')) in [1,2]
            page.locator('[data-t="0"]').click()
            assert page.evaluate('n=>spots.every(x=>x.length===n)',field)
            page.locator('#action').click()
            assert page.evaluate('records.some(r=>r.frames[frameAt(r.frames,elapsed)].firing)')
    page.select_option('#seed',str(data['seeds'][0]))
    if not solo:page.select_option('#route',str(data['selected']))
    page.locator('[data-t="30"]').click()
    page.locator('#chart').focus()
    page.keyboard.press('ArrowRight')
    assert page.evaluate('elapsed')==31
    page.keyboard.press('Shift+ArrowRight')
    assert page.evaluate('elapsed')==46
    page.keyboard.press('End')
    assert page.evaluate('elapsed===end && !active && spots.every(a=>!a.length)')
    page.keyboard.press('Home')
    page.select_option('#rate',label='24×')
    page.locator('#play').click()
    page.wait_for_function('active&&elapsed>=3')
    page.locator('#play').click()
    assert page.evaluate('!active&&speed===24')
    page.locator('[data-t="30"]').click()
    page.locator('#back').click()
    assert page.evaluate('elapsed')==15
    page.locator('#fwd').click()
    assert page.evaluate('elapsed')==30
    page.locator('#trails').click()
    assert page.get_attribute('#trails','aria-pressed')=='false'
    page.locator('#trails').click()
    for side,label in enumerate(['A','B']):
        if solo:page.select_option('#focus','0')
        s=page.evaluate('i=>spots[i].find(p=>p[0]>0)',side)
        page.locator('#'+label.lower()).click(position={'x':s[1],'y':s[2]})
        assert page.inner_text('#detail'+label)
    page.keyboard.press('Escape')
    if solo:
        page.select_option('#focus','10')
        page.evaluate('manual(23)')
        assert page.evaluate("person===10 && location.hash.endsWith('/23/10')")
        assert all('Bot 10' in page.inner_text('#detail'+label) for label in ['A','B'])
        assert page.evaluate("spots.every(a=>a.length<15)")
        page.screenshot(path=qa/'Door.jpg',full_page=True,quality=93)
        page.keyboard.press('Escape')
        assert page.evaluate("person===0 && spots.every(a=>a.length>40)")
    for w,h in [(1520,1000),(1366,768),(1280,720),(1100,810),(1024,768),(768,1024),(640,780),(430,930),(390,844),(320,620)]:
        page.set_viewport_size({'width':w,'height':h})
        size=page.evaluate('[document.body.scrollWidth,...[by("a"),by("b")].map(m=>[m.clientWidth,m.clientHeight])]')
        assert size[0]<=w and size[1]==size[2] and abs(size[1][0]-size[1][1])<=1 and size[1][0]>135,(w,size)
        rail=page.locator('#chart')
        rail.scroll_into_view_if_needed()
        r=rail.bounding_box()
        page.mouse.move(r['x']+r['width']*.25,r['y']+22)
        page.mouse.down()
        page.mouse.move(r['x']+r['width']*.471,r['y']+23,steps=3)
        page.mouse.up()
        assert abs(page.evaluate('elapsed/end')-.471)<.005
        page.evaluate('window.scrollTo(0,0)')
        page.screenshot(path=qa/f'{w}.jpg',full_page=True,quality=88)
    assert not failures,failures
    app.close()
    print(tested,'paired observations,',len(data['seeds']),'seeds, ten widths. Clock, focus, firing, frame counts, trail toggle and seeking passed.')
