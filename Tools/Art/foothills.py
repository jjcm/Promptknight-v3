"""Paint weathered ground at the feet of the island's sixteen natural landmarks.

Outcrops.csv is baked by Unreal with -NightCheck -NightLandscape -NightFoundations.
Rows describe ground-level oriented box sections in plot metres. Keep a copy
here so a fresh island can be painted before its first build. A geometry
change can be checked against that copy before promotion.
"""
from pathlib import Path
import math
import numpy as np
import cv2

# Deep contact, mineral wash and the plants or powder at the receding edge.
PIGMENTS=(
    ('394145','938773','aec441'), # mica, chalk and meadow moss
    ('576589','9dbbda','e7faf9'), # blue shade, wind crust
    ('233438','626a41','96bf45'), # leaf mould
    ('583a47','a86d56','ee9134'), # warm split granite, fallen leaves
    ('88463b','d69868','f4dcac'), # sand and red earth
    ('674438','b9875b','d5c34c'), # fossils in dry prairie grass
    ('36527b','67abb7','c9f8ff'), # ice near the opal shoals
    ('302f4e','635076','cc76a3'), # wet stone and drifting petals
)

def smooth(a,b,x):
    v=np.clip((x-a)/(b-a),0.,1.)
    return v*v*(3.-2.*v)


def ground(im,lots,path,half):
    """Do not alter the road, trees, grass layout or RNG stream."""
    source=Path(__file__).with_name('Outcrops.csv')
    rocks=np.loadtxt(source,delimiter=',',skiprows=1,ndmin=2)
    scale=len(im)/(2*half)
    done=set()
    for lot in lots:
        k=lot['kind']
        if not 50<=k<=57:continue
        v=lot['edition']
        bodies=rocks[(rocks[:,0]==k)&(rocks[:,1]==v)]
        assert len(bodies) and (k,v) not in done,(k,v)
        done.add((k,v))
        cx=(lot['x']+half)*scale
        cy=(lot['y']+half)*scale
        ang=lot['yaw']
        rot=np.array([[math.cos(ang),math.sin(ang)],[-math.sin(ang),math.cos(ang)]])
        # Oversample before the distance transform. A metre-wide foot
        # disappears entirely on the final map at some rotations.
        pad=math.ceil((lot['radius']+19)*scale)
        hi=5
        n=pad*2
        x,y=round(cx)-pad,round(cy)-pad
        a=np.zeros((n*hi,n*hi),np.uint8)
        t=np.zeros_like(a)
        for b in bodies:
            corners=(b[4:].reshape(4,2)@rot)*scale+(cx-x,cy-y)
            p=np.rint(corners*hi-.5).astype(np.int32)
            cv2.fillConvexPoly(a,p,1)
            if b[3]>4.:cv2.fillConvexPoly(t,p,1)
        if a[0].any() or a[-1].any() or a[:,0].any() or a[:,-1].any():raise ValueError((k,v,'plot'))
        land=im[y:y+n,x:x+n]
        assert land.shape[:2]==(n,n)
        seed=np.random.default_rng(20551+71*k+37*v)
        def grain(count):
            band=seed.normal(size=(count,count)).astype(np.float32)
            return cv2.resize(band,(n,n),interpolation=cv2.INTER_CUBIC)
        def outside(mask):
            d=cv2.distanceTransform(1-mask,cv2.DIST_L2,cv2.DIST_MASK_PRECISE)/(scale*hi)
            return cv2.resize(d,(n,n),interpolation=cv2.INTER_AREA)
        dist=outside(a)
        broad=grain(round(n/9))
        patch=grain(round(n/3))
        small=grain(n)
        # Narrow, dark bearing edge. Below tall faces the material washes
        # farther down the hill, with a broken grassy or snowy leading lip.
        d=np.maximum(0.,dist+.32*patch+.18*small)
        side=np.clip(.85+.17*broad+.11*patch,.32,1.48)
        crumble=np.minimum(d,.64*outside(t)) if t.any() else d
        shadow=smooth(2.4,0.,d)
        silt=smooth(6.4*side,.2,crumble)
        margin=smooth(10.*side,3.,crumble)*smooth(2.,5.,dist)
        ink=np.array([list(bytes.fromhex(c)) for c in PIGMENTS[k-50]],dtype='f')/255
        protect=1.-.8*path[y:y+n,x:x+n]
        for target,strength in ((ink[2],.52*margin*smooth(-.45,.92,patch+.6*small)),
                                (ink[1],silt*np.clip(.77+.09*small,.25,.93)),
                                (ink[0],.69*shadow)):
            land+=(target-land)*(strength*protect)[...,None]
    assert done=={(k,v) for k in range(50,58) for v in (0,1)}
