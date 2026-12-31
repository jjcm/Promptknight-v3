"""Check the calculator against game measurements and exercise each interaction."""
import argparse
from pathlib import Path
from playwright.sync_api import sync_playwright

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--portable',action='store_true')
args=parser.parse_args()
root=Path('Saved/QA/Balance')/('public' if args.portable else 'studio')
root.mkdir(exist_ok=True,parents=True)
url=Path('Proof/Damage.html' if args.portable else 'Proof/Balance.html').resolve().as_uri()
with sync_playwright() as ctx:
    browser=ctx.chromium.launch(channel='chrome',args=['--mute-audio','--disable-background-networking'])
    p=browser.new_page(offline=True,viewport=dict(width=1440,height=975))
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
            assert p.evaluate('(j)=>document.getElementById(j?"hd":"bd").textContent===(scale(B,H)[j]*data.arms[arm].models[0].base*data.arms[arm].models[0].count).toFixed(1)',j)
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
    # Exercise the same controls players use. Keep the fixtures independent
    # of the parser that extracts the authoritative rows from the game.
    combos=p.evaluate("""() => {
        const all=[]
        for (const weapon of document.querySelectorAll('#weapons button')) {
          weapon.click()
          for (const gun of document.querySelectorAll('#models button')) {
            gun.click()
            for (const rarity of document.querySelectorAll('#tiers button')) {
              rarity.click()
              for (const b of [weapon,gun,rarity])
                if (b.getAttribute('aria-pressed')!=='true') throw Error('Wrong selection')
              const hits=[]
              for (const row of readings) {
                B=row.b
                H=row.h
                damage()
                hits.push([Number($('bd').textContent),Number($('hd').textContent)])
              }
              B=5500
              H=790
              const shots=[5,15,30,100].map(d=>{
                changeDistance(d)
                return [Number($('bd').textContent),Number($('hd').textContent)]
              })
              changeDistance(0)
              all.push([weapon.textContent,$('gun').textContent,rarity.textContent,$('power').textContent,
                        parseFloat($('reload').textContent),parseFloat($('cone').textContent),
                        parseInt($('arm-info').textContent),hits,shots])
            }
          }
        }
        choose(who)
        return all
    }""")
    import csv
    with Path('Proof/Validation/Balance.csv').open() as f:
        measurements=list(csv.DictReader(f))
    if args.portable: measurements=measurements[:5]+measurements[-5:]
    assert len(combos)==75
    names=['Common','Uncommon','Rare','Epic','Legendary']
    # Model, damage, projectiles, reload time, cone, magazine, extra rounds, falloff in metres.
    guns=[
      ('Saltpop',22,1,1.19,1.24,14,4,53),('Gavel',38,1,1.78,.93,7,2,71),('Kestrel',15,1,1.49,1.89,21,6,36),
      ('Mako',13.4,1,1.54,2.34,28,8,33.7),('Needle',10.8,1,1.96,3.18,36,10,26.1),('Reefcat',16.2,1,1.64,1.55,20,6,48.4),
      ('Sunstreak',21.5,1,1.61,1.35,24,6,75.1),('Horizon',35,1,1.76,.72,12,3,105),('Tempest',17,1,2.46,1.91,40,10,62.1),
      ('Conch',11.5,12,1.94,4.95,6,0,10.5),('Breaker',10.5,16,2.34,5.86,2,0,8.5),('Riptide',8.5,10,2.82,6.1,10,0,8),
      ('Nightglass',96,1,2.03,1.45,4,0,143),('Monolith',138,1,3.42,.85,1,0,185),('Stargazer',71,1,2.6,2.65,5,0,112)]
    total=0
    for idx,(weapon,model,rarity,power,reload_sec,cone,capacity,damage,shots) in enumerate(combos):
        label,dmg,pellets,base_reload,spread,mag,bonus,full=guns[idx//5]
        family=idx//15
        i=idx%5
        assert model==label and rarity==names[i]
        assert weapon==['Pistol','SMG','Rifle','Shotgun','Sniper'][family]
        assert capacity==mag+(bonus if i>=[3,1,3,5,5][family] else 0)
        assert len(damage)==len(measurements)
        scaled=dmg*(1+i*.08)
        assert abs(float(power.split(' × ')[-1])-scaled)<.00051
        assert (pellets==1 and ' × ' not in power) or power.startswith(str(pellets)+' × ')
        reload_rank,reload_cut,spread_rank,spread_cut=[
            (1,.18,4,.30),(4,.28,2,.22),(5,0,1,.18),(1,.20,2,.20),(1,.18,5,0)
        ][family]
        assert abs(reload_sec-base_reload*(1-(i>=reload_rank)*reload_cut))<.00051
        assert abs(cone-spread*(1-(i>=spread_rank)*spread_cut))<.00051
        for display,m in zip(damage,measurements):
            for reading,key in zip(display,['body_mult','crit_mult']):
                assert abs(reading-scaled*pellets*float(m[key]))<.0503,(model,rarity,m['skin'],key,reading)
                total+=1
        if i==4 and family==2:full*=1.35
        if i==4 and family==3:full*=1.4
        if i>=3 and family==4:full*=1.25
        for (body,crit),dist in zip(shots,[5,15,30,100]):
            if pellets>1:
                x=max(0,min(1,(dist-full)/(2*full)))
                loss=.92*(3*x*x-2*x**3)
            else:
                loss=min(.68,max(0,dist/full-1)*.36)
            value=scaled*pellets*(1-loss)
            assert abs(body-value)<.0501 and abs(crit-value*1.57)<.0501,(model,rarity,dist,body,crit)
        if i==0 and pellets>1:
            # From the Unreal NightArsenalChecks shell energy test for a standard body.
            reference={'Conch':[138,123.01,12.89],'Breaker':[168,117.49,13.44],'Riptide':[85,53.19,6.8]}
            assert all(abs(pair[0]-actual)<.051 for pair,actual in zip(shots,reference[model]))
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
    p.goto(url+'#standard/shotgun/common/breaker/15')
    p.wait_for_function("target?.id==='standard' && arm===3 && tier===0 && model===1 && distance===15")
    assert p.locator('#bd').inner_text()=='117.5'
    assert p.locator('#fire').inner_text()=='All 16 pellets'
    p.locator('#metres').press('Home')
    assert p.locator('#bd').inner_text()=='168.0'
    p.locator('#metres').press('End')
    assert p.locator('#bd').inner_text()=='13.4'
    p.locator('#distances button').nth(2).click()
    assert p.url.endswith('#standard/shotgun/common/breaker/15')
    p.locator('#range-line').click()
    assert abs(p.evaluate('distance')-57.5)<.2
    p.goto(url+'#sol/sniper/legendary/monolith/540')
    p.wait_for_function('distance===540')
    p.locator('#weapons button').nth(3).click()
    assert p.evaluate('distance===115 && model===0')
    p.locator('#models button').nth(2).click()
    assert p.url.endswith('#sol/shotgun/legendary/riptide/115')
    for sz in [320,360,390,520,720,835,990,1100,1280,1620,1920]:
        p.set_viewport_size(dict(width=sz,height=945))
        for mode in ['#presets button','#cast button']:
            p.locator(mode).first.click()
            p.wait_for_timeout(60)
            assert p.evaluate('document.documentElement.scrollWidth<=innerWidth'),(sz,mode)
            assert p.evaluate("Array.from(document.querySelectorAll('#tiers button,#models button,#metrics span,#field,#shot,#distances,#arms')).every(e=>e.scrollWidth<=e.clientWidth+1)"),sz
            if sz in [390,835,1100]:p.screenshot(path=root/(str(sz)+mode.split()[0][1:]+'.png'))
    assert not errors,errors
    browser.close()
