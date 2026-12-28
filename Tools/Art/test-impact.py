"""Read back the published HTML through Chromium, without a local web server."""
import argparse,csv,json
import numpy as np
from playwright.sync_api import sync_playwright
from measure import PROOF,REPORTS,ROOT,digest
p=argparse.ArgumentParser()
p.add_argument('--publish',action='store_true')
p.add_argument('--quick',action='store_true')
args=p.parse_args()
folder=ROOT/'Saved/QA/Impact'
folder.mkdir(exist_ok=True,parents=True)
out=PROOF/'Impact.html'
with sync_playwright() as ctx:
    browser=ctx.chromium.launch(channel='chrome',args=['--mute-audio','--disable-background-networking'])
    page=browser.new_page(viewport=dict(width=1420,height=1040))
    errors=[]
    page.on('pageerror',lambda err:errors.append(str(err)))
    page.on('requestfailed',lambda req:errors.append(str(req.url)[:150]))
    page.goto(out.as_uri())
    page.wait_for_function('window.document.querySelector("#load").hidden',timeout=5000)
    page.evaluate('document.fonts.ready')
    page.screenshot(path=folder/'Start.png',full_page=True)
    page.locator('#aim button').first.click()
    assert page.inner_text('#result').lower()=='miss'
    page.screenshot(path=folder/'Miss.png')
    page.locator('#aim button').nth(4).click()
    assert page.inner_text('#result').lower().startswith('critical')
    page.locator('#presets button').first.click()
    assert page.inner_text('.probs .c b')=='100.0%'
    page.locator('#prev').click()
    assert page.inner_text('#angle').startswith('5')
    page.locator('#next').click()
    page.locator('#pose').select_option('15')
    page.locator('#skin').select_option('sumi')
    page.wait_for_function("ready && cast.key=='sumi'")
    page.locator('#presets button').nth(1).click()
    page.screenshot(path=folder/'Sumi.png')
    canvas=page.locator('#scope')
    canvas.click(position=dict(x=185,y=220))
    assert page.evaluate('mode==5')
    before=page.evaluate('manual')
    canvas.press("ArrowUp")
    assert abs(page.evaluate('manual[1]')-before[1]-1)<1e-4
    for width in (1280,941,870,776,675,411,375,320):
        page.set_viewport_size(dict(width=width,height=840))
        if width==411:
            for j,y in enumerate((0,660,2400)):
                page.evaluate('y=>scrollTo(0,y)',y)
                page.screenshot(path=folder/f'Phone{j}.png')
        assert page.evaluate('document.body.scrollWidth<=innerWidth'),width
    assert not errors,errors
    print('Responsive and interactive controls passed')
    if not args.quick:
        errors_by_skin={}
        keys=page.evaluate('data.cast.map(s=>s.key)')
        for key in keys:
            results=page.evaluate("""
            async key=>{
              pose=0;view=0;mode=2;await select(key);
              const rows=[];
              for(pose=0;pose<24;pose++){
                for(view=0;view<12;view++){
                  project();
                  for(mode=0;mode<5;mode++){
                    const [x,y]=target();
                    for(const sigma of [12,31,62]){
                      const [b,h]=probability(x,y,sigma);
                      rows.push([b,h,sample(x,y)]);
                    }
                  }
                }
              }
              return rows;
            }""",key)
            ref=ROOT/'Saved/FocusSamples'/(key+'.csv')
            expected=np.array([[float(r['body_p']),float(r['critical_p']),('miss','body','head').index(r['axis'])]
                               for r in csv.DictReader(ref.open())])
            assert expected.shape==(4320,3)
            diff=np.abs(expected-results)
            assert diff[:,2].max()==0,(key,np.argmax(diff[:,2]))
            err=diff[:,:2].max()
            assert err<.000002,(key,err)
            errors_by_skin[key]=round(float(err),10)
        assert not errors,errors
        print(len(keys)*4320,'aim and dispersion tests, worst probability difference',max(errors_by_skin.values()))
        if args.publish:
            rec=dict(sha256=digest(out),masks=len(keys)*288,predictions_per_skin=4320,
                     method="Read every aim preset at three error levels from Chromium and compare zone and probabilities against the corresponding Unreal measurements.",
                     incorrect_zones=0,max_probability_error=errors_by_skin)
            (REPORTS/'Impact.json').write_text(json.dumps(rec,indent=2)+'\n')
    browser.close()
