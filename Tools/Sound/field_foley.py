"""Physical transients. The five firearm families share timing with the weapons'
existing, animated magazine, catch and slide. No sample is cut from a player or a song.
"""
from functools import partial

import numpy as np
from scipy.signal import fftconvolve

from accents import curve, ease, glide, struck
from timbre import D, RATE, bell, gate, noise, timeline, tone


def pass_by(r, sonic):
    # A supersonic projectile makes a narrow pressure jump. The slower one
    # hisses. Their turbulent wakes both fall in pitch across the pass.
    t, u = r.t, r.rng.uniform
    fall = u(.008, .014)
    pressure = np.maximum(t-.005, 0.)/u(.00064, .0016)
    cone = np.where((pressure > 0) & (pressure < 1), 1.-2.*pressure, 0.)
    delay = u(.015, .028)
    x = t-delay
    doppler = .94-.55*x/np.sqrt(x*x+fall**2)
    profile = r.hump(delay, .016, .044)*(1.+.07*r.sway(60., 210.))
    r.lay(-1. if sonic else 0., r.wash(profile, u(770., 1490.)*doppler, .52, .86))
    r.lay(-9., np.sin(D*np.cumsum(doppler)*u(830., 1510.)/RATE)*profile)
    r.lay(-5., r.haze(3100., 10100.)*r.press(.012, .0015, .018))
    if sonic:
        r.lay(1., r.tint(cone, lambda f: 1./(1+(f/11000.)**4)))
        r.lay(-1., r.haze(110., 4100.)*r.press(.006, .00045, .0071))
        r.lay(-9., r.haze(630., 8100.)*r.press(u(.019, .027), .001, .021))
    else:
        r.lay(-4., r.wash(profile**2, 275.*doppler, .55, .50))
    r.lay(-12., r.haze(530., 1800.)*r.press(.038, .019, .016+2.*fall))


def casing(r, floor):
    # Striking the open mouth of a case excites two close transverse modes.
    # Ring time collapses on soft ground. A hull is mostly plastic.
    u = r.rng.uniform
    wooden, wet = floor == 'Timber', floor == 'Wet'
    soft, hull = floor == 'Earth', floor == 'Hull'
    t = r.t
    if wet:
        for n in range(14):
            at, base = u(.006, .14)**1.31, u(370, 1950)
            y = tone(r.since(at), base, 1.77*base, .008)*r.press(at, .0009, u(.003, .016))
            r.lay(-8.-44*at, y)
        r.lay(-7., r.haze(2400., 8500.)*r.press(.005, .001, .05))
    if soft or wet:
        r.lay(-3., r.grit(94, r.press(.004, .005, .041), 1635., .63, .00074))
        r.lay(-1., r.haze(190., 1170.)*r.press(.006, .0008, .017))
    base = u(1960., 2940.)*(.56 if hull else 1.)
    damp = .009 if soft or wet else .018 if hull else .035 if wooden else .052
    spacing = u(.069, .122)
    taps = np.array([.003, .003+spacing, .003+1.57*spacing, .003+1.92*spacing, .003+2.07*spacing])
    for n, at in enumerate(taps[:1 if soft or wet else 5]):
        level = -6.*n - (11. if soft or wet else 0.)
        modes = [(1., 1., damp), (1.031, .43, damp), (1.61, .38, damp*.83), (2.67, .44, damp*.45)]
        ring = struck(base*u(.95, 1.07), modes, .00015, .29)
        r.lay(level, r.drop(at, ring))
        r.lay(level-2., r.haze(2310., 11900.)*r.press(at, .0003, .003))
        hz = 353. if wooden else (238. if hull else 765.)
        r.lay(level, r.thud(at, hz*1.07, hz, .012 if wooden else .006))
    if not soft and not wet:
        roll = r.hump(.034+spacing, .05, .113)
        r.lay(-20., r.haze(1120., 5900.)*roll*(.55+.43*np.sin(D*51.*t)))


def mechanism(r, kind, action):
    # Mass, rail length and release timing follow the five firearm families.
    frame = [425., 315., 254., 185., 214.][kind]
    travel = [.063, .046, .104, .118, .148][kind]
    u = r.rng.uniform

    def catch(at, db, pitch):
        # A little housing resonance behind a short metal-on-metal strike.
        center = frame*pitch*u(.94,1.06)
        r.lay(db-7., r.thud(at, center*1.15, center*.64, .014))
        r.lay(db-7., r.haze(center*1.5, center*4.1)*r.press(at, .0007, .011))
        r.lay(db-5., r.haze(2230., 12100.)*r.press(at+.0009, .00022, .004))
        r.lay(db-3., r.drop(at, struck(center*2.65, (
            (1., 1., .012), (2.65, .71, .022), (3.72, .43, .008), (4.43, .29, .009)), .00031, .13)))
        r.lay(db-9., r.haze(1270., 3570.)*r.press(at+.006, .0025, .029))

    def drag(at, seconds, db, reverse=False):
        f = frame*4.
        a, b = (f, f*.35) if reverse else (f*.39, f)
        friction = r.hump(at+.46*seconds, .33*seconds, .41*seconds)
        friction *= 1.+.27*r.sway(12., 56.)
        r.lay(db-6., r.wash(friction, glide(r.t, (at, a), (at+seconds, b)), .64, 1.08))
        r.lay(db-7., r.creak(at, seconds, 394., 146., ((f, 1., .0019), (f*1.8, .61, .0018))))
        r.lay(db-5., r.grit(216, friction, 4180., .56, .00041))
        r.lay(db-6., r.haze(2200., 8700.)*friction)

    glove = r.hump(.061, .047, .074)
    r.lay(-13., r.haze(212., 1180.)*glove*(1.+.4*r.sway(23., 96.)))
    if action == 'Pull':
        catch(.003, -2., 1.64)
        catch(.027, -1., .81)
        drag(.026, .047+travel, -3., True)
        catch(.071+travel, -5., .73)
        catch(.1+travel, -8., 1.83)
    elif action == 'Seat':
        drag(.001, .049, -3.)
        catch(.043, 0., .73)
        catch(.051, -3., 1.55)
        r.lay(-6., r.thud(.042, frame*.84, frame*.41, .019))
        catch(.104+travel*.16, -8., 1.38)
        catch(.148+travel*.24, -12., 1.78)
        for i in range(2 if kind >= 3 else 5):
            catch(.053+u(.003,.021)+.011*i, -8.-2.*i, u(.86,1.98))
    else:
        catch(.003, -3., .86)
        drag(.007, travel, -2.)
        r.lay(-5., r.creak(.009, travel, 81., 229., ((2730.,.82,.0016),(3710.,.55,.0011))))
        catch(.009+travel, 0., 1.34)
        if kind == 3:  # pump
            drag(.035+travel, .092, -2., True)
            catch(.132+travel, -1., .88)
        elif kind == 4:  # bolt
            catch(.047+travel, -2., .79)
            drag(.061+travel, .091, -2., True)
            catch(.152+travel, 0., .71)
            catch(.182+travel, -3., 1.66)
        else:
            drag(.013+travel, .073, -5., True)
            catch(.089+travel, 0., .91)
            catch(.114+travel, -8., 1.6)
    # Subtle resonance of the housing as the mechanism stops.
    impulse = r.haze(410., 4600.)*r.press(.012, .006, .025)
    r.lay(-17., fftconvolve(r.mix, impulse)[:r.size])


def response(r, kind, enclosed):
    # Diffuse return only. The outdoor recording contains the actual attack.
    # The first 8 ms are left free, including on small enclosed floors.
    u = r.rng.uniform
    hit = timeline(.15)
    weight = (182., 203., 148., 113., 91.)[kind]
    body = noise(hit, r.rng, 1.1*weight, 8.*weight)*gate(hit, .0005, .008+kind*.0011)
    body += .49*noise(hit, r.rng, 1130., 6430.)*gate(hit, .00019, .004)
    body += 1.58*np.sin(D*weight*hit)*gate(hit, .002, .031)
    if enclosed:
        common = r.haze(290., 5300.)*r.press(.020, .044, .054)
        for side in range(2):
            ir = common*.58 + r.haze(196., 3990.)*r.press(.022, .018, .062)*.76
            for at in [.010, .017, .024, .038, .069, .095]:
                ir[round((at+u(-.0016,.0016))*RATE)] += u(7., 19.)*np.exp(-at*19.)
            r.mix[side] = fftconvolve(ir, body)[:r.size]
    else:
        # The receiver positions this reflection on a nearby cliff or wall.
        ir = r.haze(135., 2760.)*r.press(.011, .023, .125)
        for at in [.008, .056, .19]:
            ir[round(at*RATE)] += 16.*np.exp(-at*6.)
        r.mix = fftconvolve(ir, body)[:r.size]


def guns(Take):
    for i in range(3):
        yield Take(f'Whip{i}', .28, partial(pass_by, sonic=False), -14.)
        yield Take(f'Crack{i}', .29, partial(pass_by, sonic=True), -13.1)
    for key in ('Stone', 'Timber', 'Earth', 'Wet', 'Hull'):
        for i in range(2):
            yield Take(f'Case{key}{i}', .65, partial(casing, floor=key), -17.4)
    for k in range(5):
        for action, seconds, level in [('Pull', .295, -14.3), ('Seat', .284, -12.6), ('Rack', .48, -13.2)]:
            yield Take(f'Ammo{action}{k}', seconds, partial(mechanism, kind=k, action=action), level)
        yield Take(f'Room{k}', .485, partial(response, kind=k, enclosed=True), -14., wide=True)
        yield Take(f'Return{k}', .965, partial(response, kind=k, enclosed=False), -14.5)


def blender(r):
    # 0–350 ms lid and switch. Start the motor softly and feather the first
    # second of the existing loss music. Escapement slows after the final pop.
    t = r.t
    pitch = glide(t, (0., 41.), (.31, 49.), (.403, 58.), (.69, 186.),
                  (.88, 203.), (1.04, 148.), (1.31, 229.), (1.47, 211.),
                  (1.61, 294.), (1.74, 83.), (2.13, 37.))
    phase = D*np.cumsum(pitch)/RATE
    amp = ease((t-.32)/.19)*ease((2.09-t)/.46)
    gain = curve(t, (.3, .16), (.73, .73), (1.06, .84), (1.62, .98), (1.67, .38), (2.18, .11))
    blade = sum(np.sin(n*phase)*c for n,c in [(1., 1.), (2., .76), (3., .36), (6., .11)])
    r.lay(-1., amp*gain*blade)
    r.lay(-6., amp*gain*r.haze(180., 3400.)*(.72+.36*np.cos(phase)))
    for side in range(2):
        swirl = .69+.29*np.sin(phase/14.+side*np.pi)
        r.mix[side] += amp*gain*swirl*r.haze(730., 7210.)*.35
    for at, f, level in [(.013, 264, -2.), (.082, 769, -4.), (.32, 515, -2.), (1.654, 990, -2.), (1.87, 324, -6.)]:
        r.lay(level, r.thud(at, f*1.4, f, .017))
        r.lay(level-4., r.haze(1160., 8100.)*r.press(at, .0009, .011))
    r.lay(-5., r.haze(730., 3360.)*r.hump(.29, .19, .05))
    r.lay(-3., r.grit(1830, r.hump(1.15, .35, .2)**2, 1120., .71, .00059))
    r.lay(-2., r.thud(1.65, 660., 98., .063))
    for i in range(9):
        at = 1.68+.045*i
        pops = tone(r.since(at), 180.+i*109., 615.+i*139., .009)*r.press(at, .001, .011)
        r.lay(-6.-.52*i, pops)
    for at,n in [(1.665,81),(1.76,88),(1.87,93)]:
        r.lay(-8., r.drop(at,bell(n,.52,.12)))


def strap(r):
    # A landing pulls on the buckle once, then twice on the rebound.
    u = r.rng.uniform
    r.lay(-3., r.creak(.002, .093, 80., 195., ((680.,1.,.001),(1230.,.5,.0015))))
    r.lay(-1., r.haze(310., 2600.)*r.hump(.067,.043,.088)*(1.+.19*r.sway(85.,305.)))
    for at,db in [(.043,0.),(.094,-3.),(.138,-8.)]:
        r.lay(db, r.drop(at,struck(u(1240.,1480.), ((1.,1.,.022),(2.17,.75,.011),(4.76,.36,.009)),.0003,.19)))


def interface(r,back):
    # A pair of quick, rounded notches and the same fifth as the menu theme.
    for at, n, db in [(.002, 76 if back else 69, 0.), (.049, 69 if back else 76, -3.)]:
        r.lay(db, r.drop(at, bell(n, .20, .041)))
        r.lay(db-3., r.thud(at, 214., 127., .024))
        r.lay(db-8., r.haze(2170., 7210.)*r.press(at, .00065, .0041))


def urgent(r):
    # A muffled double beat. The game varies its rate with a downed player's health.
    for at,hz,db in [(0.,79.,0.),(.169,105.,-2.6)]:
        r.lay(db, r.thud(at, 1.17*hz, hz, .048))
        r.lay(db-6., r.haze(84., 405.)*r.press(at, .011, .046))
        r.lay(db-12., r.thud(at+.005, 354., 226., .021))


def last_round(r):
    # One seekable cue. Start further in for shorter flights so the hit
    # and the shape burst stay together, even on a short shotgun finish.
    hit = 1.08
    t = r.t
    slide = np.minimum(t / hit, 1.)
    wake = ease(t/.058)*(.4+.6*slide)*ease((hit-t)/.023)
    drift = 1.-.67*np.sin(slide*3.46)
    r.lay(-9., r.wash(wake, 490.*drift, .50, .75))
    r.lay(-13., r.wash(wake, 2220.*drift, .27, .87))
    r.lay(-20., np.sin(D/RATE*np.cumsum(1130.*drift))*wake)
    r.lay(-10., r.haze(94., 960., -3.)*r.hump(hit-.115, .49, .07))
    r.lay(-9., r.haze(1610., 6700.)*r.hump(hit-.031, .052, .011))
    r.lay(0., r.thud(hit, 240., 59., .104))
    r.lay(-4., r.haze(91., 2300., -2.)*r.press(hit, .001, .093))
    r.lay(-3., r.haze(2350., 9200.)*r.press(hit+.005, .0005, .019))
    # Small ringing fragments decelerate into the victory chord.
    for i, pitch in enumerate((1174.66, 1760., 2349.32, 2936.65, 3520.)):
        at = hit+.01+i*i*.009
        r.lay(-13.-i, r.drop(at, struck(pitch, ((1.,1.,.13), (1.994,.3,.062)),.00085,.53)))
    r.lay(-7., r.haze(126., 790., -3.)*r.press(hit+.085, .025, .19))


def actions(Take):
    yield Take('LastRound', 1.99, last_round, -19.5)
    yield Take('BlenderSpin', 2.44, blender, -13.8, wide=True)
    yield Take('PanelIn', .27, partial(interface, back=False), -14.)
    yield Take('PanelOut', .27, partial(interface, back=True), -15.)
    yield Take('GearLand', .435, strap, -17.)
    yield Take('Heartbeat', .96, urgent, -21., loop=True)
