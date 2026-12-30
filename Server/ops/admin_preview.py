"""Exercise the admin surface only on the loopback TestAdminBrowser fixture."""
import json
import re
import sys
from playwright.sync_api import sync_playwright, expect
from cloud import OPS

def run():
    cfg = json.load(sys.stdin)
    origin = cfg["origin"]
    assert re.fullmatch(r"https://127\.0\.0\.1:[0-9]+", origin)
    folder = OPS.parent / "AdminPreview"
    folder.mkdir(exist_ok=True)
    with sync_playwright() as driver:
        browser = driver.chromium.launch(channel="chrome")
        ctx = browser.new_context(base_url=origin, viewport={"width":1440,"height":940}, ignore_https_errors=True)
        page = ctx.new_page()
        page.set_default_timeout(7000)
        errors = []
        page.on("pageerror", lambda e:errors.append(str(e)[:100]))
        page.goto("/admin")
        page.wait_for_url("**/login?next=admin")
        ctx.add_cookies([dict(name="__Host-promptknight",value=cfg["cookie"],url=origin+"/",secure=True,httpOnly=True)])
        page.goto("/")
        page.locator('nav a[href="/admin"]').click()
        page.locator("tbody .user").first.wait_for()
        def shot(name):
            page.evaluate("document.fonts.ready")
            page.evaluate("Promise.all([...document.images].filter(i=>i.hasAttribute('src')).map(i=>{i.loading='eager';return i.decode()}))")
            over = page.evaluate("document.documentElement.scrollWidth>innerWidth || [...document.querySelectorAll('.table-frame,.meters,.console-bar,.console-width,.lane-box,.match,.filters,.repairStats,.repairStats footer')].some(n=>n.scrollWidth>n.clientWidth+1)")
            page.screenshot(path=folder/(name+".png"))
            if over:
                print(page.evaluate("""[document.documentElement,...document.querySelectorAll('.table-frame,.meters,.console-bar,.console-width,.lane-box,.match,.filters,.repairStats,.repairStats footer')].filter(n=>n.scrollWidth>n.clientWidth+1).map(n=>[n.tagName,n.className,n.scrollWidth,n.clientWidth])"""))
                raise AssertionError(name+" overflow")
            assert not page.locator("#alert").is_visible()
        def tab(key,selector):
            page.locator('[data-view="'+key+'"]').click()
            page.locator(selector).first.wait_for()
        for w,h in [(1440,940),(1024,900),(768,1024),(390,844),(320,728)]:
            page.set_viewport_size({"width":w,"height":h})
            tab("players","tbody .user")
            shot("players"+str(w))
            tab("games",".match")
            shot("games"+str(w))
            assert page.locator(".match").count()==3
            tab("queue",".lane-box ol")
            card=page.locator(".lane-box li").first
            expect(card.locator('p')).to_have_text('A corgi pilot in goggles and a leather flight jacket.')
            expect(card.locator('figcaption')).to_have_text(['Reference','Sketch'])
            assert card.locator('img').evaluate_all("async a=>{await Promise.all(a.map(i=>i.decode()));return a.length===2}")
            assert card.evaluate("d=>d.scrollWidth<=d.clientWidth+1")
            shot("queue"+str(w))
            assert page.locator(".pos").count()==5
            assert page.locator(".lane-box").first.locator(".eta").all_inner_texts()==["Delayed · awaiting a new estimate"]*4
            expect(page.locator(".lane-box").last.locator(".eta")).to_contain_text("Est.")
            page.locator(".queueDetail").first.click()
            expect(page.locator("#detail .stageLine li")).to_have_count(6)
            expect(page.locator('#detail .sourceTile')).to_have_count(2)
            expect(page.locator('#detail .studioPrompt')).to_have_text('A corgi pilot in goggles and a leather flight jacket.')
            for kind,label in [('sketch','Sketch'),('reference','Reference')]:
                chip=page.locator('#detail [data-source="'+kind+'"]')
                expect(chip).to_be_visible()
                chip.click()
                expect(page.locator('#inspectArt')).to_be_visible()
                expect(page.locator('#artCaption')).to_have_text(label)
                assert page.locator('#inspectArt img').evaluate("async n=>{await n.decode();return n.naturalWidth>0}")
                assert page.locator('#inspectArt').evaluate('d=>d.scrollWidth<=d.clientWidth+1')
                page.keyboard.press('Escape')
                expect(page.locator('#inspectArt')).not_to_be_visible()
                expect(page.locator('#detail')).to_be_visible()
                expect(chip).to_be_focused()
            assert page.locator('#detail').evaluate('d=>d.scrollWidth<=d.clientWidth+1')
            expect(page.locator('#detail .artType')).to_have_text("Sketch")
            expect(page.locator('#detail .noPreview')).to_have_count(0)
            shot('inputs'+str(w))
            page.keyboard.press("Escape")
            tab("failed",".creation")
            expect(page.locator(".creation")).to_have_count(1)
            expect(page.locator(".repairStats")).to_contain_text("Failed after Astra")
            expect(page.locator(".repairStats header")).to_contain_text("First attempts")
            expect(page.locator(".repairStats div").nth(1)).to_contain_text("2 of 2")
            expect(page.locator(".repairStats footer")).to_contain_text("1 of 1 recovered")
            shot("failed"+str(w))
            page.locator(".creation").first.click()
            expect(page.locator("#detail .cause")).to_have_text("The hammer crossed the body. The hand slipped on the hammer.")
            expect(page.locator("#detail .motionStat")).to_contain_text("21 tracked")
            expect(page.locator("#detail .stageLine .stopped")).to_have_text("Polish")
            expect(page.locator("#detail .motionToggle")).to_have_text("Pause")
            page.locator("#detail .motionToggle").click()
            expect(page.locator("#detail .motionToggle")).to_have_text("Play")
            page.locator("#detail input[type=range]").press("End")
            expect(page.locator("#detail input[type=range]")).to_have_value("19")
            expect(page.locator('#detail .sourceTile')).to_have_count(3)
            assert page.locator('#detail').evaluate('d=>d.scrollWidth<=d.clientWidth+1')
            shot("motion"+str(w))
            page.locator("#detail .swapArt").click()
            expect(page.locator("#detail .studioImage")).to_be_visible()
            page.keyboard.press("Escape")
            tab("skins",".creation")
            shot("skins"+str(w))
            page.locator(".creation").first.click()
            shot("detail"+str(w))
            assert page.locator("#detail script").count()==0
            assert "<script>" in page.locator("#detail p").first.inner_text()
            page.keyboard.press("Escape")
        tab("players","tbody .user")
        page.locator('#q').fill("Firefly")
        expect(page.locator('tbody .user')).to_have_count(1)
        page.locator(".user-skins").click()
        page.locator(".creation").first.wait_for()
        assert page.locator(".creation").count()==1
        tab("skins",".creation")
        page.locator("#next").click()
        expect(page.locator("#pages span")).to_have_text(re.compile("^25"))
        page.locator("#prev").click()
        expect(page.locator("#pages span")).to_have_text(re.compile("^1"))
        page.locator("#filter").select_option("original")
        expect(page.locator("#pages span")).to_have_text(re.compile("40$"))
        assert page.locator(".state[data-state=original]").count() > 0
        page.locator("#next").click()
        expect(page.locator("#pages span")).to_have_text(re.compile("^25"))
        assert page.locator(".state[data-state=study]").count() > 0
        ctx.clear_cookies()
        page.locator("button#refresh").click()
        page.wait_for_url("**/login?next=admin")
        assert not errors,errors
        browser.close()
    print("Admin sign-in, roster, games, queues, skins, filters, dialogs, expiry and responsive layouts passed.")

if __name__=="__main__":
    run()
