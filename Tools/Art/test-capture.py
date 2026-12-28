"""Functional and frame-level browser checks on a file:// launch."""
from pathlib import Path
from playwright.sync_api import sync_playwright
import sys,json
folder=Path('Saved/QA/Capture')
folder.mkdir(exist_ok=True,parents=True)
url=Path('Proof/Capture.html').resolve().as_uri()
full='--full' in sys.argv
with sync_playwright() as driver:
 b=driver.chromium.launch(channel='chrome',headless=True,args=['--disable-background-networking','--mute-audio'])
 p=b.new_page(viewport={'width':1440,'height':1000},device_scale_factor=1)
 problems=[]
 p.on('pageerror',lambda x:(problems.append(str(x)),print(x,flush=True)))
 p.on('requestfailed',lambda r:problems.append((r.url,r.failure)) if not r.url.endswith(('.mp4','.js')) and 'ABORTED' not in str(r.failure) else None)
 def wait():p.wait_for_function('ready && !video.seeking && video.readyState>=2 && record.skin===skin.actor && edit.source===record.source',timeout=14000)
 def get(expr):return p.evaluate(expr)
 def snap(name):
  p.screenshot(path=folder/(name+'.png'),full_page=True,animations='disabled')
 p.goto(url+'#dash/run')
 wait()
 p.evaluate('document.fonts.ready')
 print('decoder',get('[!!backup,tape.filter(Boolean).length]'),flush=True)
 p.keyboard.press('ArrowRight');wait()
 snap('open')
 def check():
  current=get('[gameFrame,rawFrame,match(gameFrame),Math.floor(video.currentTime*60+.0001)-shot.start,video.paused,playing]')
  assert current[4] and not current[5] and current[1]==current[2] and current[0]==current[3],current
 check()
 p.locator('#meshy').click();wait()
 check()
 p.locator('#groups').get_by_text('Rifle',exact=True).click();wait()
 p.locator('#actions').get_by_text('Fire',exact=True).click();wait()
 check()
 p.locator('#uncut').click()
 p.locator('#seek').evaluate('(el)=>{el.value=83;el.dispatchEvent(new Event("input"))}')
 p.wait_for_function('rawFrame===83&&!playing')
 p.locator('#next').click()
 p.wait_for_function('rawFrame===84&&!playing')
 p.locator('#speed').click();p.keyboard.press('Space')
 p.wait_for_function('rawFrame>87')
 p.keyboard.press('Space')
 p.locator('#linked').click();wait();check()
 p.locator('#tracks').click()
 p.locator('#both').click()
 p.locator('#clean').click()
 assert not get("active('points')||active('tracks')||active('solve')")
 p.locator('#clean').click();assert get("active('solve')")
 snap('change')
 actors=get('library.flatMap(a=>Object.keys(a.takes))')
 if full:assert len(actors)==10+get('library.filter(v=>v.glb).length')
 for k in actors:
  p.goto(url+'#'+k+'/jump')
  p.wait_for_function('([k])=>skin.actor===k&&shot.clip==="jump"',arg=[k]);wait()
  p.locator('#prev').click();wait();check()
  assert get('tape.filter(Boolean).length')==124
  assert get("document.querySelector('#cast button[aria-pressed=true]').offsetWidth")>0
  assert get("document.getElementById('openModel').hidden")== (not k.startswith('guest_'))
  if full or k in ('sol_meshy','dash'):snap(k)
  print(k,'passed',get('[shot.clip,gameFrame,rawFrame]'),flush=True)
 if '--every' in sys.argv:
  for k in actors:
   p.goto(url+'#'+k+'/run')
   p.wait_for_function('([k])=>skin.actor===k&&shot.clip==="run"',arg=[k]);wait()
   for i in range(51):
    p.evaluate('i=>choose(actor,skin.actor,actor.shots[i].clip)',i)
    wait()
    p.evaluate('()=>{pause();jump(Math.floor(shot.frames*.71))}');wait();check()
    assert get('tape.filter(Boolean).length')==124
   print(k,'all 51 edits',flush=True)
 p.set_viewport_size({'width':390,'height':860})
 snap('phone')
 for w in [360,390,640,750,805,970,1100,1280,1540]:
  p.set_viewport_size({'width':w,'height':880})
  assert get('document.documentElement.scrollWidth')<=w,(w,get('document.documentElement.scrollWidth'))
 print('layout passed, errors',problems[:4],flush=True)
 b.close()
 assert not problems,problems[:5]
