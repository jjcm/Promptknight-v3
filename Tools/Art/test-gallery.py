"""Play the film room directly from disk. A web server must not be required."""
import json,sys
from pathlib import Path
from urllib.parse import urlparse,unquote
from playwright.sync_api import sync_playwright
from measure import ROOT,PROOF,REPORTS
dest=ROOT/'Saved/QA/Room'
dest.mkdir(parents=True,exist_ok=True)
url=(PROOF/'index.html').as_uri()
full='--full' in sys.argv
with sync_playwright() as runner:
    browser=runner.chromium.launch(channel='chrome',args=['--mute-audio','--disable-background-networking'])
    p=browser.new_page(viewport={'width':1440,'height':1060})
    p.set_default_timeout(9000)
    errors=[]
    p.on('pageerror',lambda err:errors.append(str(err)))
    p.on('requestfailed',lambda r:errors.append([r.url,r.failure]) if 'ABORTED' not in str(r.failure) else None)
    def wait():
        p.wait_for_function('!video.seeking && video.readyState>=2 && queued==null && $("err").hidden')
    def frame(key,whole=False):
        p.screenshot(path=dest/(key+'.png'),full_page=whole)
    def local():
        paths=p.evaluate("""[...document.querySelectorAll('img[src],a[href]')].map(a=>a.href||a.src)""")
        for target in paths:
            split=urlparse(target)
            assert split.scheme=='file' and Path(unquote(split.path)).exists(),target
    p.goto(url)
    p.evaluate('document.fonts.ready')
    wait()
    total=p.locator('.card').count()
    movies=p.locator('.entry').count()
    from roster import expected_cast
    assert total==sum(not k.endswith('_meshy') for k in expected_cast()) and movies>=6
    assert p.locator('.entry[aria-current]').count()==1
    assert p.locator('video').evaluate('v=>v.paused')
    local()
    frame('Overview')
    frame('Roster',True)
    p.locator('#crosslinks summary').click()
    assert p.locator('#crosslinks .shelves').is_visible()
    p.locator('#crosslinks summary').click()
    p.click('#help')
    assert p.locator('dialog').is_visible()
    p.keyboard.press('Escape')
    p.click('#curtain')
    p.wait_for_function('video.currentTime>.14')
    p.click('#toggle')
    assert p.evaluate('video.paused&&!$("toolbox").hidden')
    p.click('#rate')
    assert p.evaluate('video.playbackRate===.5')
    p.click('#audio')
    assert p.evaluate('video.muted')
    p.click('#repeat')
    assert p.evaluate('repeat')
    p.click('#repeat')
    p.locator('#stripe button').nth(2).click()
    wait()
    assert p.evaluate('last>=1024&&active===2')
    p.evaluate('video.pause()')
    p.locator('.entry[data-key=solo100]').click()
    wait()
    p.get_by_role('button',name='Final duel',exact=True).click()
    wait()
    p.wait_for_function('current.key==="solo100" && video.currentTime>43.7')
    p.evaluate('video.pause()')
    frame('Solo100')
    p.locator('.entry[data-key=match_kiko]').click()
    wait()
    p.get_by_role('button',name='Results',exact=True).click()
    wait()
    p.wait_for_function('!video.paused && current.key==="match_kiko" && video.currentTime>42.35')
    p.click('#toggle')
    frame('Blender')
    p.fill('#query','octopus')
    ready=p.locator('.card:visible').count()
    assert ready>=3
    p.select_option('#kind','Two legs')
    assert p.is_visible('#empty') or all(t['form']=='Two legs' for t in p.evaluate('cast.filter(a=>!buttons.get(a.key).hidden)'))
    p.fill('#query','nomatch000')
    p.click('#clear')
    assert p.locator('.card:visible').count()==total
    p.select_option('#kind','Eight arms')
    p.locator('.card[data-key=guest_plum]').click()
    wait()
    p.locator('#groups').get_by_role('button',name='SMG').click()
    wait()
    p.locator('#stripe').get_by_role('button',name='Aim',exact=True).click()
    wait()
    p.wait_for_function('current.shots[active][3]==="aim_smg"')
    p.evaluate('video.pause()')
    assert p.url.endswith('#guest_plum/aim_smg') and p.locator('#source').get_attribute('href')=='Capture.html#guest_plum/aim_smg'
    p.evaluate('jump(active);video.pause()')
    wait()
    frame('Freckle')
    before=p.evaluate('last')
    p.click('#next');wait()
    assert p.evaluate('last')==before+1
    p.click('#previous');wait()
    assert p.evaluate('last')==before
    p.click('#repeat')
    p.evaluate('seek(end(active)-6); playVideo()')
    p.wait_for_function('video.currentTime<(first(active)+30)/current.fps && video.currentTime>=first(active)/current.fps && !video.seeking && last>first(active)+1')
    assert p.evaluate('current.shots[active][3]')=='aim_smg'
    p.evaluate('video.pause()')
    p.click('#back');wait()
    assert p.evaluate('current.key==="debut"&&video.paused')
    p.select_option('#kind','')
    for key in ('guest_mango','guest_lagoon','guest_biscuit','sol','sumi','kiko','dash'):
        p.locator(f'.card[data-key={key}]').click()
        wait()
        assert p.locator('#mallet').get_attribute('href')=='#tidebreaker/'+key
        if key.startswith('guest_'):
            assert p.locator('#retake').is_visible()
            assert p.locator('#retake').get_attribute('href')=='Retakes.html#'+key[6:]
        else:
            assert not p.locator('#retake').is_visible()
        p.locator('#mallet').click()
        p.wait_for_function('k=>current.key==="tidebreaker" && current.shots[active][3]===k',arg=key)
        wait()
        assert p.evaluate('video.paused && Math.abs(last-first(active))<=1')
        assert p.is_hidden('#audio')
        if key=='guest_lagoon':frame('Mallet')
    p.locator('.entry[data-key=debut]').click()
    wait()
    p.evaluate('video.pause()')
    assert p.evaluate('current.key==="debut"&&video.paused')
    for width in [320,375,412,600,640,760,884,887,941,1010,1118,1230,1440,1920]:
        p.set_viewport_size(dict(width=width,height=860))
        limits=p.evaluate("""[document.body.scrollWidth,document.documentElement.clientWidth,...[...document.querySelectorAll('.entry,.entry .copy,.caption h3,.time')].map(a=>a.scrollWidth-a.clientWidth)]""")
        assert limits[0]==limits[1] and max(limits[2:])<=3,(width,limits)
        if width in (320,375,760,1010):
            frame('Layout'+str(width))
            p.locator('#crosslinks summary').click()
            assert p.evaluate('document.body.scrollWidth===document.documentElement.clientWidth')
            p.locator('#crosslinks summary').click()
            p.click('#help')
            assert p.locator('dialog').evaluate('d=>d.scrollWidth<=d.clientWidth+1')
            p.keyboard.press('Escape')
            p.evaluate('scrollTo(0,0)')
    p.set_viewport_size(dict(width=1360,height=920))
    tests=[]
    for key in p.evaluate('[...films,...cast].map(a=>a.key)'):
        p.evaluate('k=>choose(byKey.get(k))',key)
        wait()
        local()
        result=p.evaluate("""async full=>{
          const v=video, t=current
          const expected=t.frames/current.fps
          if(Math.abs(v.duration-expected)>.09)throw Error(t.key+' duration mismatch '+v.duration+'/'+expected)
          const tested=full?t.shots.map((c,i)=>i):[0,Math.floor(t.shots.length*.5),t.shots.length-1]
          for(const i of tested){
            jump(i)
            if(v.seeking)await new Promise((resolve,reject)=>{
              const timer=setTimeout(()=>reject(new Error(t.key+' seek timeout '+i)),3500)
              v.addEventListener('seeked',()=>{clearTimeout(timer);resolve()},{once:true})
            })
            if(active!==i||last!==first(i)||Math.abs(v.currentTime*t.fps-first(i))>.22||v.error||v.readyState<2)
              throw Error([t.key,i,active,last,first(i),v.currentTime,v.readyState].join(' '))
            if(!rail.querySelector('[aria-current=true]'))throw Error(t.key+' missing chapter')
          }
          return {key:t.key,source:t.src,frames:t.frames,seeks:tested.length}
        }""",full)
        tests.append(result)
        print(key,result['seeks'],flush=True)
    assert not errors,errors
    browser.close()
    doc=dict(movies=movies,actors=total,chapters=sum(t['seeks'] for t in tests),profiles=tests,
             controls=['play','pause','frames','mute','rate','loop','role','search','chapter','mallet chapter','retake links','local links'])
    out=(REPORTS if full else dest)/'FilmRoom.json'
    out.write_text(json.dumps(doc,indent=2)+'\n')
    print(out.name,doc['chapters'],'clips from',len(tests),'reels passed')
