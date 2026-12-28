"""Exercise the offline strain viewer, including local data scripts and GPU code."""
import argparse
import json
from pathlib import Path

from playwright.sync_api import sync_playwright
from roster import ROOT

PROOF=ROOT/'Proof'
DEST=ROOT/'Saved'/'QA'/'Sections'


def main(quick):
    DEST.mkdir(exist_ok=True,parents=True)
    expected=json.loads((PROOF/'Sections'/'index.json').read_text())
    source=(PROOF/'Sections.html').as_uri()
    errors=[]
    with sync_playwright()as p:
        b=p.chromium.launch(channel='chrome',args=['--use-angle=swiftshader','--enable-unsafe-swiftshader',
                    '--mute-audio','--disable-background-networking'])
        page=b.new_page(viewport=dict(width=1368,height=930))
        page.on('pageerror',lambda e:errors.append(str(e)))
        page.on('requestfailed',lambda q:errors.append(q.url))
        page.on('console',lambda m:errors.append(m.text)if m.type=='error' else None)
        def go(k,act,i,j,mode):
            page.goto(source+f'#{k}/{act}/{i}/{j}/{mode}')
            page.wait_for_function('start=>!!data&&!loading&&key===start[0]&&move===start[1]&&frame===start[2]&&!dirty',
                                   arg=[k,act,i])
            page.evaluate('document.fonts.ready')
            assert page.evaluate('!!stage&&!!data&&actors[key].frames===data.n')
        def shot(k):
            page.screenshot(path=str(DEST/(k+'.png')),full_page=True)
        go('dash',0,9,0,'stress')
        shot('dash')
        page.keyboard.press('ArrowLeft')
        assert page.evaluate('frame')==8
        page.get_by_role('button',name='Next frame').click()
        assert page.evaluate('frame')==9
        page.locator('#actions').select_option('7')
        page.locator('#mode').select_option('area')
        page.locator('#peak').click()
        assert page.evaluate('series[1][frame]===Math.min(...series[1])')
        go('dash',7,5,0,'area')
        assert abs(page.evaluate('series[0][frame]')-5)<.25
        shot('forepaw')
        go('sumi',9,2,166,'area')
        assert abs(page.evaluate('series[0][frame]')-8.6)<.1
        page.locator('#focusMode').click()
        page.locator('#bones').click()
        page.wait_for_function('!dirty')
        shot('loop')
        page.locator('#reset').click()
        page.locator('#bones').click()
        page.locator('#view').select_option('low')
        area=page.locator('#render').bounding_box()
        x,y=area['x']+area['width']*.3,area['y']+area['height']*.48
        page.mouse.move(x,y)
        page.mouse.down()
        page.mouse.move(x+46,y+11,steps=3)
        page.mouse.up()
        page.mouse.wheel(0,-90)
        page.wait_for_function('scale>1&&!dirty')
        assert page.evaluate("yaw!==52&&$('view').value==='free'")
        page.locator('#reset').click()
        page.locator('#mode').select_option('turn')
        assert page.evaluate('series[0][0]===null&&series[0].slice(1).every(Number.isFinite)')
        page.locator('#play').click()
        page.wait_for_function('frame!==2')
        page.locator('#play').click()
        assert not page.evaluate('play')
        page.locator('#mode').select_option('area')
        for w in [320,361,390,568,610,745,818,1024,1114,1380]:
            page.set_viewport_size(dict(width=w,height=906))
            page.wait_for_timeout(73)
            assert page.evaluate('document.documentElement.scrollWidth<=innerWidth'),w
            overlap=page.evaluate("""[...document.querySelectorAll('.summary,.arm,.transport,.row,.tools,.filters,nav,header,.terms')].filter(el=>
                el.offsetWidth&&el.scrollWidth>el.clientWidth+1).map(el=>el.outerHTML.slice(0,60))""")
            assert not overlap,(w,overlap)
            if w in [390,1380]:shot(f'layout-{w}')
        for k,record in expected.items():
            if quick and k not in {'dash','sumi','guest_biscuit','guest_ice','sumi_meshy'}:continue
            page.locator('#actors').select_option(k)
            page.wait_for_function('k=>key===k&&!loading&&!dirty',arg=k)
            assert page.evaluate('data.labels.length')==record['slices']
            assert page.locator('#ring').is_visible()==bool(record['slices'])
            assert page.evaluate('series[0].length===data.cuts[move].frames&&data.p.every(Number.isFinite)')
            if record['same']:assert page.evaluate('series[0].every((x,i)=>x===series[1][i])')
        print('checked',len(expected),'available skins',len(errors),'errors')
        b.close()
        assert not errors,errors[:5]


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--quick',action='store_true')
    main(parser.parse_args().quick)
