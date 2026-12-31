"""Motor layers, with a complete number of crank cycles in each seamless loop."""
from functools import partial

import numpy as np

from accents import ease, mode, struck
from timbre import D, RATE


# The original buggy has an uneven twin. Each of the other layouts has its
# own firing order, exhaust resonances and valve sounds. The two numbers in a
# profile key are seat count and variant. Frequencies are in Hz.
PROFILES = {
    '11': (58, (0., .318, .669), (118., 315., 669., 1320.), 24),  # triple
    '20': (44, (0., .25, .5, .75), (108., 244., 445., 816.), 19),
    '21': (38, (0., .126, .25, .372, .497, .625, .75, .879), (116., 265., 516., 1330.), 27),
    '40': (36, (0., .162, .328, .489, .664, .829), (81., 166., 373., 691.), 14),
    '41': (32, (0., .137, .248, .374, .504, .617, .752, .87), (68., 147., 297., 514.), 17),
}


def engine(r, key, high):
    cycles, order, pipe, teeth = PROFILES[key]
    cylinders = len(order)
    periods = cycles*(1+high)
    spin = periods*r.t/r.seconds
    spin += (.006 if high else .014)*np.sin(D*r.t/r.seconds)*np.sin(2.*D*r.t/r.seconds)
    # Manifold back pressure: one bank a little later and warmer than its twin.
    roar = np.zeros(r.size)
    chatter = np.zeros(r.size)
    induction = np.zeros(r.size)
    for side in (0, 1):
        exhaust = np.zeros(r.size)
        # The GT's cross-plane V8 fires twice on one bank, then twice on
        # the other, while the pickup has a more even, quieter rhythm.
        bank = (0, 3, 5, 6) if key == '21' else range(0, cylinders, 2)
        for i in (n for n in range(cylinders) if int(n not in bank) == side):
            phase = np.mod(spin-order[i], 1.)
            demand = (1.+.15*np.cos(i*2.24)-.13*side)*(1.+r.sway(1.4,5.8)*.051)
            leading = phase*cylinders*(64. if high else 37.)
            trailing = phase*cylinders*10.
            exhaust += demand*(leading*np.exp(-leading) - .44*trailing*np.exp(-trailing))
            chatter += r.haze(720., 3100.)*np.exp(-phase*cylinders*6.)*ease(phase/.004)
            induction += np.sin(np.pi*np.minimum(np.mod(phase+.47, 1.)*cylinders*1.6, 1.))**2
        def body(hz):
            return sum(gain*mode(hz, h*(1.+side*.047), resonance)
                       for h, gain, resonance in zip(pipe, (1.,1.16,.72,.26), (1.9,2.7,3.1,4.2)))
        roar += r.tint(exhaust, body)
    r.lay(0., roar, .2)
    r.lay(-10. if high else -17., chatter, .2)
    r.lay(-10. if high else -14., induction*r.haze(261., 1710.), .2)
    r.lay(-13. if high else -21., np.sin(D*spin*teeth+np.sin(D*spin)*.24), .21)
    r.lay(-17., np.sin(D*spin*cylinders+1.76), .21)
    # Present on phone speakers without losing the shape of the low exhaust.
    r.mix = np.tanh(r.mix/np.quantile(abs(r.mix), .993)*1.21)


def road(r):
    # A loaded tire on asphalt. Shoulder tread and narrow tread-block whine
    # rise above the hub rumble with speed, in contrast to the stone chatter
    # on the dirt layer. No identifiable pothole to give the loop away.
    load = 1.+.09*r.sway(.58, 2.1)+.06*r.sway(3., 12.)
    phase = D*round(56.*r.seconds)*r.t/r.seconds + .37*r.sway(.6, 1.8)
    r.lay(0., r.haze(164., 710.)*load, .35)
    r.lay(-3., r.haze(780., 2350.)*load*(1.+.13*np.sin(phase)), .35)
    r.lay(-6., r.haze(1950., 9900., -3.)*load, .35)
    r.lay(-7., r.haze(64., 201.)*(load+.16*np.sin(.5*phase)), .35)
    r.lay(-19., r.haze(825., 938., soft=.045)*load, .35)


def squeal(r):
    # A band of stick/slip modes in each tire, not a fixed whistling note.
    load = .87+.21*r.sway(.83, 3.65)
    r.lay(-1., r.haze(240., 2280.)*load, .16)
    for i,hz in enumerate((594., 775., 951., 1180.)):
        phase = D*round(hz*r.seconds)*r.t/r.seconds + r.sway(2., 28.)*.87
        pressure = .22+ease(.4+.31*r.sway(1., 6.))
        r.lay(-6.-.96*i, np.sin(phase)*pressure*load, .18)
    r.lay(-8., r.haze(2070., 7700., -1.)*load, .23)


def turbo(r):
    speed = r.sway(.51, 2.85)
    blades = D*r.t/r.seconds
    load = 1.+.07*speed+.04*r.sway(3.9,8.)
    for hz, db in [(167., -3.), (334., -11.), (875., -12.), (1668., -18.)]:
        r.lay(db, np.sin(round(hz*r.seconds)*blades+.38*speed)*load, .26)
    r.lay(0., r.haze(84., 366.)*load, .26)
    r.lay(-6., r.haze(396., 1411.)*load, .26)
    r.lay(-10., r.haze(1651., 7821., -2.)*load, .26)


def release(r):
    t = r.t
    flutter = .64+.35*np.sin(D*(39.*t-23.*t*t))
    r.lay(0., r.haze(1280., 8920.)*r.press(.01, .018, .105)*flutter)
    r.lay(-3., r.haze(390., 1620.)*r.press(.008, .007, .064))
    r.lay(-6., r.thud(.01, 262., 122., .058))
    whine = np.sin(D*(1327.*t-991.*t*t))
    r.lay(-11., whine*r.press(.018, .024, .126))


def shift(r):
    for at,db,hz in [(.004,-1.,103.),(.044,-4.,141.),(.071,-6.,178.)]:
        r.lay(db, r.thud(at, hz*1.91, hz, .019))
        r.lay(db-3., r.drop(at, struck(hz*4.17, ((1.,1.,.009),(2.19,.43,.017),(3.71,.15,.022)),.0007,.164)))
    r.lay(-4., r.haze(365., 2750., -2.)*r.press(.008,.0015,.067))


def knock(r):
    # Engine bay hardware bouncing against a damaged panel.
    for i in range(4):
        at = .004+.044*i+r.rng.uniform(0., .024)
        r.lay(-3.*i, r.haze(291., 1650.)*r.press(at,.001,.019))
        r.lay(-4.-2.*i, r.thud(at, 239., 128., .019))
        r.lay(-3.-1.8*i, r.drop(at,struck(r.rng.uniform(144., 196.),
                                   ((1.,1.,.03),(2.33,.7,.051),(5.12,.45,.029)),.0008,.295)))
    r.lay(-9., r.haze(1760., 5210.)*r.press(.018, .024, .145))


def twin_horn(r):
    # Two brass snails at a slightly wide major third. The shared pressure
    # drift and beating between overtones cycle without retriggering the reed.
    theta = D*r.t/r.seconds
    for index, hz in enumerate((390., 491.)):
        phase = hz*r.seconds*theta + .12*np.sin(theta*6) + .044*np.sin(theta*(13+index))
        phase += .016*np.sin(theta*47+index)
        buzz = np.zeros_like(phase)
        for j, partial in enumerate((.68, 1., .46, .51, .28, .155, .18, .094, .064, .048, .031), 1):
            buzz += partial*np.sin(j*phase + .17*j*j + index*.48)
        flared = np.tanh(buzz*.79)
        r.lay(-1.5*index, flared*(1+.045*np.sin(theta*(19+index))))
    r.lay(-24., r.haze(1100., 4100., -2.))


def motors(Take):
    for key in PROFILES:
        for high, rev in enumerate(('Idle', 'Drive')):
            yield Take(f'Motor{key}{rev}', 2.5, partial(engine, key=key, high=high), -18., loop=True)
    yield Take('CarHorn', 2., twin_horn, -17., loop=True)
    yield Take('RoadRush', 4., road, -21., loop=True)
    yield Take('TyreSkid', 2.47, squeal, -21., loop=True)
    yield Take('BoostWind', 3.66, turbo, -20., loop=True)
    yield Take('BoostVent', .53, release, -15.)
    yield Take('GearShift', .25, shift, -16.)
    yield Take('MotorKnock', .66, knock, -15.4)
