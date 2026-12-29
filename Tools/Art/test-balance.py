"""Check the calculator against game measurements and exercise each interaction."""
from pathlib import Path
from playwright.sync_api import sync_playwright

root=Path('Saved/QA/Balance')
root.mkdir(exist_ok=True,parents=True)
url=Path('Proof/Balance.html').resolve().as_uri()
with sync_playwright() as ctx:
    browser=ctx.chromium.launch(channel='chrome',args=['--mute-audio','--disable-background-networking'])
    p=browser.new_page(viewport=dict(width=1440,height=975))
    errors=[]
    p.on('pageerror',lambda ex:errors.append(str(ex)))
    p.on('requestfailed',lambda r:errors.append((r.url,r.failure)) if not r.url.endswith('mp4') else None)
    p.goto(url)
    p.wait_for_function('document.querySelector("video").readyState>=2')
    assert not errors,errors
    diff=p.evaluate('[...readings].map(q=>Math.max(...scale(q.b,q.h).map((e,i)=>Math.abs(e-[q.body,q.critical][i]))))')
    assert max(diff)<2e-6,diff
    print('Worst difference',max(diff),'across',len(diff),'profiles')
    for i in range(p.locator('#cast button').count()):
        if i<9:p.keyboard.press(str(i+1))
        else:
            idx=p.evaluate('(i)=>shelf(data.people[i].id)',i)
            if p.locator('#cast button').nth(i).is_hidden():
                p.locator('#shelves button').nth(idx).click()
            p.locator('#cast button').nth(i).click()
        assert p.evaluate('(i)=>who.id===data.people[i].id',i)
        p.wait_for_function('player.readyState>=2 && !player.seeking && player.currentTime*60>=who.start')
        p.keyboard.press('ArrowRight')
        p.wait_for_function('player.paused && !player.seeking')
        assert 0<p.evaluate('player.currentTime*60-who.start')<55
        p.locator('#weapons button').nth(i%5).click()
        print(p.locator('#who').inner_text(),p.locator('#fire').inner_text(),p.locator('#bd').text_content(),p.locator('#hd').text_content())
        for j in range(2):
            assert p.evaluate('(j)=>document.getElementById(j?"hd":"bd").textContent===(scale(B,H)[j]*data.arms[arm].base*data.arms[arm].count).toFixed(1)',j)
        if i==1:p.screenshot(path=root/'profile.png',full_page=True)
    p.locator('#presets button').nth(3).click()
    assert p.locator('#chart').is_visible() and p.locator('#stage').is_hidden()
    assert '0.82×' in p.locator('#bm').inner_text()
    assert '2.66×' in p.locator('#hm').inner_text()
    p.screenshot(path=root/'broad.png',full_page=True)
    p.locator('#presets button').nth(4).click()
    assert '1.18×' in p.locator('#bm').inner_text()
    assert '1.24×' in p.locator('#hm').inner_text()
    for actor,control in [('sol','#body'),('sumi','#head')]:
        p.goto(url+'#'+actor)
        p.wait_for_function('target?.id==="'+actor+'"')
        p.locator(control).focus()
        p.keyboard.press('Home')
        before=p.locator('#bd' if control=='#body' else '#hd').text_content()
        p.keyboard.press('End')
        assert float(before)>float(p.locator('#bd' if control=='#body' else '#hd').text_content())
        p.locator('#reset').click()
        assert p.locator('#stage').is_visible()
    # Exercise the actual tier and gun controls and compare the rounded HUD to
    # independent full-range predictions from the game's measurements CSV.
    combos=p.evaluate("""() => {
        const all=[]
        for (const weapon of document.querySelectorAll('#weapons button')) {
          weapon.click()
          for (const rarity of document.querySelectorAll('#tiers button')) {
            rarity.click()
            if (rarity.getAttribute('aria-pressed')!=='true') throw Error('Unselected tier')
            const hits=[]
            for (const row of readings) {
              B=row.b
              H=row.h
              damage()
              hits.push([Number($('bd').textContent),Number($('hd').textContent)])
            }
            all.push([weapon.textContent,rarity.textContent,$('power').textContent,
                      parseFloat($('reload').textContent),parseFloat($('cone').textContent),hits])
          }
        }
        choose(who)
        return all
    }""")
    import csv
    with Path('Proof/Validation/Balance.csv').open() as f:
        measurements=list(csv.DictReader(f))
    assert len(combos)==25
    names=['Common','Uncommon','Rare','Epic','Legendary']
    guns=[('Pistol',22,1,1.19,1.24),('SMG',13.4,1,1.54,2.34),('Rifle',21.5,1,1.61,1.35),
          ('Shotgun',13.9,8,1.94,4.95),('Sniper',96,1,2.03,1.45)]
    total=0
    for idx,(weapon,rarity,power,reload_sec,cone,damage) in enumerate(combos):
        gun,dmg,pellets,base_reload,spread=guns[idx//5]
        i=idx%5
        assert (weapon,rarity)==(gun,names[i])
        assert len(damage)==len(measurements)
        scaled=dmg*(1+i*.08)
        assert abs(float(power.split(' × ')[-1])-scaled)<.00051
        assert (pellets==1 and ' × ' not in power) or power.startswith(str(pellets)+' × ')
        reload_rank,reload_cut,spread_rank,spread_cut=[
            (1,.18,4,.30),(4,.28,2,.22),(5,0,1,.18),(1,.20,2,.20),(1,.18,5,0)
        ][idx//5]
        assert abs(reload_sec-base_reload*(1-(i>=reload_rank)*reload_cut))<.00051
        assert abs(cone-spread*(1-(i>=spread_rank)*spread_cut))<.00051
        for display,m in zip(damage,measurements):
            for reading,key in zip(display,['body_mult','crit_mult']):
                assert abs(reading-scaled*pellets*float(m[key]))<.0503,(weapon,rarity,m['skin'],key,reading)
                total+=1
    print(total,'hit values checked across',len(measurements),'measured and hypothetical profiles')
    p.goto(url+'#sumi/rifle/legendary')
    p.wait_for_function("target?.id==='sumi' && arm===2 && tier===4")
    assert p.locator('#power').inner_text()=='28.38'
    assert p.locator('#reload').inner_text()=='1.61 s'
    assert p.locator('#cone').inner_text()=='1.107°'
    assert '30 rounds' in p.locator('#arm-info').inner_text()
    assert 'Long barrel' in p.locator('#arm-info').inner_text()
    p.locator('#tiers button').first.click()
    assert p.url.endswith('#sumi/rifle/common')
    assert p.locator('#power').inner_text()=='21.5'
    p.locator('#tiers button').last.click()
    assert p.url.endswith('#sumi/rifle/legendary')
    p.wait_for_function('!player.seeking')
    p.locator('#panel').screenshot(path=root/'Ranks.png')
    for sz in [320,360,390,520,720,835,990,1100,1280,1620,1920]:
        p.set_viewport_size(dict(width=sz,height=945))
        for mode in ['#presets button','#cast button']:
            p.locator(mode).first.click()
            p.wait_for_timeout(60)
            assert p.evaluate('document.documentElement.scrollWidth<=innerWidth'),(sz,mode)
            assert p.evaluate("Array.from(document.querySelectorAll('#tiers button,#metrics span')).every(e=>e.scrollWidth<=e.clientWidth+1)"),sz
            if sz in [390,835,1100]:p.screenshot(path=root/(str(sz)+mode.split()[0][1:]+'.png'))
    assert not errors,errors
    browser.close()
