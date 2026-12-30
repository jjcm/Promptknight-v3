"""Check controls, chart navigation and narrow layouts on the offline report."""
from pathlib import Path

from playwright.sync_api import expect, sync_playwright


def verify(page, shot):
    assert page.evaluate("document.body.scrollWidth<=window.innerWidth"), shot
    assert page.evaluate("""[...document.querySelectorAll('select,button,small,#notes p')].every(
       n=>n.clientWidth+2>=n.scrollWidth || !n.clientWidth)"""), shot
    assert page.get_by_role('heading', level=2).inner_text()
    assert not any(k in page.locator('body').inner_text() for k in ('NaN', 'undefined', 'Infinity')), shot
    if page.locator('#seek').is_visible():
        seek = page.locator('#seek')
        seek.focus()
        seek.press('Home')
        was = page.locator('#readout').inner_text()
        seek.press('End')
        assert page.locator('#readout').inner_text() != was
        assert int(seek.input_value()) == int(seek.get_attribute('max'))
        page.locator('#chart').hover(position={'x': 45, 'y': 128})
        assert int(seek.input_value()) < int(seek.get_attribute('max'))
        page.mouse.move(0, 0)
    elif page.locator('#gameMetric').is_visible():
        assert page.locator('#passlist .bar').count() == 9  # 3 conditions × 3 driver caches
    else:
        assert page.locator('#passlist .bar').count() >= 10
    assert page.locator("nav [aria-pressed=true]").count() == 1


def check_log(page, width):
    page.get_by_role("button",name="My log",exact=True).click()
    assert page.locator("#logbox").is_visible() and not page.locator("#field").is_visible()
    sample = """2026-12-29T08:30:00.000Z +0.00s pid=17 === PromptKnight 0.7.9 Mac Shipping image=0xa ===
2026-12-29T08:30:02.000Z +0.00s pid=6 === PromptKnight 0.7.8 Windows Shipping image=0xf ===
2026-12-29T08:30:10.000Z +10.00s pid=17 pacing countdown n=600 from=0.0000 to=10.0000 ms=10000.000 p95=18.25 p99=23.50 peak=46.000 at=5.3180 over25=4 over50=0 over100=0
2026-12-29T08:30:18.000Z +18.00s pid=17 pacing drop n=480 from=10.0000 to=18.0000 ms=8000.000 p95=18.00 p99=21.00 peak=23.470 at=12.2000 over25=0 over50=0 over100=0
2026-12-29T08:30:33.000Z +33.00s pid=17 pacing battle n=900 from=18.0000 to=33.0000 ms=15000.000 p95=19.50 p99=30.25 peak=84.010 at=28.1000 over25=12 over50=2 over100=0
2026-12-29T08:30:34.000Z +34.00s pid=17 phase=battle <img src=x onerror=window.unwanted=true>
"""
    def load(data):
        page.locator("#chooseLog").set_input_files({"name":"test.log","mimeType":"text/plain","buffer":data.encode()})
    load(sample)
    page.locator("#session").wait_for()
    assert page.locator("#session option").count()==1
    assert "1 / 3" in page.locator("#stats").inner_text()
    assert "84.01" in page.locator("#readout").inner_text()
    assert not page.evaluate("window.unwanted")
    assert "onerror" not in page.locator("body").inner_text()
    if width in (1440,390):
        page.screenshot(path=dest/f"{width}-mylog.png",full_page=True)
    verify(page,"log")
    page.get_by_role("button",name="Boarding",exact=True).click()
    page.get_by_role("button",name="My log",exact=True).click()
    assert page.locator("#session option").count()==1
    newer = "2026-12-29T09:30:01.000Z +1.00s pid=6 pacing battle n=1 from=0.0000 to=1.0000 ms=1000.000 p95=>250 p99=>250 peak=1000.000 at=1.0000 over25=1 over50=1 over100=1"
    load(sample+newer)
    expect(page.locator('#session option')).to_have_count(2)
    assert 'over 250' in page.locator("#readout").inner_text()
    assert not page.locator('#chart [cx="NaN"]').count()
    page.locator("#session").select_option(index=1)
    assert '1 / 3' in page.locator('#stats').inner_text()
    page.locator("#clearLog").click()
    assert not page.locator("#session").count() and not page.locator("#field").is_visible()
    # 0.8.2 can fail before it has a single frame summary. Keep multiple
    # attempts separate even when two processes write to the same file.
    def evt(second,body,pid=2):
        return f"2026-12-30T21:04:{second:02d}.000Z +{second}.00s pid={pid} {body}\n"
    old=(evt(1,"relay connecting (slot, seats) 1 2")+
         evt(2,"relay connecting (slot, seats) 0 2",3)+evt(3,"relay ready",3)+
         evt(16,"relay handshake timed out")+evt(16,"relay closed (sent, received) 0 0")+
         evt(17,"relay closed (sent, received) 0 0",3))
    load(old)
    expect(page.locator('#join option')).to_have_count(2)
    expect(page.locator('#joins h3')).to_have_text('No gameplay packets')
    page.locator('#join').select_option(index=1)
    expect(page.locator('#joins h3')).to_have_text('Handshake timed out')
    assert '+15.00 s' in page.locator('#joins').inner_text()
    verify(page,'old-relay')
    newer_join=(evt(20,'match trace 315672544')+evt(20,'match reserved (slot, seats) 1 2')+
        evt(21,'player skins verified (ready, seats) 2 2')+evt(21,'relay connecting (slot, seats) 1 2')+
        evt(22,'Linux relay elapsed ms (DNS, TCP) 7 38')+evt(22,'Linux relay elapsed ms (TLS, upgrade) 0 154')+
        evt(22,'Linux relay HTTP status 0')+evt(22,'Linux relay failed (stage, curl) 2 60')+
        evt(22,'match failed (slot, ms after reservation) 1 2000')+
        evt(22,'relay closed (sent, received) 0 0')+evt(23,'relay ready <b>FAKE</b>'))
    load(sample+old+newer_join)
    expect(page.locator('#join option')).to_have_count(3)
    expect(page.locator('#joins')).to_contain_text('315672544')
    expect(page.locator('#joins h3')).to_have_text('WebSocket upgrade failed')
    assert 'FAKE' not in page.locator('body').inner_text()
    assert 'TLS verification failed' in page.locator('#joins').inner_text()
    if width in (390,1440):
        page.screenshot(path=dest/f"{width}-join.png",full_page=True)
    verify(page,'relay')
    page.locator('#logtab').select_option(index=0)
    assert not page.locator('#joins').is_visible() and page.locator('#field').is_visible()
    page.locator("#clearLog").click()
    assert not page.locator('#join').count() and '315672544' not in page.content()
    load(newer.replace("over25=1","over25=0"))
    expect(page.locator('#logmessage')).to_contain_text('No complete')
    assert not page.locator("#field").is_visible()
    load("x"*(4*1024*1024+1))
    expect(page.locator('#logmessage')).to_contain_text('4 MB')


dest = Path("Saved/QA/Passes/dashboard")
dest.mkdir(exist_ok=True, parents=True)
with sync_playwright() as ctx:
    # Keep full-page screenshots stable when the build Mac locks its display.
    browser = ctx.chromium.launch(channel='chrome', args=['--mute-audio', '--disable-background-networking',
                                                         '--disable-gpu'])
    p = browser.new_page(viewport=dict(width=1440, height=970), offline=True)
    errors = []
    p.on('pageerror', lambda ex: errors.append(str(ex)))
    p.on('requestfailed', lambda r: errors.append((r.url, r.failure)))
    p.goto(Path('Proof/FramePacing.html').resolve().as_uri())
    p.evaluate('document.fonts.ready')
    assert not errors, errors
    assert p.evaluate('document.querySelector("img").naturalWidth>0')
    for w, h in [(1440, 970), (768, 920), (390, 844), (320, 640)]:
        p.set_viewport_size(dict(width=w, height=h))
        p.reload()
        p.evaluate('document.fonts.ready')
        for section, (primary, secondary) in enumerate([('scene', 'trial'), ('pass', 'lap'), ('match', ''), ('group', ''), ('setup', ''), ('boarding', '')]):
            p.locator('nav button').nth(section).click()
            for choice in range(p.locator('#'+primary+' option').count()):
                p.locator('#'+primary).select_option(index=choice)
                p.mouse.move(0, 0)
                k = f"{w}-{primary}{choice}"
                if w in (1440, 390):
                    p.screenshot(path=dest/(k+'.png'), full_page=True, animations='disabled')
                if p.locator('#device').is_visible():
                    for device in range(p.locator('#device option').count()):
                        p.locator('#device').select_option(index=device)
                        assert p.locator('#trial').input_value() == '0'
                        assert int(p.locator('#seek').get_attribute('max')) == 1049
                        assert 'Median FPS' in p.locator('#stats').inner_text()
                        assert ('RTX PRO' in p.locator('#hardware').inner_text()) == p.evaluate("devices[device]!=='metal'")
                        for trial in range(p.locator('#trial option').count()):
                            p.locator('#trial').select_option(index=trial)
                            verify(p, f"{k}-{device}-{trial}")
                elif p.locator('#launchMetric').is_visible():
                    expect(p.locator('#shipnote')).to_be_visible()
                    expect(p.locator('#devnote')).to_be_hidden()
                    for metric in [1, 0]:
                        p.locator('#launchMetric').select_option(index=metric)
                        text = '99th percentile' if metric else 'Peak frame time'
                        expect(p.locator('#units')).to_contain_text(text)
                        verify(p, f"{k}-launch{metric}")
                elif p.locator('#gameMetric').is_visible():
                    expect(p.locator('#shipnote')).to_be_visible()
                    for metric, field in [(1, 'peak'), (0, 'fps')]:
                        p.locator('#gameMetric').select_option(index=metric)
                        want = p.evaluate('field=>data.overlap.flat().map(r=>r[field].toFixed(2))', field)
                        assert len(want) == 9 and p.locator('#passlist .bar b').all_text_contents() == want
                        verify(p, f"{k}-{field}")
                elif secondary and p.locator('#'+secondary).is_visible():
                    for trial in range(p.locator('#'+secondary+' option').count()):
                        p.locator('#'+secondary).select_option(index=trial)
                        verify(p, k+'-'+str(trial))
                else:
                    verify(p, k)
                assert not errors, errors
        check_log(p,w)
        assert not errors,errors
        print(w, h, 'passed')
    if p.evaluate("data.overlap.length"):
        p.goto(Path('Proof/FramePacing.html').resolve().as_uri()+'#overlap')
        expect(p.locator('#heading')).to_have_text('Two games on Linux')
        expect(p.locator('#units')).to_contain_text('Average FPS')
    if p.evaluate("data.focusTests.length"):
        for slug, heading in [("focus", "Switching back on Linux"), ("clients", "Two clients")]:
            p.goto(Path('Proof/FramePacing.html').resolve().as_uri()+'#'+slug)
            expect(p.locator('#heading')).to_have_text(heading)
            if slug == 'focus':
                expect(p.locator('#shipnote')).to_be_visible()
                for index, row in enumerate(p.evaluate("data.focusTests")):
                    option = index + p.evaluate("data.lobbies.drives.length")
                    p.locator('#group').select_option(index=option)
                    expect(p.locator('#shipnote')).to_contain_text(str(row["cap"])+' FPS cap')
                    fps = p.evaluate('i=>data.focusTests[i].after.refocus.toFixed(2)', index)
                    expect(p.locator('#passlist .bar b').nth(5)).to_have_text(fps)
            else:
                expect(p.locator('#devnote')).to_be_visible()
                expect(p.locator('#shipnote')).to_be_hidden()
    if p.evaluate("data.shipping.length"):
        p.goto(Path('Proof/FramePacing.html').resolve().as_uri()+'#shipping')
        expect(p.locator('#heading')).to_have_text('Landing at Tea Terraces')
        expect(p.locator('#units')).to_contain_text('Median')
        assert p.locator('#boarding option:checked').inner_text().startswith('Linux')
        assert p.locator('#passlist .bar').count() == 10
        p.locator('#boarding').select_option(index=int(p.locator('#boarding').input_value())+1)
        peak = p.evaluate('data.shipping[0].cold[0].peak.toFixed(2)')
        expect(p.locator('#passlist .bar b').first).to_have_text(peak)
        p.locator('#launchMetric').select_option(index=1)
        p99 = p.evaluate('data.shipping[0].cold[0].p99.toFixed(2)')
        expect(p.locator('#passlist .bar b').first).to_have_text(p99)
    for slug, title, label in [('duo', 'Hosting a squad', 'Host'), ('guest', 'Joining a teammate', 'Guest'),
                               ('travel','Changing worlds','Travel'), ('boarding', 'Before the drop', 'Solo')]:
        if label != 'Solo' and not p.evaluate('k => data[k].length', dict(Travel="travel", Guest="guests", Host="duos")[label]):
            continue
        p.goto(Path('Proof/FramePacing.html').resolve().as_uri()+'#'+slug)
        expect(p.locator('#heading')).to_have_text(title)
        assert p.locator('#boarding option:checked').inner_text().startswith(label)
        expect(p.locator('#shipnote')).to_be_hidden()
        expect(p.locator('#devnote')).to_be_visible()
        if slug == 'travel':
            cap = p.evaluate('data.travel[0].after.cleanup.cap')
            expect(p.locator('body')).to_contain_text(f'{cap} FPS cap')
            expect(p.locator('body')).to_contain_text('seconds 5–30')
            expect(p.locator('body')).to_contain_text('Total beyond 25 ms')
    assert not errors, errors
    n = p.evaluate("data.live.length")
    checks = [("match", n-1), ("match-1", 0), (f"match-{n}", n-1)]
    linux = p.evaluate("data.live.findIndex(x=>x.setup.renderer==='vulkan')")
    if linux >= 0:
        checks.append((f"match-{linux+1}", linux))
    for suffix, pick in checks:
        p.goto(Path('Proof/FramePacing.html').resolve().as_uri()+'#'+suffix)
        expect(p.locator('#heading')).to_have_text("Real-time matches")
        expect(p.locator('#match')).to_have_value(str(pick))
        assert '120 FPS limit' in p.locator('#lead').inner_text()
        assert 'VSync off' in p.locator('#lead').inner_text()
        device = p.evaluate("i => data.live[i].setup.device", pick)
        assert device in p.locator('#hardware').inner_text()
        verify(p, "match")
    if p.evaluate("flights.length"):
        p.goto(Path('Proof/FramePacing.html').resolve().as_uri()+'#glide')
        expect(p.locator('#heading')).to_have_text('Across Night Market')
        assert 'Night Market' in p.locator('#scene option:checked').inner_text()
        assert 'Median FPS' in p.locator('#stats').inner_text()
        assert '1 frames' not in p.locator('#stats').inner_text()
        assert int(p.locator('#seek').get_attribute('max')) == 839
        verify(p, "glide")
        if p.evaluate("drops.length"):
            p.goto(Path('Proof/FramePacing.html').resolve().as_uri()+'#drop')
            expect(p.locator('#heading')).to_have_text('Through touchdown')
            verify(p, 'drop')
        if p.evaluate("caches.length"):
            p.goto(Path('Proof/FramePacing.html').resolve().as_uri()+'#cache')
            expect(p.locator('#heading')).to_have_text('First run on Linux')
            assert "16.067" in p.locator('#notes').inner_text()
            assert "RTX PRO" in p.locator('#hardware').inner_text()
            verify(p, 'cache')
        p.goto(Path('Proof/FramePacing.html').resolve().as_uri()+'#hitches')
        expect(p.locator('#heading')).to_have_text('Frame spikes')
        assert not errors, errors
    browser.close()
