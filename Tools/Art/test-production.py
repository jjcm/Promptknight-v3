"""Offline visual and scheduling checks for Production.html."""
import json
from pathlib import Path
from playwright.sync_api import sync_playwright

root=Path('Proof')
dest=Path('Saved/QA/Clock')
dest.mkdir(exist_ok=True,parents=True)
url=(root/'Production.html').resolve().as_uri()
with sync_playwright() as p:
    b=p.chromium.launch(channel='chrome',headless=True,args=['--disable-background-networking','--mute-audio'])
    s=b.new_page()
    errors=[]
    s.on('pageerror',lambda e:errors.append(str(e)))
    def failed(r):
        # Chromium drops in-flight byte ranges when seeking or changing clips.
        # Check the actual decoded frame below for every film and every seek.
        if (r.resource_type=='media' and r.failure=='net::ERR_ABORTED'
            and (r.url in {(root/f'Studio/Starclaw/Reader{n}.mp4').resolve().as_uri() for n in (6,8)}
                 or r.url==(root/'Validation/Timing/SpikeCap/Runtime.mp4').resolve().as_uri())):return
        errors.append((str(r.url),r.failure))
    s.on('requestfailed',failed)
    s.goto(url)
    s.evaluate('document.fonts.ready')
    assert not errors,errors
    assert s.locator('#total').inner_text()=='05:29'
    for w,h in [(1440,1050),(1024,840),(820,1024),(390,844),(320,640)]:
        s.set_viewport_size(dict(width=w,height=h))
        assert s.evaluate('document.documentElement.scrollWidth<=window.innerWidth')
        assert s.evaluate('Array.from(document.images).every(i=>i.complete&&i.naturalWidth>0)')
        s.screenshot(path=dest/(str(w)+'.png'),full_page=True)
        assert s.locator('#spike').is_visible()
        assert s.locator('#sTiles span').count()==42
        assert s.locator('#sElapsed').inner_text()=='11.47 s'
        s.locator('#sRange').fill('0')
        assert s.locator('#sTiles [data-state="0"]').count()==42
        s.locator('#sRange').fill('11.48')
        assert s.locator('#sTiles [data-state="2"]').count()==42
        s.locator('#sRange').fill('9.61')
        assert s.locator('#sStep button').count()==10
        if w==1440:
            s.locator('#sStep button').nth(3).click()
            s.wait_for_function("""()=>{const film=document.getElementById('sFilm')
                return film.currentTime>3 && film.readyState>=2 && !film.seeking && !film.error && film.videoWidth>700}""")
            s.locator('#sFilm').evaluate('(film)=>film.pause()')
        s.locator('#spike').screenshot(path=dest/('spike-'+str(w)+'.png'))
        assert s.locator('#course').is_visible()
        def course(v):
            assert s.locator('#courseClock').inner_text()==v,s.locator('#courseClock').inner_text()
            assert s.evaluate('document.documentElement.scrollWidth<=window.innerWidth')
        course('05:46')
        s.locator('#course').screenshot(path=dest/('course-'+str(w)+'.png'))
        assert s.locator('#courseReaders button').count()==4
        s.locator('#cReal').click()
        assert not s.locator('#courseOptions').is_visible()
        course('36:32')
        assert s.locator('#courseRows>div').count()==6
        s.locator('#cPool').click()
        course('08:56')
        s.locator('#courseSteps').check()
        course('07:42')
        assert s.locator('#courseWide').is_visible()
        assert not s.locator('#bodyStart').is_visible()
        s.locator('#splitBody').click()
        course('09:09')
        s.locator('#pairedBody').click()
        course('08:44')
        assert 'Motion retries' in s.locator('#courseRows').inner_text()
        s.locator('#courseCold').check()
        course('10:48')
        assert 'over' in s.locator('#courseBudget').inner_text()
        s.locator('#courseCold').uncheck()
        s.locator('#warmEye').click()
        course('09:07')
        assert '09:07' in s.locator('#courseLive').text_content()
        assert s.evaluate('document.documentElement.scrollWidth<=window.innerWidth')
        s.locator('#course').screenshot(path=dest/('retries-'+str(w)+'.png'))
        s.locator('#noBody').click()
        course('08:05')
        s.locator('#coldEye').click()
        course('10:24')
        assert 'over' in s.locator('#courseBudget').inner_text()
        assert 'Wider eye shot' in s.locator('#courseRows').inner_text()
        s.locator('#noEye').click()
        course('07:42')
        assert '01:46' in s.locator('#courseLaneValue').inner_text()
        s.locator('#courseLane').fill('44')
        assert '19.2 s' in s.locator('#courseLaneValue').inner_text()
        s.locator('#cBatch').click()
        course('05:46')
        assert not s.locator('#courseStepsRow').is_visible()
        s.locator('#cPool').click()
        s.locator('#courseLane').fill('8')
        s.locator('#courseSteps').uncheck()
        assert not s.locator('#courseWide').is_visible()
        course('08:56')
        s.locator('#courseLane').fill('1')
        assert 'over' in s.locator('#courseBudget').inner_text()
        s.locator('#courseLane').fill('8')
        s.locator('#cBatch').click()
        s.locator('#courseExtra').fill('60')
        course('06:46')
        s.locator('#courseExtra').fill('0')
        assert 'median' in s.locator('#courseHeadline').inner_text()
        s.locator('#coursePickup').check()
        assert 'Deliver and equip' in s.locator('#courseRows').inner_text()
        assert s.locator('#courseLocal').inner_text() in s.locator('#courseRows').inner_text()
        s.locator('#coursePickup').uncheck()
        s.locator('#courseReaders button').last.click()
        course('05:49')
        s.locator('#courseReaders button').first.click()
        s.locator('#courseVideo').fill('45')
        course('05:46')
        s.locator('#courseVideo').fill('300')
        assert 'filming' in s.locator('#courseBound').inner_text()
        s.locator('#courseVideo').fill('20')
        s.locator('#courseSpeed').fill('1')
        assert s.locator('#courseClock').inner_text()>'06:00'
        s.locator('#courseSpeed').fill('1.8')
        course('05:46')
        assert s.locator('#pilot').is_visible()
        for item in s.locator('#pilotTabs button').all():
            item.click()
            assert item.inner_text() in s.locator('#pilotActor').inner_text()
            assert s.locator('#pilotMeasures button').count()==5
            assert s.locator('#shotRail button').count()==6
            assert 'matched byte for byte' in s.locator('#repeatability').inner_text()
            s.locator('#shotRail button').first.click()
            assert 'to load' in s.locator('#pilotInspect').inner_text()
            s.locator('#pilotMeasures button').first.click()
            assert 'pose fit' in s.locator('#pilotInspect').inner_text()
            s.locator('#pilotMeasures button').last.click()
            assert 'portrait take' in s.locator('#pilotInspect').inner_text()
            s.locator('#coldStart').uncheck()
            s.locator('#pilotKnob').fill('1')
            solo=float(s.locator('#poolEstimate b').inner_text().split()[0])
            s.locator('#pilotKnob').fill('5')
            warm=float(s.locator('#poolEstimate b').inner_text().split()[0])
            assert 4*warm<solo<=5*warm+.01
            assert s.locator('#poolChart>div').count()==5
            s.locator('#coldStart').check()
            assert float(s.locator('#poolEstimate b').inner_text().split()[0])>warm
            s.locator('#coldStart').uncheck()
            s.locator('#pilotKnob').fill('2')
            assert s.evaluate('document.documentElement.scrollWidth<=window.innerWidth')
        s.locator('#pilotTabs button').first.click()
        s.locator('#pilotMeasures button').first.click()
        s.locator('#pilot').screenshot(path=dest/('pilot-'+str(w)+'.png'))
        assert s.evaluate("""() => {
            const rect=id=>document.getElementById(id).getBoundingClientRect()
            return rect('gripPlot').bottom<=rect('gripRuler').top && rect('gripRuler').bottom<rect('gripNote').top
        }""")
        assert s.locator('#fitTabs button').count()==7
        for i,item in enumerate(s.locator('#fitTabs button').all()):
            item.click()
            assert s.locator('#fitTabs button[aria-pressed=true]').count()==1
            assert item.inner_text()==s.locator('#fitName').inner_text()
            assert s.locator('#fitRows article').count()==(2 if i<2 else 1)
            assert '8 test poses passed' in s.locator('#fitAudit').inner_text()
            assert s.evaluate('document.documentElement.scrollWidth<=window.innerWidth')
        s.locator('#fitTabs button').first.click()
        assert '04:05' in s.locator('#fitHeadline').inner_text()
        assert s.locator('#fitRows li').count()==10
        assert s.locator('#fitRows li.repair').count()==4
        s.locator('#firstfit').screenshot(path=dest/('firstfit-'+str(w)+'.png'))
        assert s.locator('#costs .row').count() in (9,10)
        for item in s.locator('#selectField button').all():
            item.click()
            assert item.inner_text() in s.locator('#fieldLabel').inner_text()
            assert '37 motion' in s.locator('#parallel').inner_text()
            if item.inner_text() in ('Sunspot','Coral Pearl'):
                assert s.locator('#applyReplay').is_visible()
                assert not s.locator('#useReplay').is_checked()
                actual=s.locator('#fieldTime').inner_text()
                proposal=s.locator('#proposal strong').inner_text()
                s.locator('#useReplay').check()
                assert s.locator('#proposal strong').inner_text()!=proposal
                assert s.locator('#fieldTime').inner_text()==actual
                if item.inner_text()=='Coral Pearl':
                    delayed=s.locator('#proposal strong').inner_text()
                    s.locator('#sculptSlots').fill('4')
                    assert s.locator('#slotsOut').inner_text()=='4'
                    assert s.locator('#proposal strong').inner_text()!=delayed
                    s.locator('#sculptSlots').fill('2')
                s.locator('#packLag').fill('70')
                assert s.locator('#lagOut').inner_text() == '01:10'
                s.locator('#packLag').fill('15')
                s.locator('#useReplay').uncheck()
                assert s.locator('#proposal strong').inner_text()==proposal
            else:
                assert not s.locator('#applyReplay').is_visible()
            assert s.evaluate('document.documentElement.scrollWidth<=window.innerWidth')
        s.locator('#selectField button').first.click()
        before=s.locator('#proposal strong').inner_text()
        s.locator('#newSpeed').fill('1')
        assert before!=s.locator('#proposal strong').inner_text()
        s.locator('#newSpeed').fill('1.8')
        s.locator('#field').screenshot(path=dest/('field-'+str(w)+'.png'))
        assert s.locator('#streamBars button').count()==36
        s.locator('#streamBars button').nth(3).click()
        assert 'Pistol' in s.locator('#streamDetail').inner_text()
        for choice in s.locator('#burstPicks button').all():
            choice.click()
            assert '51 clips' in s.locator('#burstSummary').inner_text()
            assert s.locator('#burstTrials a').count()>=1
            assert s.evaluate('document.documentElement.scrollWidth<=window.innerWidth')
            for link in s.locator('#burstTrials a').all():
                assert (root/link.get_attribute('href')).is_file()
        s.locator('#concurrent').screenshot(path=dest/('burst-'+str(w)+'.png'))
        s.evaluate('window.scrollTo(0,0)')
    s.set_viewport_size(dict(width=1320,height=900))
    for label in ['solo','farm','batch']:
        s.locator('[data-mode="'+label+'"]').click()
        for choice in s.locator('.cast').all():
            choice.click()
            assert s.locator('#bars .item').count()>=6
            assert not errors,errors
            assert s.locator('#shots button').count() in [36,38,39,40]
            assert s.evaluate('''()=>{
             const q=Timing.project(runs[key],allProof,options());
             return q.rows.every(r=>r.duration>0 && r.start+r.duration<=q.total+.05)
             && (q.measured? Math.abs(q.rows.reduce((a,r)=>a+r.duration,0)-q.total)<.05 : q.margin===600-q.total)
            }''')
    s.locator('[data-key="delta"]').click()
    assert s.locator('#readerGrid a').count()==4
    film=s.locator('#gripMovie')
    def seek_frame():
        s.wait_for_function("""() => {
           const movie=document.getElementById('gripMovie')
           return movie.readyState>=2 && !movie.seeking && !movie.error && movie.videoWidth===1920
        }""",timeout=8000)
    for k,name in enumerate(('berryread60','tenread60')):
        s.locator('#gripCast button').nth(k).click()
        seek_frame()
        assert film.evaluate('v=>v.currentSrc').endswith('Reader'+str(6+2*k)+'.mp4')
        assert name in s.locator('#gripFile').get_attribute('href')
        shots=s.locator('#gripShots button')
        assert shots.count()==6
        for i in range(6):
            shots.nth(i).click()
            seek_frame()
            assert s.locator('#gripJump').inner_text().split('· ')[1] in s.locator('#gripNow').inner_text()
            start=float(film.evaluate('v=>v.currentTime'))
            s.locator('#gripNext').click()
            s.locator('#gripPrev').click()
            seek_frame()
            assert abs(float(film.evaluate('v=>v.currentTime'))-start)<.001
        shots.nth(k).click()
        seek_frame()
        s.locator('#gripPlay').click()
        s.wait_for_function('()=>!document.getElementById("gripMovie").paused')
        s.wait_for_timeout(225)
        s.locator('#gripPlay').click()
        assert film.evaluate('v=>v.paused')
        s.locator('#gripJump').click()
        seek_frame()
        s.locator('#grips').screenshot(path=dest/('hands'+str(k)+'.jpg'),quality=90)
    s.set_viewport_size(dict(width=390,height=844))
    s.locator('#grips').screenshot(path=dest/'hands-mobile.jpg',quality=90)
    s.set_viewport_size(dict(width=1320,height=900))
    s.locator('#faster').check()
    assert s.locator('#total').inner_text()<'05:29'
    short=s.locator('#total').inner_text()
    s.locator('#tool').check()
    assert s.locator('#total').inner_text()>short
    assert s.locator('#bars').inner_text().find('Hammer clearance')>=0
    s.locator('[data-key="tango"]').click()
    assert not s.locator('#faster').is_visible()
    assert s.evaluate('options().rehearsal')==0
    s.locator('[data-key="delta"]').click()
    s.locator('#restore').click()
    s.locator('#retake').check()
    s.locator('#extraShape').check()
    s.locator('#delay').fill('300')
    assert 'over' in s.locator('#verdict').inner_text()
    s.locator('#restore').click()
    assert s.locator('#total').inner_text()=='05:29'
    s.locator('[data-mode="solo"]').click()
    assert s.locator('#total').inner_text()=='40:28'
    values=[v.inner_text().splitlines()[-1] for v in s.locator('#lanes b').all()]
    assert values==['21:30','05:40','02:54','01:46','01:11','00:36'],values
    s.locator('[data-size="8"]').click()
    assert s.locator('#workergroup').is_visible() and s.locator('#workers').input_value()=='8'
    s.locator('#shots button').last.click()
    assert 'Glance' in s.locator('#take').inner_text()
    s.locator('#workers').fill('38')
    s.locator('[data-key="nova"]').click()
    assert s.locator('#workers').input_value()=='36'
    def launch(fragment):
        # Start from another document so that Chrome cannot cancel the
        # first page load during an in-page hash jump and forced reload.
        s.goto('about:blank')
        s.goto(url+'#'+fragment,wait_until='load')
        s.evaluate('document.fonts.ready')
        assert s.evaluate('Array.from(document.images).every(i=>i.complete&&i.naturalWidth>0)')
    for target in ['course','concurrent','evidence','readers','field','pilot','firstfit','grips']:
        launch(target)
        assert s.url.endswith('#'+target)
        s.wait_for_function("el=>document.querySelector('#'+el).getBoundingClientRect().top<window.innerHeight",arg=target)
    launch('spike')
    assert s.locator('#sElapsed').inner_text()=='11.47 s'
    launch('retries')
    course('08:44')
    assert s.url.endswith('#retries') and s.locator('#pairedBody').get_attribute('aria-pressed')=='true'
    assert s.locator('#courseWide').is_visible()
    launch('juno/solo')
    assert s.locator('#name').inner_text().lower()=='sandy swift'
    assert not errors,errors
    for link in s.locator('a').all():
        ref=link.get_attribute('href')
        if ref and not ref.startswith('#'):assert (root/ref.split('#')[0]).is_file(),ref
    print('Production clock passed, all profiles, widths 320–1440, all local links')
    b.close()
