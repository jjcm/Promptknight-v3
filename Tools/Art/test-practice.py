"""Check the Tidebreaker reel off-line and validate the sidecar at every contact."""
import argparse, hashlib, json, math
from playwright.sync_api import sync_playwright
from practice_reel import SCRATCH, STUDIO, PROOF, REPORTS, FPS, FRAMES, PANELS, read, digest, footage, roster


def validate(keys):
    observed={}
    for k in keys:
        for n,surface in enumerate(PANELS,1):
            title=k+'_'+str(n)
            info=read(STUDIO/(title+'.json'))
            assert info['key']==k and info['station']==n and info['frames']==FRAMES
            assert not info['offscreen'] and info['delta']<.035
            file=STUDIO/(title+'.mp4')
            footage(file,FRAMES)
            assert digest(file)==info['movie']
            js=(STUDIO/(title+'.js')).read_bytes()
            assert hashlib.sha256(js).hexdigest()==info['projection']
            assert js.startswith(b'window.showTake(') and js.endswith(b');\n')
            name,rows=json.loads(b'['+js[len('window.showTake('):-3]+b']')
            assert name==title and len(rows)==FRAMES
            assert all(len(row)==19 and all(type(v) is int and math.isfinite(v) for v in row) for row in rows)
            assert all(0<row[5]<6400 and 0<row[6]<3600 for row in rows)
            assert info['checks']==sorted(set(info['checks'])) and len(info['checks'])==12
            assert all(abs(rows[i][0])<=500 for i in info['checks'])
            observed[title]=info
    return observed


def lab(keys,preview):
    observed=validate(keys)
    if not preview:
        data=read(REPORTS/'PracticeReels.json')
        check=read(REPORTS/'Practice.json')
        assert data['clips']==observed and data['probe']==check['rows_sha256']
        assert data['assets']==len(keys) and data['frames']==FRAMES*len(observed)
        assert data['swings']==12*len(observed)==check['summary']['swings']
    path=(SCRATCH/'Player' if preview else PROOF)/'Practice.html'
    shots=SCRATCH/'UI'
    shots.mkdir(exist_ok=True,parents=True)
    issues=[]
    info=roster()
    with sync_playwright() as p:
        b=p.chromium.launch(channel='chrome',args=['--disable-background-networking','--mute-audio'])
        tab=b.new_page(viewport=dict(width=1440,height=1190),reduced_motion='reduce')
        tab.set_default_timeout(9000)
        tab.on('pageerror',lambda exc:issues.append(str(exc)))
        tab.on('request',lambda req:issues.append(req.url) if req.url.startswith('http') else None)
        tab.on('console',lambda msg:issues.append(msg.text) if msg.type=='error' else None)
        tab.goto(path.as_uri())
        wait=tab.wait_for_function
        get=tab.evaluate
        ready='!busy && a.readyState>=2 && !a.seeking && (!compare || (b.readyState>=2&&!b.seeking))'
        wait(ready+' && document.fonts.status==="loaded" && Array.from(document.images).every(x=>x.naturalWidth)')
        local=get('cast')
        assert set(get('full'))==set(keys)
        assert get('cursor')==35
        def layout(label):
            for width in (320,375,430,550,740,840,960,1080,1200,1440,1730):
                tab.set_viewport_size(dict(width=width,height=1320))
                assert get('document.documentElement.scrollWidth<=innerWidth'),width
                overflow=get("""Array.from(document.querySelectorAll('button,.metric,.readout,.chart,.deck,.stage-label,.title,.row,.ctrl,.gauge')).filter(e=>e.offsetWidth&&e.scrollWidth>e.clientWidth+3).map(x=>[x.className,x.scrollWidth-x.clientWidth])""")
                assert not overflow,(width,overflow)
                if width in (375,1440):
                    tab.screenshot(path=str(shots/f'{label}{width}.png'))
        layout('Solo')
        tab.set_viewport_size(dict(width=1330,height=1020))
        for n in range(6):
            tab.locator('nav button').nth(n).click()
            wait(ready)
            assert get('station')==n+1
            for j in [0,5,11]:
                tab.locator('.hit').nth(j).click()
                wait(ready)
                frame=observed[local[0]+'_'+str(n+1)]['checks'][j]
                assert get('cursor')==frame and get('hit')==j
                assert abs(get('a.currentTime')*FPS-frame)<.5
                assert abs(get('rows[cursor][0]'))<=500
        tab.locator('#next').click()
        wait(ready)
        assert get('cursor')==frame+1
        tab.keyboard.press('ArrowLeft')
        wait(ready)
        assert get('cursor')==frame
        tab.keyboard.press('j')
        wait(ready)
        assert get('hit')==10
        tab.locator('#trace').click()
        tab.locator('#surface').click()
        assert get('!trace&&!target')
        assert get("!$('ac').getContext('2d').getImageData(0,0,1600,900).data.some(v=>v)")
        tab.locator('#trace').click()
        tab.locator('#surface').click()
        assert get("$('ac').getContext('2d').getImageData(0,0,1600,900).data.some(v=>v)")
        tab.locator('#find').fill('zzzempty')
        assert not tab.locator('.tile').count()
        tab.locator('#find').fill(info[local[-1]]['name'])
        tab.locator('.tile').last.click()
        wait(ready)
        assert get('skin')==local[-1]
        tab.locator('#find').fill('')
        role=info[local[0]]['shape']
        tab.locator('#shape').select_option(label=role)
        assert tab.locator('.tile').count()==sum(info[k]['shape']==role for k in local)
        tab.locator('#shape').select_option(value='')
        tab.locator('.tile').first.click()
        wait(ready)
        tab.locator('.hit').nth(4).click()
        wait(ready)
        tab.locator('#rate').select_option(value='.5')
        tab.locator('#play').click()
        wait('active && cursor > reel.cast[skin].hits[4]+3')
        tab.locator('#play').click()
        wait(ready)
        assert get('!active && a.paused && a.playbackRate===.5')
        tab.locator('#loop').click()
        tab.locator('#rate').select_option(value='1.5')
        tab.locator('#play').click()
        wait('active && cursor < reel.cast[skin].hits[loopHit]')
        wait('active && cursor > reel.cast[skin].hits[loopHit]+16')
        wait('active && cursor < reel.cast[skin].hits[loopHit]')
        tab.locator('#play').click()
        tab.locator('#loop').click()
        wait(ready)
        assert get('loopHit===-1')
        comparisons=0
        for key in local:
            tab.evaluate('k=>choose(k,2,91,false)',key)
            wait(ready)
            assert get('cursor===91 && hit===1 && !compare')
            assert get('skin')==key
            mate=key+'_meshy'
            if mate not in keys:
                assert not tab.locator('#compare').is_visible()
                continue
            tab.locator('#compare').click()
            wait(ready)
            comparisons+=1
            assert get('compare && peer.length===720 && Math.abs(a.currentTime-b.currentTime)<.005')
            if comparisons==1:
                layout('Pair')
                tab.set_viewport_size(dict(width=1330,height=1020))
            tab.locator('.hit').nth(7).click()
            wait(ready)
            assert get('cursor===425 && Math.abs(a.currentTime-b.currentTime)<.005')
            tab.locator('#play').click()
            wait('active && cursor>448')
            tab.locator('#play').click()
            wait(ready)
            assert get('Math.abs(a.currentTime-b.currentTime)<.005')
        tab.reload()
        wait(ready)
        assert get('skin')==local[-1] and get('station===2')
        b.close()
    assert not issues,issues[:5]
    print('Verified',len(keys),'models,',len(observed),'takes,',FRAMES*len(observed),'frames,',comparisons,'pairs and all twelve contact markers per take.')


if __name__=='__main__':
    args=argparse.ArgumentParser(description=__doc__)
    args.add_argument('--preview',nargs='+')
    parsed=args.parse_args()
    lab(parsed.preview or roster(),bool(parsed.preview))
