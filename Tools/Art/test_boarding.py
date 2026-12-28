"""Check all 30 frames and the lights in the on-foot and seated views."""
import json
from pathlib import Path
from playwright.sync_api import sync_playwright

root=Path(__file__).resolve().parents[2]
folder=root/'Saved/QA/Boarding'
folder.mkdir(exist_ok=True)
data=json.loads((root/'Proof/Validation/Island/Boarding.json').read_text())
cases=data['current']['scenes']+data['earlier']['scenes']
for k,case in enumerate(cases):
    assert case['pixels']==186624
    r=case['readings']
    assert all(abs(r[i]['meanDelta'])<1 for i in ([0,1,2,3,4] if k<4 else [0,3,4]))
    if k<4:
        assert max(abs(pt['medianDelta']) for pt in r)<.25
    else:
        assert min(pt['medianDelta'] for pt in r[1:3])>25
assert len({p for case in cases for p in case['hashes']})==30
with sync_playwright() as api:
    app=api.chromium.launch(channel='chrome',headless=True,args=['--disable-background-networking','--mute-audio'])
    p=app.new_page(viewport=dict(width=1450,height=980))
    errors=[]
    p.on('pageerror',lambda e:errors.append(str(e)))
    p.on('requestfailed',lambda req:errors.append(req.url))
    p.set_default_timeout(5000)
    p.goto((root/'Proof/Boarding.html').as_uri()+'#4/2')
    p.evaluate('document.fonts.ready')
    def ready():
        p.evaluate('Promise.all(Array.from(document.images,im=>im.decode()))')
        assert p.evaluate('Array.from(document.images).every(im=>im.naturalWidth===1600&&im.naturalHeight===900)')
    ready()
    assert p.locator('#reading').inner_text()=='+65.2'
    for i in range(6):
        for j in range(5):
            p.locator(f'button[data-selection="{i}-{j}"]').click()
            ready()
            assert p.url.endswith(f'#{i}/{j}')
            assert p.locator('#step').inner_text()==data['labels'][j]
            assert p.locator('#scene').input_value()==str(i)
            assert p.locator('#action').get_attribute('src')==f"Boarding/{cases[i]['source']}-{i%4}-{j}.webp"
    p.locator('#marks').click()
    assert p.locator('.overlay:visible').count()==0
    p.locator('#marks').click()
    assert p.locator('.overlay:visible').count()==4
    p.locator('#play').click()
    p.wait_for_function('moment===0')
    p.locator('#play').click()
    p.keyboard.press('ArrowRight')
    assert p.evaluate('moment===1')
    for width in (320,390,414,695,750,925,1024,1280,1490):
        p.set_viewport_size(dict(width=width,height=960))
        p.select_option('#scene','4' if width>=1000 else '0')
        p.locator('#stages button').nth(2).click()
        ready()
        assert p.evaluate('document.documentElement.scrollWidth<=innerWidth'),width
        assert p.evaluate("Array.from(document.querySelectorAll('button')).every(el=>el.scrollWidth<=el.clientWidth+2)"),width
        if width in (320,390,750,1490):
            p.screenshot(path=folder/f'Meter{width}.jpg',full_page=True,quality=89)
    app.close()
    assert not errors,errors
    print('30 lossless frames, six scenes, nine widths, sample masks and playback passed.')
