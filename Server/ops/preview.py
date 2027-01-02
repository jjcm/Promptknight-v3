"""Run isolated web tests against TestBrowserPreview. The fixtures never use live accounts."""
from pathlib import Path
import argparse,json,uuid,sys
from playwright.sync_api import sync_playwright,expect
from cloud import OPS,ROOT
def capture(page,folder,name):
    page.evaluate("document.fonts.ready")
    page.locator("main").evaluate("x=>Promise.all([...x.querySelectorAll('img')].filter(i=>!i.loading||i.loading==='eager').map(i=>i.decode().catch(()=>null)))")
    page.screenshot(path=str(folder/(name+".png")))
    over=page.evaluate("Math.max(0,document.body.scrollWidth-window.innerWidth)")
    if over:print("Horizontal overflow",name,over)
def main(args):
    folder=OPS.parent/args.output
    folder.mkdir(exist_ok=True)
    if args.production:options=dict(origin="https://promptknight.fun")
    elif args.fixture=="-":options=json.load(sys.stdin)
    else:options=json.loads((OPS/(args.fixture+".json")).read_bytes())
    origin=options["origin"]
    if not args.production:assert origin.startswith("http://127.0.0.1:")
    with sync_playwright() as p:
        # Headless Chrome on a Mac with the display asleep cannot capture GPU frames.
        browser=p.chromium.launch(channel="chrome",args=["--disable-gpu"] if sys.platform=="darwin" else [])
        ctx=browser.new_context(viewport=dict(width=1440,height=900),base_url=origin)
        page=ctx.new_page()
        page.set_default_timeout(6000)
        errors=[]
        page.on("pageerror",lambda e:errors.append(str(e)[:200]))
        page.on("console",lambda m:errors.append(m.text[:200]) if m.type=="error" and not m.text.startswith("Failed to load resource: the server responded with a status of 401") else None)
        for name in args.pages.split(','):
            page.goto("/"+("" if name=="home" else name))
            page.wait_for_selector("main h1")
            if name=="signup":
                pw=page.locator('#authForm [name=password]')
                assert pw.get_attribute('minlength')=='6' and pw.get_attribute('placeholder')=='At least 6 characters'
            if name=="studio":
                assert page.locator('#forge select,[name=rig]').count()==0
                assert page.locator('#bodyHint').is_visible()
            for size in args.sizes.split(','):
                w,h=map(int,size.split('x'))
                page.set_viewport_size(dict(width=w,height=h))
                capture(page,folder,name+str(w))
                if name=="home" and args.download:
                    info=ctx.request.get('/v1/release').json()
                    assert info["available"]
                    page.locator('[data-action="download"]').first.click()
                    dialog=page.locator('dialog[open]')
                    for os in ('mac','linux','windows'):
                        if os not in info:
                            assert not dialog.locator(f'[data-target="{os}"]').count()
                            continue
                        if dialog.locator('[data-target]').count() > 1:
                            button=dialog.locator(f'[data-target="{os}"]')
                            button.click()
                            assert button.get_attribute('aria-pressed')=='true'
                        dialog.locator(f'a[download][href="/download/{os}"]').wait_for()
                        assert info[os]["version"] in dialog.inner_text()
                        current=tuple(map(int,info[os]['version'].split('.')))
                        assert ('Future updates download in the lobby' in dialog.inner_text())==(current>=(0,7,0))
                        assert dialog.locator('.gameRelease span').evaluate("""node=>{
                            const r=document.createRange()
                            r.selectNodeContents(node)
                            return r.getClientRects().length===1 && node.innerText.endsWith('GB')
                        }""")
                        if os=='mac':
                            message=dialog.inner_text()
                            assert ('locally signed' in message)==(not info[os]["notarized"])
                            assert ('drag PromptKnight into Applications' in message)==bool(info[os]["notarized"])
                        if os=='windows':
                            copy=dialog.inner_text()
                            assert 'PromptKnight.exe' in copy
                            assert ('unsigned' in copy)==(current<(0,8,6))
                            assert ('Signed by Diffui, Inc.' in copy)==(current>=(0,8,6))
                            assert ('SmartScreen' in copy)==(current>=(0,8,6))
                            assert ('PromptsNight.exe' in copy)==(current>=(0,8,6))
                        if os=='linux':assert 'PromptKnight.sh' in dialog.inner_text() and 'Apple' not in dialog.inner_text()
                        dialog.locator('summary').click()
                        assert dialog.locator('code').text_content()==info[os]['sha256']
                        page.wait_for_function("""()=>{
                            const d=document.querySelector('dialog[open]')
                            const summary=d.querySelector('summary').getBoundingClientRect()
                            const bottom=d.querySelector('details a[download]').getBoundingClientRect().bottom
                            const r=d.getBoundingClientRect()
                            return summary.top>=r.top && bottom <= Math.min(innerHeight,r.bottom)
                        }""")
                        assert dialog.evaluate('(d)=>d.scrollWidth<=d.clientWidth')
                        capture(page,folder,'download'+os+str(w))
                    page.keyboard.press('Escape')
                    page.evaluate("window.scrollTo(0,0)")
        if args.flow:
            assert not args.production
            test_accounts(ctx,page,folder,options,sizes=args.sizes)
        browser.close()
        if errors:raise RuntimeError(errors[:4])
        print("Browser passed",args.pages,args.sizes)

def test_signup_validation(page,folder):
    # Type one character at a time. No blur, submit or server call should be
    # necessary to diagnose a space, or to clear the hint on backspace.
    sends=[]
    def watch(request):
        if request.method=='POST' and request.url.endswith('/v1/register'):
            sends.append(request.url)
    page.on("request",watch)
    form=page.locator('#authForm')
    name=form.locator('[name=username]')
    email=form.locator('[name=email]')
    pw=form.locator('[name=password]')
    def issue(el):
        message=page.locator('#'+el.get_attribute('aria-describedby')).text_content()
        assert bool(message)==(el.get_attribute('aria-invalid')=='true')
        assert el.evaluate('x=>x.checkValidity()')==bool(not message)
        return message
    assert form.locator('[aria-invalid=true]').count()==0
    name.press_sequentially('Tern ')
    assert name.evaluate('x=>x===document.activeElement') and 'spaces' in issue(name)
    assert form.locator('[aria-invalid=true]').count()==1
    assert form.get_by_label('Username',exact=True).count()==1
    capture(page,folder,'signup-space')
    name.press('Backspace')
    assert not issue(name)
    for val,expected in [(' xz','spaces'),('xZ','3'),('name!','A–Z'),('x'*19,'18'),('Tern_8','')]:
        name.fill(val)
        message=issue(name)
        assert (expected in message if expected else not message)
    for addr,valid in [('a@example',False),('a..b@test.co',False),('a+1@example.test',True)]:
        email.fill(addr)
        assert bool(issue(email))!=valid
    for value,valid in [('🐢'*65,False),('🐢'*64,True),('aβ🐢三é',False),('aβ🐢三éø',True)]:
        pw.fill(value)
        assert bool(issue(pw))!=valid
    name.fill('');email.fill('');pw.fill('')
    form.locator('button[type=submit]').click()
    assert name.evaluate('x=>x===document.activeElement')
    assert all([issue(name),issue(email),issue(pw)])
    size=page.viewport_size
    page.set_viewport_size(dict(width=320,height=820))
    capture(page,folder,'signup-correction')
    assert page.evaluate('document.body.scrollWidth<=window.innerWidth')
    assert form.evaluate('x=>x.scrollWidth<=x.clientWidth')
    page.set_viewport_size(size)
    assert not sends
    page.remove_listener("request",watch)

def test_accounts(ctx,page,folder,options,sizes):
    api=ctx.request
    def post(url,expect=200,**body):
        r=api.post('/v1/'+url,data=body,headers={'Content-Type':'application/json'})
        assert r.status==expect,(url,r.status)
        return r.json()
    username="qa_"+uuid.uuid4().hex[:10]
    password=uuid.uuid4().hex[:6]
    page.goto('/studio#from-game=Fox%20with%20a%20satchel&rig=radial')
    page.wait_for_selector('#forge')
    assert page.locator('#prompt').input_value()=='Fox with a satchel'
    assert not page.locator('[name=rig]').count() and '#' not in page.url
    page.goto('/')
    page.locator('.teaser button').nth(2).click()
    page.locator('#promptbar button').click()
    page.wait_for_selector('#forge')
    assert 'corgi' in page.locator('#prompt').input_value()
    page.locator('#ref').set_input_files(ROOT/'Content/Ink/dash.png')
    page.wait_for_selector('.refIcon')
    page.locator('#order').click()
    test_signup_validation(page,folder)
    page.locator('[name=username]').fill(username)
    page.locator('[name=email]').fill(username+'@example.test')
    pw=page.locator('#authForm [name=password]')
    assert pw.get_attribute('minlength')=='6' and pw.get_attribute('placeholder')=='At least 6 characters'
    for text,valid in [('abcde',False),('aβ🐢三é',False),('aβ🐢三éø',True),(password,True)]:
        pw.fill(text)
        assert pw.evaluate('el=>el.checkValidity()')==valid
    page.locator('#authForm button').click()
    page.wait_for_selector('#forge')
    assert page.locator('.refIcon').is_visible() and 'corgi' in page.locator('#prompt').input_value()
    page.set_viewport_size(dict(width=1440,height=900))
    capture(page,folder,'reference')
    with page.expect_request(lambda r:r.method=='POST' and r.url.endswith('/v1/skins')) as sent:
        page.locator('#order').click()
    assert 'rig' not in sent.value.post_data_json
    page.wait_for_selector('.job')
    items=api.get('/v1/skins').json()['skins']
    assert items[0]['hasReference'] and items[0]['position']==1 and items[0]['rig']=='auto'
    capture(page,folder,'queue')
    page.locator('[data-action=cancelJob]').click()
    page.locator('[data-action=confirmCancel]').click()
    page.wait_for_selector('#order')
    assert not api.get('/v1/skins').json()['skins']
    if page.locator('[data-action=clearImage]').count():
        page.locator('[data-action=clearImage]').click()
    page.locator('#prompt').fill('A freckled orange octopus with turquoise eyes')
    with page.expect_request(lambda r:r.method=='POST' and r.url.endswith('/v1/skins')) as sent:
        page.locator('#order').click()
    assert 'rig' not in sent.value.post_data_json
    page.wait_for_selector('.job')
    prompt_only=api.get('/v1/skins').json()['skins'][0]
    assert prompt_only['rig']=='auto' and not prompt_only['hasReference']
    headers={'Authorization':'Bearer '+options['free']}
    claim=api.post('/v1/worker/claim',data={},headers=headers)
    assert claim.status==200
    job=claim.json()['job']
    assert job['id']==prompt_only['id']
    page.reload()
    page.wait_for_selector('.job')
    assert 'Creating' in page.locator('.job h2').text_content()
    # Simulate the overdue UI independently of the server's clock. The
    # lease and deadline calculations are exercised in restart_test.go.
    snapshot=api.get('/v1/skins').json()
    capture_url="**/v1/skins"
    # Exercise both outcomes and a two-animation notice without inventing a live match.
    sample=dict(snapshot,skins=[dict(snapshot['skins'][0],id='p'+str(i)*32,state='ready',ownership=own,
        title='Lantern',grade=grade,affectedAnimations=['swing','carry_shotgun'] if grade=='imperfect' else [])
        for i,(own,grade) in enumerate([('trial','imperfect'),('kept','imperfect'),('trial','normal')])])
    page.route(capture_url,lambda route:route.fulfill(json=sample))
    page.route('**/v1/skins/*/portrait',lambda route:route.fulfill(path=ROOT/'Content/Ink/sumi.png'))
    try:
        page.reload()
        tiles=page.locator('.skinTile')
        tiles.first.wait_for()
        assert 'hammer swing, carry shotgun' in tiles.first.text_content()
        assert 'deleted' in tiles.first.text_content()
        assert 'deleted' not in tiles.nth(1).text_content()
        assert 'Unlocked in your locker' in tiles.nth(1).text_content()
        assert 'Normal' in tiles.nth(2).text_content()
        for w,h in [(1440,900),(390,844)]:
            page.set_viewport_size(dict(width=w,height=h))
            assert tiles.evaluate_all('nodes=>nodes.every(d=>d.scrollWidth<=d.clientWidth+1)')
            page.locator('.gallery').screenshot(path=folder/('grade'+str(w)+'.png'))
        page.set_viewport_size(dict(width=1440,height=900))
        # A saved job can recover completely between two polls. There is
        # no new currentJob in that case and the prompt must keep focus.
        repaired=sample['skins'][-1]
        repaired.update(state='failed',title='',grade='',message='Motion check failed.')
        page.reload()
        expect(tiles.last.locator('.flag')).to_have_text('Failed')
        field=page.locator('#prompt')
        field.fill('A small sky captain')
        field.focus()
        field.evaluate('el=>el.setSelectionRange(2,7)')
        repaired.update(state='ready',title='Recovered pilot',grade='normal',message='')
        expect(tiles.last.locator('h3')).to_have_text('Recovered pilot',timeout=17000)
        assert field.evaluate("el=>document.activeElement===el && el.value==='A small sky captain' && el.selectionStart===2 && el.selectionEnd===7")
        assert tiles.last.locator('.motionGrade').text_content()=='Normal'
    finally:
        page.unroute('**/v1/skins/*/portrait')
        page.unroute(capture_url)
    for ui_state,notice in [('queued','A skin ahead of you'),('working','Your skin is taking longer')]:
        snapshot['skins'][0].update(delayed=True,online=True,state=ui_state,position=2 if ui_state=='queued' else 1)
        page.route(capture_url,lambda route:route.fulfill(json=snapshot))
        try:
            page.reload()
            page.locator('.job .eta',has_text=notice).wait_for()
            assert 'Estimated finish' not in page.locator('.job .eta').inner_text()
            if ui_state=='queued':
                assert '#2' in page.locator('.job h2').text_content()
        finally:
            page.unroute(capture_url)
    data=(ROOT/'Content/Ink/sumi.png').read_bytes()
    status=dict(id=job['id'],lease=job['lease'],state='working',progress=.53,seconds=840,step='video',message="Filming Sumi · 23 / 51")
    assert api.post('/v1/worker/tick',headers=headers,data=status).ok
    assert api.put('/v1/worker/store/'+job['id']+'/bind',headers={**headers,'X-PK-Lease':job['lease']},data=data).ok
    page.locator('.workshop img').wait_for(timeout=12500)
    page.locator('.job .eta',has_text='Estimated finish').wait_for()
    assert page.locator('.workshop h2').inner_text().lower()=='model preview'
    assert page.locator('.phases li[aria-current]').inner_text()=='Film'
    for w,h in [(1440,900),(1024,768),(390,844)]:
        page.set_viewport_size(dict(width=w,height=h))
        assert page.evaluate('document.body.scrollWidth<=window.innerWidth')
        if w<800:page.locator('.workshop').scroll_into_view_if_needed()
        capture(page,folder,'creating'+str(w))
    page.set_viewport_size(dict(width=1440,height=900))
    page.locator('[data-action=cancelJob]').click()
    page.get_by_text('stop creating this skin',exact=False).first.wait_for()
    page.locator('[data-action=confirmCancel]').click()
    page.wait_for_selector('#order')
    assert not api.get('/v1/skins').json()['skins']
    stop=api.post('/v1/worker/tick',data=dict(id=job['id'],lease=job['lease'],state='working'),headers=headers)
    assert stop.status==409 and stop.json()['code']=='canceled'
    page.locator('nav a[href="/stats"]').click()
    page.wait_for_selector('.stats')
    assert page.locator('.numbers strong').last.inner_text()=='—'
    capture(page,folder,'stats')
    link=post("link/start")
    page.goto('/link#'+link['code'])
    page.wait_for_selector('.pairCode')
    capture(page,folder,'link')
    page.locator('#pair button').click()
    page.get_by_text('Game linked',exact=False).first.wait_for()
    game=post("link/poll",secret=link['secret'])
    assert game['user']['username']==username
    assert page.request.get('/v1/stats').json()['owned']==0
    pick=api.get('/v1/locker?draw=1').json()['assigned']['id']
    post('results',match=uuid.uuid4().hex,mode='solo',scores=[dict(id=game['user']['id'],rank=2,eliminations=6,skin=pick)])
    assert api.get('/v1/stats').json()['owned']==0
    second=api.get('/v1/locker?draw=1').json()['assigned']['id']
    assert second!=pick
    post('results',match=uuid.uuid4().hex,mode='solo',scores=[dict(id=game['user']['id'],rank=1,eliminations=0,skin=second)])
    other=ctx.browser.new_context(base_url=options['origin'])
    friend='party_'+uuid.uuid4().hex[:9]
    assert other.request.post('/v1/register',data=dict(username=friend,email=friend+'@example.test',password=uuid.uuid4().hex)).ok
    assert other.request.post('/v1/friends',data=dict(username=username,action='add')).ok
    page.goto('/stats')
    page.locator('[data-op=accept]').click()
    page.locator('[data-op=invite]').wait_for()
    page.locator('[data-op=invite]').click()
    assert other.request.get('/v1/social').json()['invites'][0]['username']==username
    assert other.request.post('/v1/party',data=dict(action='accept',username=username)).ok
    assert options["origin"].startswith("http://127.0.0.1:")
    for i in range(4):
        visitor=ctx.browser.new_context(base_url=options['origin'])
        contact='squad_'+uuid.uuid4().hex[:10]
        assert visitor.request.post('/v1/register',data=dict(username=contact,email=contact+'@example.test',password=uuid.uuid4().hex)).ok
        assert visitor.request.post('/v1/friends',data=dict(action='add',username=friend)).ok
        assert other.request.post('/v1/friends',data=dict(action='accept',username=contact)).ok
        assert other.request.post('/v1/party',data=dict(action='invite',username=contact)).ok
        assert visitor.request.post('/v1/party',data=dict(action='accept',username=friend)).ok
    assert visitor.request.post('/v1/party?wire=21',data=dict(action='observe',squad=1)).ok
    page.reload()
    expect(page.locator('#social h3')).to_contain_text('6/108')
    expect(page.locator('#social').get_by_role('img',name='Squad 2',exact=True).first).to_have_css('background-color','rgb(255, 200, 101)')
    expect(page.locator('#social').get_by_role('img',name='Observer',exact=True)).to_have_count(1)
    expect(page.locator('#social').get_by_role('img',name='Player',exact=True)).to_have_count(4)
    menu=page.locator(f'[data-action=partyMenu][data-name="{contact}"]')
    assert page.locator(f'[data-op=add][data-name="{contact}"]').count()==0
    menu.click()
    page.locator('dialog [data-op=promote]').click()
    expect(page.locator('#social').get_by_role('img',name='Party host')).to_have_count(1)
    expect(page.locator('#social').get_by_role('img',name='Moderator')).to_have_count(1)
    expect(page.locator('#social .friend small').filter(has_text='Moderator')).to_have_count(0)
    assert visitor.request.get('/v1/social').json()['permissions']['arrange']
    menu.click()
    expect(page.locator('dialog').get_by_role('img',name='Moderator')).to_be_visible()
    page.locator('dialog [data-op=demote]').click()
    expect(page.locator('#social').get_by_role('img',name='Moderator')).to_have_count(0)
    page.locator('[data-op=policy]').click()
    expect(page.locator('#social')).to_contain_text('Squads locked')
    assert not visitor.request.get('/v1/social').json()['permissions']['selfAssign']
    watcher_page=visitor.new_page()
    watcher_page.goto('/stats')
    watcher_page.locator('[data-op=autosub][data-mode=on]').click()
    expect(watcher_page.locator('[data-op=autosub][data-mode=off]')).to_be_visible()
    assert next(f for f in visitor.request.get('/v1/social').json()['party'] if f['username']==contact)['autoSub']
    watcher_page.close()
    page.locator('[data-op=screening][data-mode=on]').click()
    expect(page.locator('#social')).to_contain_text('Screening on')
    assert visitor.request.get('/v1/social').json()['screening']
    page.locator('[data-op=screening][data-mode=off]').click()
    expect(page.locator('#social')).to_contain_text('Watch squadmates until your squad is out')
    menu.click()
    page.locator(f'[data-op=add][data-name="{contact}"]').click()
    expect(page.locator('dialog')).not_to_be_visible()
    assert any(f['username']==username and f['relation']=='received' for f in visitor.request.get('/v1/social').json()['friends'])
    menu.click()
    page.locator('dialog summary').click()
    page.locator('dialog [data-op=bench][data-squad="2"]').click()
    expect(page.locator('dialog')).not_to_be_visible()
    watcher=next(f for f in visitor.request.get('/v1/social').json()['party'] if f['username']==contact)
    assert watcher['observer'] and watcher['squad']==2 and not watcher.get('autoSub')
    menu.click()
    page.locator('dialog summary').click()
    page.locator('dialog [data-op=assign][data-squad="2"]').click()
    expect(page.locator('dialog')).not_to_be_visible()
    assert next(f for f in visitor.request.get('/v1/social').json()['party'] if f['username']==contact)['squad']==2
    menu.click()
    page.locator('dialog [data-op=kick]').click()
    page.locator('dialog [data-action=confirmed]').click()
    expect(page.locator('#social h3')).to_contain_text('5/108')
    assert len(visitor.request.get('/v1/social').json()['party'])==1
    page.reload()
    page.locator('[data-op=leave]').wait_for()
    assert page.locator('.numbers strong').nth(2).inner_text()=='6'
    assert page.locator('.numbers strong').last.inner_text()=='#1.5'
    assert page.locator('.numbers span').last.text_content()=='Average place'
    size_before=page.viewport_size
    for size in sizes.split(','):
        w,h=map(int,size.split('x'))
        page.set_viewport_size(dict(width=w,height=h))
        text=page.locator('.profile .name').get_by_text('1 skin unlocked',exact=True)
        assert text.is_visible() and text.evaluate('(e)=>e.scrollWidth<=e.clientWidth+1')
        assert page.evaluate('document.body.scrollWidth<=window.innerWidth')
        assert page.locator('.numbers>div').last.evaluate('(e)=>e.scrollWidth<=e.clientWidth+1')
        capture(page,folder,'locker'+str(w))
    page.set_viewport_size(size_before)
    capture(page,folder,'squad')
    page.set_viewport_size(dict(width=390,height=844))
    capture(page,folder,'squadMobile')
    page.locator('.out').click()
    page.locator('.heroCopy').wait_for()
    page.locator('.auth [href="/login"]').click()
    page.locator('[name=username]').fill(username.lower())
    page.locator('[name=password]').fill(password)
    page.locator('#authForm button').click()
    page.wait_for_selector('.stats')
    assert api.get('/v1/me').json()['username']==username
    page.locator('[data-action=download]').click()
    for os in ('mac','linux','windows'):
        page.locator(f'dialog [data-target="{os}"]').click()
        with page.expect_download() as ready:
            page.locator(f'dialog a[download][href="/download/{os}"]').click()
        expected=b'PromptKnight local test archive' if os=='mac' else f'PromptKnight local {os} archive'.encode()
        assert ready.value.path().read_bytes()==expected
    page.keyboard.press('Escape')
    other.close()
    print('Reference, signup, queue/cancel, pairing, match stats, social, relogin and download passed.')

if __name__=="__main__":
    q=argparse.ArgumentParser()
    q.add_argument("--pages",default="home,studio,signup")
    q.add_argument("--output",default="Web40")
    q.add_argument("--sizes",default="1440x900,1024x768,390x844")
    q.add_argument("--fixture",default="preview40")
    q.add_argument("--production",action="store_true")
    q.add_argument("--flow",action="store_true")
    q.add_argument("--download",action="store_true")
    main(q.parse_args())
