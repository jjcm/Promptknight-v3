"""Public board on isolated synthetic results, both signed out and signed in."""
import json,re,sys
from playwright.sync_api import sync_playwright,expect
from cloud import OPS

def run():
    cfg=json.load(sys.stdin)
    origin=cfg['origin']
    assert re.fullmatch(r'https://127\.0\.0\.1:[0-9]+',origin)
    folder=OPS.parent/'Leaderboard'
    folder.mkdir(exist_ok=True)
    with sync_playwright() as pw:
        browser=pw.chromium.launch(channel="chrome",args=["--disable-gpu"])
        ctx=browser.new_context(ignore_https_errors=True,base_url=origin)
        page=ctx.new_page()
        errors=[]
        page.on("pageerror",lambda e:errors.append(str(e)[:112]))
        page.set_default_timeout(6500)
        sizes=[(1440,920),(1024,870),(960,780),(820,820),(768,790),(760,790),(390,844),(350,760),(320,710)]
        def check(tag):
            for w,h in sizes:
                page.set_viewport_size(dict(width=w,height=h))
                page.evaluate("document.fonts.ready")
                issue=page.evaluate("""()=>[...document.querySelectorAll('body,#navbar,#navbar nav,.boardBar,.boardModes,#boardData,thead th,tbody td')].filter(e=>e.scrollWidth>e.clientWidth+2).map(e=>[e.tagName,e.className,e.scrollWidth,e.clientWidth])""")
                if w in (1440,768,390,320) or issue:
                    page.screenshot(path=folder/(tag+str(w)+'.png'))
                assert not issue,(tag,w,issue)
        page.goto('/leaderboard')
        rows=page.locator('#boardData tbody tr')
        expect(rows).to_have_count(25)
        expect(page.locator('.auth a[href="/login"]')).to_be_visible()
        expect(page.locator('#navbar nav [aria-current]')).to_have_text('Leaderboard')
        check('guest')
        page.get_by_text('Next',exact=True).click()
        expect(rows).to_have_count(3)
        page.get_by_text('Previous',exact=True).click()
        expect(rows).to_have_count(25)
        name=page.locator('#boardSearch')
        rank=rows.filter(has_text='Moonstone').locator('.standing').inner_text()
        name.fill('MOON')
        expect(rows).to_have_count(1)
        expect(rows.locator('.standing')).to_have_text(rank)
        expect(name).to_be_focused()
        name.fill('Nothing')
        expect(page.locator('.boardEmpty')).to_have_text('No players found.')
        name.fill('')
        expect(rows).to_have_count(25)
        page.locator('[data-mode="party"]').click()
        page.locator('#boardPeriod').select_option('week')
        expect(page).to_have_url(origin+'/leaderboard?mode=party&period=week')
        page.reload()
        expect(page.locator('[data-mode="party"]')).to_have_attribute('aria-pressed','true')
        expect(page.locator('#boardPeriod')).to_have_value('week')
        expect(rows).to_have_count(25)
        ctx.add_cookies([dict(name="__Host-promptknight",value=cfg["web"],url=origin+'/',secure=True,httpOnly=True)])
        page.goto('/')
        page.locator('nav a[href="/admin"]').wait_for()
        page.locator('nav a[href="/leaderboard"]').click()
        expect(page.locator('tr.mine')).to_contain_text('BlueJay')
        check('mine')
        page.go_back()
        expect(page.locator('.heroCopy')).to_be_visible()
        assert not errors,errors
        browser.close()
        print('Leaderboard passed public link, rank, search, paging, mode, period, own row and 18 layouts')

if __name__=='__main__':run()
