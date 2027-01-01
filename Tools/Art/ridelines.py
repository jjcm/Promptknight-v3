"""Authoring checks for the zipline stops in mountain_lines.json.

Each record gives the lower mast, the landward end of the landing,
and the length of the cantilever out over the lip. All inputs in metres. At runtime the anchors stand on the physical ground including
any soft snow, just like a railway stop's lower cable anchor.
"""
from functools import cache
from pathlib import Path
import json

import numpy as np


def lines():
    result = json.loads(Path(__file__).with_name("mountain_lines.json").read_text())
    assert len({name for name, _, _, _ in result}) == len(result)
    assert all(name.isalnum() for name, _, _, _ in result)
    return result


@cache
def banks():
    """Refined snow cells retain their baked bisection order."""
    raw = (Path(__file__).resolve().parents[2]/'Content/Archipelago/LanternDrifts.pni').read_bytes()
    cells = np.frombuffer(raw, dtype=[('key', '<u4'), ('bank', 'u1', (9,9,2))], offset=16)
    assert raw[:4] == b'PND1' and len(cells) == int.from_bytes(raw[8:12], 'little')
    refined = np.zeros((1024,1024),dtype=bool)
    refined.ravel()[cells['key']] = True
    return refined


def alternate(nw, ne, sw, se, refined):
    """Same centimetre tests as NightReach::AcrossGrade."""
    span = np.abs(np.rint(nw*100)-np.rint(se*100))
    other = np.abs(np.rint(ne*100)-np.rint(sw*100))
    return (span>375) & (span>other+50) & ~refined


def grades(z):
    """True midpoint and steeper triangle on either side of each split."""
    nw,ne,sw,se = z[:-1,:-1],z[:-1,1:],z[1:,:-1],z[1:,1:]
    flipped = alternate(nw,ne,sw,se,banks())
    original = np.maximum(np.hypot(ne-nw,se-ne),np.hypot(sw-nw,se-sw))
    across = np.maximum(np.hypot(ne-nw,sw-nw),np.hypot(ne-se,sw-se))
    return .5*np.where(flipped,ne+sw,nw+se),np.where(flipped,across,original)/3.75


def sample(axes, bed, x, y):
    """Match the diagonal in NightReach::Height."""
    f = (np.asarray(x) - axes[0]) / (axes[1] - axes[0])
    g = (np.asarray(y) - axes[0]) / (axes[1] - axes[0])
    i, j = f.astype(int), g.astype(int)
    u, v = f-i, g-j
    nw,ne,sw,se = bed[j,i],bed[j,i+1],bed[j+1,i],bed[j+1,i+1]
    flipped = alternate(nw,ne,sw,se,banks()[j,i])
    u = np.where(flipped,1.-u,u)
    a = np.where(flipped,ne,nw)
    b = np.where(flipped,np.where(u>v,nw,se),np.where(u>v,ne,sw))
    c = np.where(flipped,sw,se)
    return a + abs(u-v)*(b-a) + np.minimum(u,v)*(c-a)


def settle(axes, height, free, base):
    """Seat the masts on the island. Level a small area to step off or turn."""
    for name, low, high, _ in lines():
        for x, y in low, high:
            z = sample(axes, height, x, y)
            i, j = np.searchsorted(axes, [x,y])
            area = np.s_[j-2:j+2, i-2:i+2]
            dx, dy = np.meshgrid(axes[i-2:i+2]-x, axes[j-2:j+2]-y)
            d = np.hypot(dx,dy)
            assert free[j,i] > 3., name
            pad = height[area]
            weight = np.clip((4.9-d)/2., 0., 1.)
            # On an approach over untouched ground a low mast must never
            # dig a new hole. Existing ravines can still seat a post.
            floor = np.minimum(pad, base[area])
            pad += weight*np.clip(z-pad, -1.15, 1.15)*(free[area]>2.)
            np.maximum(floor, pad, out=pad)


def verify(axes, height, out):
    """Sweep five lanes along the ride before the world is populated.

    The final test in NightBotChecks follows the same routes in both directions
    with the game capsule and all the placed objects, including trees.
    """
    routes = []
    for name, low, high, deck in lines():
        a, b = np.array(low), np.array(high)
        assert 2.4 <= deck <= 8., name
        outboard = (a-b) / np.linalg.norm(a-b)
        hub = b+outboard*deck
        n = np.linalg.norm(hub-a)
        upper = sample(axes,height,*b)+.21
        # Check both walking off the planks and approaching from the shelf.
        walk = b[:,None]+outboard[:,None]*np.linspace(-.7,deck,70)
        ground = sample(axes,height,*walk)
        assert np.max(ground)-upper<.09 and upper-ground[0]<.38, name
        dz = upper-sample(axes,height,*a)
        assert 18.<n<130. and 10.<dz<2.2*n, (name,n,dz)
        t = np.linspace(0.,1.,int(n*6.)+1)
        dist = n*(1.-t)
        # At the wheel 1.65m in front of the stop the cable turns horizontal.
        run = np.minimum(1., n*t/(n-1.65))
        z = upper-dz*(1.-run)+.48-4.*run*(1.-run)*min(.31,.006*n)
        x, y = a[:,None] + (hub-a)[:,None]*t
        for dx,dy in [(0,0),(-.41,0),(.41,0),(0,-.41),(0,.41)]:
            ground = sample(axes,height,x+dx,y+dy)
            ground[dist<=1.42] = upper
            gap = z-ground
            assert gap.min()>.12, (name, gap.min(), t[gap.argmin()])
        routes.append(f'{{{a[0]*100},{a[1]*100},{b[0]*100},{b[1]*100},{round(deck*100)}}}, // {name}\n')
    out.write_text('// Tools/Art/mountain_lines.json, anchors and deck length in cm.\n'+''.join(routes))

def caches(axes, height, regions, main, available):
    """Offer alcoves within walking distance of a lift on each upper shelf.

    The high bit is unnecessary. 0/1 are the two original kinds of trail
    socket. 2+i groups alternatives on the same high ground. Only one can
    be chosen per group, then it gets the normal independent chest roll.
    """
    step = axes[1]-axes[0]
    iy,ix = np.nonzero(available & (regions>0) & (regions!=main))
    x, y = axes[ix]+step*2/3, axes[iy]+step/3
    face = regions[iy,ix]
    z = sample(axes,height,x,y)
    routes = lines()
    # Leave both terminals and the approach to other lifts on the same
    # bench clear, including the E prompt at each boarding area.
    clear = np.ones(x.shape,dtype=bool)
    for _,low,high,deck in routes:
        for pt,limit in ((low,6.),(high,deck+5.)):
            clear &= np.hypot(x-pt[0],y-pt[1])>limit

    weight = np.zeros_like(z)
    angle = np.zeros(x.shape,dtype=int)
    for n in range(16):
        d = n*np.pi/8.
        def ahead(run):
            return sample(axes,height,x+run*np.cos(d),y+run*np.sin(d))
        slope = np.maximum.reduce([np.abs(ahead(r)-z)/r for r in (1.,3.,5.,7.5)])
        favour = 1. + .09*np.clip(ahead(-9.)-z,0.,12.) - 3.*slope
        better = (slope<.18) & (favour>weight)
        angle[better] = n
        weight = np.maximum(weight,np.where(better,favour,0.))

    for i,(_,_,landing,_) in enumerate(routes):
        a,b = ((np.array(landing)-axes[0])/step).astype(int)
        shelf = regions[b,a]
        if shelf==0 or shelf==main:
            continue
        dist = np.hypot(x-landing[0],y-landing[1])
        ids = np.where(clear & (face==shelf) & (weight>0.) & (dist<38.))[0]
        # One cluster of alternates by the back wall, within sight of the ramp.
        order = np.argsort(np.abs(dist[ids]-15.)*.032-weight[ids],kind='stable')
        for j in ids[order[:16]]:
            yield int(iy[j])*len(axes)+int(ix[j]),int(angle[j]),2+i
