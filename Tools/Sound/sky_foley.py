"""Weather, railway and interactive props. All emitters use mono waves so
Unreal can place them in world space. Sky beds retain a common centre in stereo.
"""
from functools import partial

import numpy as np

from accents import ease, glide, struck
from timbre import D, RATE, bell

BRASS = ((1., 1., .059), (2.14, .46, .034), (3.36, .26, .017), (5.26, .18, .016))
WOOD = ((1., 1., .011), (1.39, .54, .015), (3.09, .64, .017), (4.69, .21, .009))


def knock(r, at, db, hz, body=BRASS):
    r.lay(db-3., r.drop(at, struck(hz, body, .00051, .31)))
    r.lay(db, r.thud(at, hz*.7, hz*.35, .017))
    r.lay(db-5., r.haze(hz*.9, 6110.)*r.press(at+.0005, .0002, .009))


def sky(r, key):
    def wide(make, share=.5):
        return np.sqrt(share)*make()+np.sqrt(1.-share)*np.stack([make(), make()])
    gust = 1.+.14*r.sway(.1, .56)
    if key == 'CanopyRain':
        # Fine rain on the other side of a roof, occasional resonant drips.
        r.lay(0., wide(lambda: r.haze(214., 1680., -1.)*gust), .35)
        r.lay(-7., wide(lambda: r.grit(1701, gust, 964., .71, .0031), .31), .1)
        r.lay(-11., wide(lambda: r.grit(300, gust, 335., .29, .009), .38), .13)
        r.lay(-15., wide(lambda: r.haze(1300., 6600., -2.)), .35)
    elif key == 'Blizzard':
        r.lay(0., wide(lambda: r.haze(99., 742., -2.)*gust), .41)
        r.lay(-8., wide(lambda: r.haze(2450., 9810.)*(gust+.09*r.sway(.1, .91))), .31)
        r.lay(-5., wide(lambda: r.haze(490., 530., soft=.09)*ease(gust-.4)*gust), .41)
        r.lay(-12., wide(lambda: r.grit(4211, gust, 6371., .38, .00057)), .18)
    elif key == 'SandWind':
        r.lay(0., wide(lambda: r.haze(120., 810., 1.1)*gust), .34)
        r.lay(-3., wide(lambda: r.haze(630., 6510., -2.)*gust**2), .23)
        r.lay(-3., wide(lambda: r.grit(13240, gust**3, 3300., .54, .00041), .21), .19)
        r.lay(-7., wide(lambda: r.grit(1232, gust, 730., .61, .0011)), .18)
    elif key == 'Eaves':
        # Under shelter on a dry day. Keep it below the floor of distant
        # footsteps. No intermittent knocks that could imply a player.
        r.lay(0., wide(lambda: r.haze(90., 304., -1.)*gust, .7), .4)
        r.lay(-4., wide(lambda: r.haze(389., 541.)*gust), .4)
        r.lay(-9., wide(lambda: r.haze(930., 2120.)*(.9+.16*r.sway(.13, 1.7))), .31)
    else:
        # A handful of independent, phase-closed insects filtered by canopy.
        r.lay(0., wide(lambda: r.haze(141., 1390., -2.)*gust), .35)
        r.lay(-7., wide(lambda: r.haze(2210., 4200., -1.)*gust), .35)
        def insect():
            n = r.rng
            base = round(n.uniform(2920., 4320.)*r.seconds)
            cycle = D*r.t/r.seconds
            rasp = np.sin(cycle*base+.35*r.sway(9., 32.))
            chirp = (.5+.5*np.sin(cycle*round(n.uniform(12., 28.)*r.seconds)))**3
            phrase = ease(.31+.59*r.sway(.41, 1.4))
            return rasp*chirp*phrase
        r.lay(-11., wide(lambda: insect()+insect(), .32), .2)


def thunder(r):
    u = r.rng.uniform
    # Different points along the same lightning channel reach us in order.
    # Preserve a distinct leading crack even on speakers with no sub-bass.
    for at,hz,decay,db in [(.005,2140.,.057,-6.), (.013,650.,.089,-5.), (.025,173.,.13,0.)]:
        r.lay(db, r.haze(hz*.29,hz*2.8,-1.8)*r.press(at,.004,decay),.082)
    r.lay(0., r.thud(.008,176.,62.,.169),.082)
    for i in range(14):
        at = .051+u(0.,4.6)**1.14
        hz = u(190.,390.)/(1.+.27*at)
        r.lay(-3.-at*2.8, r.haze(45.,hz,-1.3)*r.press(at,.023+at*.031,.36+at*.048), .23)
    r.lay(-4., r.haze(57.,243.,-1.)*r.press(.11,.24,1.51)*(1.+.17*r.sway(.54,7.)), .31)


def railway(r, horn=False):
    if horn:
        # A two-note figure on three pipes. Gentle pitch wander from the air
        # reservoir, no clipping on the second downbeat.
        valve = r.hump(.22,.118,.296)+r.hump(.84,.103,.59)
        for i,hz in enumerate((251., 313., 377.)):
            phase = D*np.cumsum(hz*(.987+.014*valve)+r.sway(.81,4.)*.64)/RATE
            horn = np.sin(phase)+.27*np.sin(phase*2.)+.14*np.sin(phase*3.)
            r.lay(-1.7*i,horn*valve)
        r.lay(-15.,r.haze(760.,5110.)*valve)
        return
    r.lay(0.,r.haze(54.,326.)*(1.+.12*r.sway(.6,1.6)), .28)
    r.lay(-5.,r.haze(491.,2210.,-1.5)*(1.+.17*r.sway(1.,8.)), .21)
    for j in range(5):
        for d in (0., .14):
            at = .67*j+d
            knock(r,at,-4. if d else -1.,r.rng.uniform(251.,336.))
            r.lay(-9.,r.haze(770.,3600.)*r.press(at,.002,.061))
    r.lay(-12., r.haze(720.,841.,soft=.07)*ease(.46+.4*r.sway(.44,1.58)),.28)


def zipline(r, key):
    if key == 'ZipRun':
        revolutions = round(61.*r.seconds)
        phase = D*revolutions*r.t/r.seconds+.17*r.sway(1.,2.1)
        r.lay(0.,r.haze(266.,1441.)*(.81+.21*np.sin(phase)),.16)
        r.lay(-7.,r.haze(661.,741.,soft=.09),.19)
        r.lay(-11.,r.haze(1810.,7710.),.23)
        r.lay(-8.,np.sin(phase*3.)+.24*np.sin(phase*6.),.2)
        return
    start = key == 'ZipStart'
    a,b = (311.,1280.) if start else (1270.,420.)
    r.lay(-1.,r.wash(r.hump(.12,.076,.14),glide(r.t,(0.,a),(.29,b)),.56,.78))
    for at,hz in [(.004,1036.),(.044,623.),(.07,376.)]:
        knock(r,at if start else at+.14,0.,hz)
    r.lay(-4.,r.thud(.032 if start else .171,221.,76.,.066))


def pad(r):
    knock(r,.003,-5.,337.)
    r.lay(0.,r.thud(.013,264.,62.,.107))
    r.lay(-3.,r.wash(r.hump(.121,.076,.159),glide(r.t,(0.,135.),(.23,1640.)),.68,1.4))
    for i,n in enumerate((50,57,64)):
        r.lay(-7.-1.6*i,r.drop(.046+.043*i,bell(n,.52,.15)))


def chute(r):
    # The line pulls the canopy tight, two short flaps follow the air moving in.
    r.lay(-1., r.thud(.076, 318., 59., .115))
    for at,db in [(.038,-1.),(.13,-4.),(.39,-7.),(.62,-10.)]:
        r.lay(db,r.haze(160.,1550.)*r.press(at,.009,.139))
        r.lay(db-4.,r.haze(1710.,10300.)*r.press(at+.022,.001,.023))
    r.lay(-9.,r.creak(.07,.19,70.,135.,((617.,1.,.003),(1490.,.42,.001))))


def repair(r, key):
    if key == 'Service':
        for at,n in [(0.,69),(.071,76),(.14,78)]:
            r.lay(-1.,r.drop(at,bell(n,.53,.159)))
        return
    # Pneumatic ratchet with train of individual teeth, then valve bleed.
    for i in range(1 if key=='Tool' else 3):
        at = .006+.23*i
        wt = np.linspace(0.,1.,11)
        knock(r,at,-3.,329.+i*52.)
        r.lay(-3.,r.chips((at+wt**1.51*.094)*RATE,1.-wt*.31,1230.+561.*wt,.0029))
        r.lay(-6.,r.haze(652.,6780.)*r.press(at+.016,.012,.073))
    if key=='Repair':
        r.lay(-6.,r.haze(1270.,7960.)*r.press(.622,.025,.146))
        knock(r,.63,-6.,630.)


def barrel(r):
    r.lay(0., r.thud(.003,245.,47.,.193),.063)
    r.lay(-1., r.haze(80.,1310.)*r.press(.006,.001,.135),.061)
    r.lay(-4., r.haze(1160.,8100.)*r.press(.009,.0011,.056),.061)
    r.lay(-6., r.haze(81.,361.)*r.press(.067,.088,.41),.18)
    r.lay(-11., r.grit(518,r.press(.041,.065,.233),2192.,.69,.0014),.065)
    for at in (.087,.171,.363,.492,.637):
        knock(r,at,-12.-at*13.,r.rng.uniform(530.,1340.))


def door(r, opened):
    if opened:
        knock(r,.006,-6.,913.)
        knock(r,.056,-1.,245.,WOOD)
        r.lay(-11., r.creak(.071,.35,141.,61.,((590.,1.,.005),(1830.,.56,.002))))
        r.lay(-5.,r.haze(171.,1240.)*r.hump(.172,.063,.132))
        knock(r,.38,-10.,191.,WOOD)
    else:
        r.lay(-4., r.haze(95.,720.)*r.hump(.091,.069,.123))
        knock(r,.112,0.,184.,WOOD)
        knock(r,.157,-4.,471.)
        r.lay(-3.,r.thud(.113,116.,68.,.074))


def birds(r):
    # Stagger wing rates. Keep the flutter soft enough that it never reads
    # as the regular report of a distant gun. Short calls mark takeoff.
    u = r.rng.uniform
    for n in range(3):
        at = (.048, .115, .253)[n]
        rate = (.159, .117, .189)[n]
        for i in range(6):
            level = -8.-1.2*i-.96*n
            r.lay(level, r.haze(310., 1250.)*r.hump(at,.023,.032))
            r.lay(level+2., r.haze(1700., 7880.)*r.hump(at+.021,.018,.036))
            at += rate*u(.83,1.18)
    for at, hz, length, db in [(.071,1740.,.12,-1.),(.192,2480.,.057,0.),
                               (.225,1340.,.161,-3.),(.512,1930.,.088,-4.),
                               (.618,2670.,.084,-4.),(.83,1590.,.138,-7.)]:
        t = np.clip((r.t-at)/length,0.,1.)
        sweep = glide(t,(0.,u(.64,.94)),(.27,u(.84,1.15)),(.54,1.13),(.81,u(.75,1.21)),(1.,u(.62,1.09)))
        phase = D*np.cumsum(hz*(sweep+.024*r.sway(28.,72.)))/RATE
        arc = np.sin(np.pi*t)**1.24
        voice = np.sin(phase)+.33*np.sin(2.*phase+.74)+.11*np.sin(3.*phase)
        r.lay(db-2.4, voice*arc*(.84+.16*np.cos(D*t*2.4)))
        r.lay(db-13.,r.haze(hz*.6,hz*1.5)*arc)
    r.lay(-10., r.haze(1100.,5400.,-1.2)*r.press(.013,.105,.30))


def parcel(r):
    r.lay(0., r.thud(.006,134.,63.,.139))
    r.lay(-2., r.haze(63.,740.)*r.press(.004,.0007,.066))
    r.lay(-7., r.grit(360,r.press(.016,.011,.092),940.,.72,.001))
    for at,hz in [(.008,260.),(.06,861.),(.148,316.),(.23,476.)]:
        knock(r,at,-6.-at*21.,hz)


def skies(Take):
    for key in ('CanopyRain','Blizzard','SandWind','Eaves','Nightfall'):
        yield Take(key, 15.6 if key=='Nightfall' else 8.76, partial(sky,key=key), -22., wide=True,loop=True)
    for i in range(2):
        yield Take('Thunder'+str(i), 6.47, thunder, -13.)
    yield Take('RailRoll', 3.35, railway, -17.8, loop=True)
    yield Take('RailHorn', 2.31, partial(railway,horn=True), -14.)
    for key in ('ZipStart','ZipStop','ZipRun'):
        yield Take(key, 2.2 if key=='ZipRun' else .478, partial(zipline,key=key), -19. if key=='ZipRun' else -14., loop=key=='ZipRun')
    yield Take('LaunchPad', .95, pad, -12.9)
    yield Take('Chute', 1.21, chute, -14.)
    for key in ('Repair','Service','Tool'):
        yield Take(key, 1.23 if key=='Repair' else .71, partial(repair,key=key), -15.6)
    yield Take('Barrel', 1.86, barrel, -11.1)
    for opened in (True,False):
        yield Take('DoorOpen' if opened else 'DoorClose', .69, partial(door,opened=opened), -14.)
    yield Take('Birds', 1.41, birds, -16.8)
    yield Take('DropLand', 1.08, parcel, -12.8)
