"""Paint the bark, the leaf masses and the single leaves of every island tree.

  python3 Tools/Art/leafwork.py                  paint whatever is missing or stale
  python3 Tools/Art/leafwork.py Bark_Cherry      repaint one or more maps by name
  python3 Tools/Art/leafwork.py --sheet          light them all on Saved/Grove.png

Nothing is scanned or sampled. Every map is drawn from numbers and a seed taken
from its own name, so this file always paints the same forest. It needs numpy
and nothing else. bash Tools/ue.sh grove runs it before importing the result.

Maps go to Saved/Grove as linear RGBA:
  R G  slope along u and v. A half is level, and the ends are 2 cm to the cm
  B    pigment. A half leaves the tree the colour it was modelled in
  A    openness. Three quarters is ordinary, zero is the bottom of a crack

Bark climbs from the root at the top of the picture to the tip at the bottom.
A single leaf hangs from its heel at the top.
"""
import argparse
import hashlib
import math
import os
import struct
import zlib
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

ROOT=Path(__file__).resolve().parents[2]
OUT=ROOT/'Saved'/'Grove'
TAU=2*math.pi
N=1024
# One repeat in centimetres. NightWildwood.cpp lays the maps out at these sizes.
BARK,LEAF=90.,170.

MAPS={}
def paints(name):
    def keep(f):
        MAPS[name]=f
        return f
    return keep


# ---- Fields. Everything repeats at the edges of the map.

def grid(n=N):
    """The middle of every pixel. x runs across the map and y down it, 0 to 1."""
    k=(np.arange(n,dtype=np.float32)+.5)/n
    return np.meshgrid(k,k)

def mix(a,b,t):return a+(b-a)*t
def frac(x):return x-np.floor(x)
def bell(x,width):return np.exp(-(x/width)**2)

def smooth(lo,hi,x):
    """0 at lo and 1 at hi. The two may come in either order."""
    t=np.clip((x-lo)/(hi-lo),0,1)
    return t*t*(3-2*t)

def steps(x,rise=.2):
    """Flat treads with a short riser at every whole number."""
    tread=np.floor(x)
    return tread+smooth(0,rise,x-tread)

def split(x,y):
    """The cell a point is in and how far it is into that cell."""
    ix,iy=np.floor(x),np.floor(y)
    return ix.astype(np.int32),iy.astype(np.int32),x-ix,y-iy

def noise(x,y,nx,ny,r):
    """Smooth value noise from -1 to 1, nx cells across and ny down."""
    g=(r.random((ny,nx))*2-1).astype(np.float32)
    ix,iy,tx,ty=split(x*nx,y*ny)
    tx,ty=(t*t*t*(t*(t*6-15)+10) for t in(tx,ty))
    x0,x1,y0,y1=ix%nx,(ix+1)%nx,iy%ny,(iy+1)%ny
    return mix(mix(g[y0,x0],g[y0,x1],tx),mix(g[y1,x0],g[y1,x1],tx),ty)

def cloud(x,y,nx,ny,r,octaves=3,gain=.5):
    """Noise on top of noise, each layer twice as fine and weaker by gain."""
    total,weight=0.,0.
    for k in range(octaves):
        total=total+gain**k*noise(x,y,nx<<k,ny<<k,r)
        weight+=gain**k
    return total/weight

def cells(x,y,nx,ny,r,box=False,loose=.85):
    """Worley cells: how far the nearest seed is, how much further the next one
    is, and a number for the cell. Box measures them as squares."""
    px,py,tag=(r.random((ny,nx)).astype(np.float32) for _ in range(3))
    ix,iy,tx,ty=split(x*nx,y*ny)
    near=np.full(tx.shape,9.,np.float32)
    after=near.copy()
    who=np.zeros(tx.shape,np.float32)
    for dy in(-1,0,1):
        for dx in(-1,0,1):
            at=((iy+dy)%ny,(ix+dx)%nx)
            ax=np.abs(dx+.5+loose*(px[at]-.5)-tx)
            ay=np.abs(dy+.5+loose*(py[at]-.5)-ty)
            d=np.maximum(ax,ay) if box else np.hypot(ax,ay)
            closer=d<near
            after=np.where(closer,near,np.minimum(after,d))
            near=np.where(closer,d,near)
            who=np.where(closer,tag[at],who)
    return near,after-near,who

def blur(z,px):
    fy,fx=np.fft.fftfreq(z.shape[0])[:,None],np.fft.rfftfreq(z.shape[1])[None,:]
    soft=np.fft.rfft2(z)*np.exp(-2*(math.pi*px)**2*(fx*fx+fy*fy))
    return np.fft.irfft2(soft,s=z.shape).astype(np.float32)

def hollow(z,cm,reach):
    """How far a point lies below its surroundings, near and wide."""
    return sum(np.clip(blur(z,d/cm)-z,0,None)/d for d in reach)/len(reach)

def level(f,mean,spread,seen=None):
    """Give every map the same balance, so one material suits every species."""
    w=np.ones_like(f) if seen is None else seen
    m=(f*w).sum()/w.sum()
    s=math.sqrt(((f-m)**2*w).sum()/w.sum())+1e-6
    return mean+(f-m)*(spread/s)

def finish(sx,sy,hue,air,seen=None):
    """Four fields to four channels. Only what is seen counts for the balance."""
    if seen is None:sx,sy=sx-sx.mean(),sy-sy.mean()
    bands=[.5+np.clip(sx,-2,2)/4,.5+np.clip(sy,-2,2)/4,
           np.clip(level(hue,.5,.16,seen),.02,.98),np.clip(level(air,.75,.17,seen),.02,1)]
    return (np.stack(bands,-1)*255+.5).astype(np.uint8)

def relief(h,hue,span,depth=1.5,reach=(.8,2.5,7.)):
    """A map from its height in centimetres."""
    cm=span/h.shape[0]
    sx=(np.roll(h,-1,1)-np.roll(h,1,1))/(2*cm)
    sy=(np.roll(h,-1,0)-np.roll(h,1,0))/(2*cm)
    return finish(sx,sy,hue,np.exp(-depth*hollow(h,cm,reach)))


# ---- Things that lie on a map.

def window(n,span,x,y,turn,reach):
    """The square of pixels around a point, and how many centimetres each one is
    across and along a thing that lies there. Turn 0 points it along +u."""
    cm=span/n
    k=np.arange(-int(reach/cm)-2,int(reach/cm)+3)
    cx,cy=int(x/cm),int(y/cm)
    px,py=np.meshgrid(((cx+k+.5)*cm-x).astype(np.float32),((cy+k+.5)*cm-y).astype(np.float32))
    c,s=math.cos(turn),math.sin(turn)
    return np.ix_((cy+k)%n,(cx+k)%n),py*c-px*s,px*c+py*s

def stamp(field,span,x,y,turn,reach,draw):
    """Add a small mark to a field."""
    at,a,b=window(field.shape[0],span,x,y,turn,reach)
    field[at]+=draw(a,b)

class Sheet:
    """A table that wraps around. Leaves are laid on it one at a time, and
    whatever lies highest is what shows. Each keeps its own slopes, so the edge
    of a leaf stays crisp. Painted at twice the size."""
    def __init__(self,span,n=2*N):
        self.n,self.span=n,span
        self.z=np.full((n,n),-5.,np.float32)
        self.sx=np.zeros((n,n),np.float32)
        self.sy=np.zeros((n,n),np.float32)
        self.hue=np.full((n,n),-.5,np.float32)

    def lay(self,x,y,turn,reach,z,dim,draw):
        at,a,b=window(self.n,self.span,x,y,turn,reach)
        shown,h,hue=draw(a,b)
        gy,gx=np.gradient(h,self.span/self.n)
        shown=shown&(z+h>self.z[at])
        for field,value in((self.z,z+h),(self.sx,gx),(self.sy,gy),(self.hue,hue+dim)):
            patch=field[at]
            patch[shown]=value[shown]
            field[at]=patch

    def bake(self,depth=1.2,reach=(1.5,4.,11.)):
        air=np.exp(-depth*hollow(self.z,self.span/self.n,reach))
        n=self.n//2
        def halve(f):return f.reshape(n,2,n,2).mean((1,3))
        return finish(halve(np.clip(self.sx,-2,2)),halve(np.clip(self.sy,-2,2)),halve(self.hue),halve(air))

def scatter(r,span,step):
    """A point somewhere in every square of a grid, in no order."""
    n=max(2,round(span/step))
    spots=[((i+r.random())*span/n,(j+r.random())*span/n) for j in range(n) for i in range(n)]
    return [spots[k] for k in np.argsort(r.random(n*n))]

def pile(r,make,step,layers=3,rise=2.6,span=LEAF):
    """Loose layers of the same thing at every angle, the lowest in shade."""
    s=Sheet(span)
    for k in range(layers):
        for x,y in scatter(r,span,step):
            reach,draw=make(r)
            s.lay(x,y,TAU*r.random(),reach,rise*k+1.6*r.random(),.3*(k/(layers-1)-.6),draw)
    return s.bake()

def taper(t,widest,point):
    """Half width along a leaf, 1 at its widest. Point above 1 is a sharp tip."""
    t=np.clip(t,1e-4,1-1e-4)
    return (t/widest)**(point*widest/(1-widest))*((1-t)/(1-widest))**point

def loose(r,by=.5):
    """No two leaves share a shade, a roll and a nod."""
    return .36*(r.random()-.5),by*(r.random()-.5),by*(r.random()-.5)


# ---- Drawings. Each returns how far it reaches and a function that gives,
# for centimetres across and along, where it is, how high and what pigment.

def broadleaf(r,long,wide,widest=.42,point=1.,veins=7,parallel=False):
    long*=.82+.36*r.random()
    wide*=.85+.3*r.random()
    shade,roll,nod=loose(r)
    def draw(a,b):
        t,s=b/long+.5,np.abs(a)/(.5*wide)
        if parallel:
            rib=.5+.5*np.cos(a*TAU/(.14*wide))
            pucker=.05*rib
        else:
            q=frac((t-.17*s)*veins)
            rib=bell(np.minimum(q,1-q),.1)*smooth(.05,.2,s)
            pucker=.028*wide*np.sin(math.pi*q)*smooth(0,.3,s)
        spine=bell(a,.045*wide)
        # Folded along the midrib and arched from heel to tip.
        h=.24*np.abs(a)+pucker-.45*long*(t-.5)**2+roll*a+nod*b
        hue=shade+.36*spine*(1-.5*t)+.13*rib+.24*(t-.5)-.12*s
        return (s<taper(t,widest,point))&(t>0)&(t<1),h,hue
    return .5*math.hypot(long,wide)+.5,draw

def tuft(r,long,count,spread,gauge):
    """Needles that fan from one bud, in two hands so they cross."""
    long*=.82+.36*r.random()
    shade,roll,nod=loose(r,.4)
    hands=[(r.random(count)-.5,.7+.3*r.random(count),.5*(r.random(count)-.5)) for _ in range(2)]
    def draw(a,b):
        d,way=np.hypot(a,b+.5*long),np.arctan2(a,b+.5*long)
        h=np.zeros(a.shape,np.float32)
        hue=np.full(a.shape,-.2,np.float32)
        shown=np.zeros(a.shape,bool)
        for k,(lean,size,tone) in enumerate(hands):
            f=(way/spread+1)*.5*count+.5*k
            i=np.floor(f).astype(np.int32)
            j=np.clip(i,0,count-1)
            off=(f-i-.5-.5*lean[j])*(2*spread/count)*d
            tip=long*size[j]
            half=gauge*np.sqrt(np.clip((tip-d)/(.35*tip),0,1))
            on=(i==j)&(np.abs(off)<half)
            rise=.5*k*gauge+1.5*np.sqrt(np.clip(half*half-off*off,0,None))
            top=on&(rise>h)
            h=np.where(top,rise,h)
            hue=np.where(top,tone[j]+.5*d/long-.25,hue)
            shown|=on
        return shown,h+roll*a+nod*b,hue+shade
    return .98*long,draw

def frond(r,long,wide,pairs,plump=.85,rake=.45,beads=0.):
    """A stalk with leaflets in pairs. Beads turn them into scaly twigs."""
    size=.82+.36*r.random()
    long,wide=long*size,wide*size
    pitch=long/pairs
    tone=.5*(r.random((2,pairs))-.5)
    shade,roll,nod=loose(r)
    def draw(a,b):
        t,side=b/long+.5,np.abs(a)
        q=t*pairs-rake*side/pitch
        k=np.floor(q).astype(np.int32)
        s=side/np.maximum(.5*wide*taper((k+.5)/pairs,.4,.7),.2)
        off=(q-k-.5)*pitch
        half=.5*plump*pitch*taper(s,.4,.7)
        dome=np.sqrt(np.clip(1-(off/np.maximum(half,.02))**2,0,1))
        leaflet=(k>=0)&(k<pairs)&(s<1)&(np.abs(off)<half)
        stalk=(side<.2+.3*(1-t))&(t>0)&(t<1)
        h=.2*pitch*dome+beads*.1*np.cos(side*TAU/.95)
        h=np.where(stalk,.3*pitch,h)-.3*long*(t-.5)**2+roll*a+nod*b
        hue=shade+tone[(a>0).astype(np.int32),np.clip(k,0,pairs-1)]+.2*dome+.3*stalk+.2*(t-.5)
        return leaflet|stalk,h,hue
    return .5*math.hypot(long,wide)+.5,draw

def flower(r,size):
    """Five petals with a nick in each, cupped around a dark eye."""
    big=.5*size*(.8+.36*r.random())
    shade,roll,nod=loose(r,.7)
    def draw(a,b):
        d,way=np.hypot(a,b),np.arctan2(a,b)*5/TAU
        off=(way-np.floor(way+.5))*TAU/5
        u,w=d*np.cos(off)/big,d*np.sin(off)/big
        petal=((u-.54)/.47)**2+(w/.43)**2<1-.5*bell(w,.09)*smooth(.8,.98,u)
        eye=bell(d/big,.17)
        thread=bell(d/big-.3,.07)*(np.cos(way*TAU*3)>.55)
        h=big*(.32*(d/big)**2-.35*w*w+.05*eye)+roll*a+nod*b
        hue=shade+.45*smooth(.1,.9,d/big)-.8*eye+.5*thread+.07*np.cos(w*TAU*6)*smooth(.3,.6,u)
        return petal|(d<.2*big),h,hue
    return big+.3,draw

def maple(r,size):
    """Five toothed lobes, each with a vein of its own."""
    size*=.8+.36*r.random()
    shade,roll,nod=loose(r)
    lobes=((0.,1.,.2),(.84,.84,.18),(-.84,.84,.18),(1.66,.52,.15),(-1.66,.52,.15))
    def draw(a,b):
        b=b+.36*size
        room=np.full(a.shape,-9.,np.float32)
        h=np.zeros(a.shape,np.float32)
        hue=np.zeros(a.shape,np.float32)
        for angle,long,half in lobes:
            u,w=b*math.cos(angle)+a*math.sin(angle),a*math.cos(angle)-b*math.sin(angle)
            t=u/(long*size)
            edge=half*size*taper(t,.45,1.15)*(1+.14*np.sin(t*38))
            spare=np.where((t>0)&(t<1),edge-np.abs(w),-9.)
            best=spare>room
            room=np.where(best,spare,room)
            vein=bell(w,.017*size)
            barb=np.cos((u-.8*np.abs(w))*TAU/(.13*size))
            h=np.where(best,.26*np.abs(w)-.35*u*u/size+.04*barb,h)
            hue=np.where(best,.5*vein+.07*barb+.3*(t-.5),hue)
        return room>0,h+roll*a+nod*b,hue+shade
    return .9*size,draw

def ginkgo(r,size):
    """A cleft fan whose veins run out from the stalk."""
    size*=.82+.36*r.random()
    shade,roll,nod=loose(r)
    phase=TAU*r.random()
    def draw(a,b):
        b=b+.5*size
        d,way=np.hypot(a,b),np.arctan2(a,b)
        rim=size*(1-.12*way*way+.03*np.sin(way*11+phase))*(1-.36*bell(way,.07))
        vein=np.cos(way*64)
        h=.1*d*np.cos(way*4.5+.4*phase)+.03*vein+roll*a+nod*b
        hue=shade+.1*vein+.5*(d/size-.6)
        return (np.abs(way)<.96)&(d<rim),h,hue
    return .95*size,draw

def shingles(r,rows,cols,long,wide,up,rise,fray):
    """Overlapping scales. The free end of each one stands over the next."""
    s=Sheet(BARK)
    for j in range(rows):
        for i in range(cols):
            x=(i+.5*(j%2)+.16*(r.random()-.5))*BARK/cols
            y=(j+.25*(r.random()-.5))*BARK/rows
            size,phase,shade=.88+.24*r.random(),TAU*r.random(),.5*(r.random()-.5)
            def draw(a,b):
                t=b/(long*size)+.5
                strand=np.cos(a*TAU/.7+1.7*np.sin(b*.23+phase)+phase)
                half=.5*wide*size*taper(t,.42,.6)
                torn=1-fray*(.5+.5*np.cos(a*TAU/(.13*wide)+phase))
                h=rise*(t+.5*smooth(.7,1,t))-.17/wide*a*a+.05*strand
                hue=shade+.8*(t-.5)+.14*strand-.35*smooth(.75,1,np.abs(a)/np.maximum(half,.1))
                return (np.abs(a)<half)&(t>0)&(t<torn),h,hue
            turn=(.5 if up else -.5)*math.pi+.16*(r.random()-.5)
            s.lay(x,y,turn,.6*math.hypot(long,wide),.3*rise*r.random(),0.,draw)
    return s.bake()


# ---- Bark.

@paints('Bark_Furrow')
def furrow(r):
    """Long ridges that split and join again around deep lozenges."""
    x,y=grid()
    u=x+.024*cloud(x,y,3,2,r)+.005*noise(x,y,24,10,r)
    v=y+.035*cloud(x,y,4,2,r,2)
    _,seam,tag=cells(u,v,13,3,r)
    _,crack,chip=cells(u,v,19,12,r)
    ridge,block=smooth(.02,.36,seam),smooth(0,.17,crack)
    fibre=cloud(u,v,64,6,r,3,.6)
    h=ridge*(1.9+.5*(tag-.5)-.34*(1-block)+.16*fibre)
    hue=.55*ridge+.4*(tag-.5)+.22*(chip-.5)+.3*fibre-.25*(1-block)*ridge+.35*cloud(x,y,4,3,r)
    return relief(h,hue,BARK)

@paints('Bark_Plate')
def plate(r):
    """Pine. Thick plates, each one a stack of thin flakes."""
    x,y=grid()
    u,v=x+.03*cloud(x,y,4,3,r),y+.024*cloud(x,y,3,4,r)
    _,seam,tag=cells(u,v,8,4,r)
    slab=smooth(.03,.2,seam)
    flake=2.4*cloud(u,v,9,7,r,4)+3*tag
    tread,lip=steps(flake,.16),bell(frac(flake)-.1,.09)
    dust=cloud(x,y,30,24,r)
    h=slab*(1.2+.22*(tread-1.5))+.06*dust
    hue=.5*slab+.35*(tag-.5)+.17*np.sin(tread*2.4)+.3*dust-.3*lip*slab
    return relief(h,hue,BARK)

@paints('Bark_Paper')
def paper(r):
    """Birch. The sheets run around the stem and tear along their length."""
    x,y=grid()
    u,v=x+.03*noise(x,y,3,7,r),y+.012*cloud(x,y,5,4,r)
    band=3.2*cloud(u,v,2,17,r)
    sheet,curl=steps(band,.1),bell(frac(band)-.06,.07)
    dust=cloud(x,y,9,30,r,4)
    h=.17*sheet+.12*curl+.03*dust
    hue=.24*np.sin(sheet*2.1)+.22*dust-.35*curl
    for _ in range(170):
        at=BARK*r.random(),BARK*r.random(),.1*(r.random()-.5)
        long,wide=1.2+4.4*r.random()**2,.16+.16*r.random()
        def dash(a,b):return bell(a,wide)*np.clip(1-(b/long)**2,0,1)
        stamp(h,BARK,*at,long+.6,lambda a,b:.1*dash(a,b))
        stamp(hue,BARK,*at,long+.6,lambda a,b:-1.3*dash(a,b))
    # Dark brows where a branch was shed.
    for _ in range(4):
        at=BARK*r.random(),BARK*r.random(),.2*(r.random()-.5)
        stamp(hue,BARK,*at,14.,lambda a,b:-1.7*bell(a-.02*b*b,1.7)*bell(b,6.)*(.75+.25*np.cos(b*3.1)))
        stamp(h,BARK,*at,14.,lambda a,b:.35*bell(a-.02*b*b,2.)*bell(b,6.)*np.cos(b*3.1))
    return relief(h,hue,BARK,1.8)

@paints('Bark_Cherry')
def cherry(r):
    """Satin bands and rows of raised, corky lips."""
    x,y=grid()
    u,v=x+.02*noise(x,y,3,9,r),y+.01*cloud(x,y,6,4,r)
    band=2.1*cloud(u,v,2,21,r)
    sheet,sheen,roll=steps(band,.12),cloud(u,v,3,70,r,2),cloud(x,y,4,3,r)
    h=.2*sheet+.05*sheen+.5*roll
    hue=.3*np.sin(sheet*2.3)+.35*sheen+.3*roll
    rows=20
    for j in range(rows):
        lane=(j+.4*r.random())*BARK/rows
        for _ in range(9):
            at=BARK*r.random(),lane+.6*(r.random()-.5),.05*(r.random()-.5)
            long,wide=1.5+4.5*r.random()**1.5,.28+.22*r.random()
            def lip(a,b):return bell(a,wide)*np.clip(1-(b/long)**2,0,1)
            stamp(h,BARK,*at,long+.9,lambda a,b:.32*lip(a,b)*(1-.7*bell(a,.3*wide)))
            stamp(hue,BARK,*at,long+.9,lambda a,b:1.1*lip(a,b)*(1-1.9*bell(a,.3*wide)))
    return relief(h,hue,BARK)

@paints('Bark_Smooth')
def satin(r):
    """Maple, beech and magnolia. Taut skin with pale stripes and lichen."""
    x,y=grid()
    roll=cloud(x,y,4,3,r)
    stripe=cloud(x+.014*cloud(x,y,5,3,r,2),y,24,2,r,3,.55)
    bloom=smooth(.08,.2,cloud(x+.02*noise(x,y,11,11,r),y,5,4,r,5))
    crumb=noise(x,y,90,90,r)
    crease=bell(frac(7*y+.4*cloud(x,y,3,6,r))-.5,.05)*smooth(.05,.4,noise(x,y,4,3,r))
    h=.7*roll+.12*stripe+.07*bloom*(1+.7*crumb)-.26*crease
    hue=.5*stripe+.75*bloom*(1+.3*crumb)-.6*crease+.25*roll
    for _ in range(220):
        at=BARK*r.random(),BARK*r.random(),0.,1.2
        size=.18+.2*r.random()
        stamp(h,BARK,*at,lambda a,b:.12*bell(np.hypot(a,b),size))
        stamp(hue,BARK,*at,lambda a,b:.6*bell(np.hypot(a,b),size))
    return relief(h,hue,BARK)

@paints('Bark_Cane')
def cane(r):
    """Bamboo. Fine lines from node to node under a waxy bloom."""
    x,y=grid()
    fibre=cloud(x,y,110,2,r,2,.6)
    score=cloud(x+.004*noise(x,y,4,3,r),y,36,3,r,2)
    bloom=cloud(x,y,5,6,r,4)
    h=.05*fibre+.06*score+.12*bloom
    hue=.35*fibre+.55*bloom+.3*score
    for _ in range(70):
        at=BARK*r.random(),BARK*r.random(),.5*math.pi
        long=.5+2.4*r.random()**2
        stamp(hue,BARK,*at,long+.4,lambda a,b:-.9*bell(a,.11)*np.clip(1-(b/long)**2,0,1))
    return relief(h,hue,BARK)

@paints('Bark_Rib')
def rib(r):
    """One rib of a cactus and one cushion of spines. The crest runs down the
    middle of the map, where NightWildwood.cpp puts the crest of each pleat."""
    span=28.
    x,y=grid()
    c=np.abs(x-.5)*2
    skin,crease=cloud(x,y,40,40,r,3,.6),cloud(x+.03*noise(x,y,3,5,r),y,2,14,r)
    h=-4*c*c+.04*skin+.18*crease
    hue=.5*bell(c,.16)+.28*crease+.13*skin-.4*c
    middle=.5*span,.5*span
    stamp(h,span,*middle,0.,3.,lambda a,b:.8*bell(np.hypot(a,b),1.1))
    stamp(hue,span,*middle,0.,3.,lambda a,b:bell(np.hypot(a,b),1.)-.7*bell(np.hypot(a,b)-1.7,.5))
    for k in range(12):
        long,turn=3.4+3.*r.random(),TAU*(k+.6*r.random())/12
        def spine(a,b,gauge):return np.clip(1-np.abs(a)/(gauge*np.maximum(1.1-b/long,.1)),0,1)*(b>0)*(b<long)
        stamp(hue,span,*middle,turn,long+.4,lambda a,b:2.3*spine(a,b,.17)-.5*spine(a-.28,b,.34))
        stamp(h,span,*middle,turn,long+.4,lambda a,b:.35*spine(a,b,.17))
    return relief(h,hue,span,1.,(.4,1.2,3.))

@paints('Bark_Husk')
def husk(r):
    """The stubs of old leaves, frayed and pressed down over each other."""
    return shingles(r,6,6,31.,19.,False,2.6,.16)

@paints('Bark_Scale')
def scale(r):
    """The papery scales on the stalk of a fern."""
    return shingles(r,14,12,14.,9.6,True,1.1,.05)

@paints('Bark_Crust')
def crust(r):
    """Salt. Square crystals, some with a stepped well, over dried runs of brine."""
    x,y=grid()
    run=cloud(x+.02*noise(x,y,6,4,r),y,15,2,r)
    big,seam,tag=cells(x,y,9,9,r,True)
    _,joint,chip=cells(x,y,27,27,r,True)
    cube,well=smooth(0,.09,seam),steps(5*(.8-big),.18)
    h=cube*(.75*tag+.13*well)+.26*chip*smooth(0,.1,joint)+.45*run
    hue=.5*cube*(tag-.4)+.35*(chip-.5)+.35*run+.1*np.sin(2*well)
    return relief(h,hue,BARK)

@paints('Bark_Flesh')
def flesh(r):
    """The stem of a mushroom: cords, fine threads and a scatter of flecks."""
    x,y=grid()
    u=x+.016*cloud(x,y,6,2,r)
    fibre,cord=cloud(u,y,56,3,r,3,.6),cloud(u,y,12,2,r)
    _,seam,_=cells(u,y,15,5,r)
    net=smooth(.2,0,seam)
    h=.15*fibre+.55*cord+.22*net
    hue=.4*fibre+.3*cord+.45*net
    for _ in range(170):
        at=BARK*r.random(),BARK*r.random(),.5*math.pi+.4*(r.random()-.5)
        long,wide=.7+1.1*r.random(),.25+.25*r.random()
        def fleck(a,b):return bell(a,wide*(1.2-.4*b/long))*np.clip(1-(b/long)**2,0,1)
        stamp(h,BARK,*at,long+1.1,lambda a,b:.24*fleck(a,b))
        stamp(hue,BARK,*at,long+1.1,lambda a,b:-.9*fleck(a,b))
    return relief(h,hue,BARK)


# ---- Masses, for the billows under the leaves that are modelled.

@paints('Mass_Ovate')
def ovate(r):return pile(r,lambda q:broadleaf(q,27,13),13)

@paints('Mass_Lance')
def lance(r):return pile(r,lambda q:broadleaf(q,40,7.5,.34,1.25,parallel=True),11.5)

@paints('Mass_Needle')
def needle(r):return pile(r,lambda q:tuft(q,15,24,1.1,.34),10)

@paints('Mass_Leaflet')
def leaflet(r):return pile(r,lambda q:frond(q,36,15,11),12.5)

@paints('Mass_Cedar')
def cedar(r):return pile(r,lambda q:frond(q,30,15,13,.94,.9,1.),11)

@paints('Mass_Blossom')
def blossom(r):return pile(r,lambda q:flower(q,14),9,rise=2.2)

@paints('Mass_Palmate')
def palmate(r):return pile(r,lambda q:maple(q,24),12.5)

@paints('Mass_Fan')
def fans(r):return pile(r,lambda q:ginkgo(q,15),10.5)

@paints('Mass_Rime')
def rime(r):
    """Hoarfrost: feathers of ice with needles between them."""
    def crystal(q):return frond(q,22,9,13,.62,1.1) if q.random()<.6 else tuft(q,10,13,1.2,.42)
    return pile(r,crystal,9.5,rise=2.)

@paints('Mass_Facet')
def facet(r):
    """The face of a crystal. Growth lines run up it and shallow treads cross."""
    x,y=grid()
    line=cloud(x,y,34,1,r,3,.6)
    tread=steps(3*cloud(x+.02*noise(x,y,5,5,r),y,3,5,r,2),.08)
    drift=.08*noise(x,y,3,3,r)
    veil=np.clip(cloud(x+drift,y-drift,4,4,r,5)*1.8,0,1)
    h=.22*line+.3*tread
    hue=.4*line+.9*veil+.14*np.sin(tread*2.6)
    for _ in range(90):
        at=BARK*r.random(),BARK*r.random(),TAU*r.random(),1.6
        size=.12+.25*r.random()
        stamp(hue,BARK,*at,lambda a,b:1.2*bell(a,size)*bell(b,2.2*size))
    return relief(h,hue,BARK)

@paints('Mass_Cap')
def cap(r):
    """The hood of a mushroom. Silk runs from the crown to the hem, and scraps of
    an old veil still cling to it."""
    x,y=grid()
    silk=cloud(x+.01*noise(x,y,9,4,r),y,70,4,r,3,.6)
    fold,zone=cloud(x,y,11,2,r),cloud(x,y,3,7,r)
    h=.3*silk+1.3*fold
    hue=.4*silk+.3*fold+.4*zone
    for _ in range(64):
        at=LEAF*r.random(),LEAF*r.random(),TAU*r.random()
        size=1.6+3.6*r.random()**2
        corners,phase=5+int(3*r.random()),TAU*r.random()
        def scrap(a,b):
            rim=size*(1+.16*np.cos(np.arctan2(a,b)*corners+phase))
            return smooth(1.,.62,np.hypot(a,b)/rim)
        stamp(h,LEAF,*at,size*1.3,lambda a,b:.24*size*scrap(a,b))
        stamp(hue,LEAF,*at,size*1.3,lambda a,b:1.1*scrap(a,b))
    return relief(h,hue,LEAF,1.4,(1.2,3.5,9.))


# ---- Single leaves.

def leaf():
    """Across a leaf from -1 to 1, along it from heel to tip, and 1 at its edge.
    Most of them are folded from a lozenge, and the paint follows that."""
    x,y=grid(N//2)
    a=x*2-1
    return a,y,np.abs(a)/np.maximum(1-np.abs(2*y-1),.06)

def foil(wide,long,h,hue,air,edge=None):
    """A leaf of so many centimetres. Without an edge the whole map is seen."""
    n=h.shape[0]
    gy,gx=np.gradient(h,long/n,wide/n)
    return finish(gx,gy,hue,air,None if edge is None else (edge<1).astype(np.float32))

def pinnate(r,veins,sweep,quilt,crisp):
    """Side veins that leave the midrib and swing toward the tip."""
    a,t,edge=leaf()
    s=np.abs(a)
    q=frac((t-sweep*s)*veins)
    rib=bell(np.minimum(q,1-q),.1)*smooth(.03,.14,s)*smooth(1.1,.75,edge)
    spine,mottle=bell(a,.055),cloud(.5*a+.5,t,9,14,r)
    pleat=1-np.abs(2*q-1) if crisp else np.sin(math.pi*q)
    h=quilt*pleat*smooth(0,.2,s)-.3*spine+.12*rib+.05*mottle
    hue=.95*spine*(1-.55*t)+.42*rib+.5*(t-.45)+.25*mottle-.35*smooth(.82,1,edge)
    air=1-.75*smooth(.3,0,t)-.2*spine-.16*smooth(.3,0,np.minimum(q,1-q))
    return h,hue,air,edge

@paints('Blade_Ovate')
def one_ovate(r):return foil(13,42,*pinnate(r,8,.2,.6,False))

@paints('Blade_Beech')
def one_beech(r):return foil(13,42,*pinnate(r,11,.3,.7,True))

@paints('Blade_Lance')
def one_lance(r):
    a,t,edge=leaf()
    line,spine=np.cos(a*TAU*5.5),bell(a,.06)
    streak=cloud(.5*a+.5,t,26,2,r,2)
    h=.07*line+.4*np.abs(a)-.3*spine
    hue=.13*line+.9*spine*(1-.5*t)+.5*(t-.45)+.35*streak-.3*smooth(.82,1,edge)
    return foil(9,50,h,hue,1-.75*smooth(.3,0,t)-.15*spine-.05*line,edge)

@paints('Blade_Fir')
def one_fir(r):
    """A bough from above. Twigs rake forward from the stem and each is a comb."""
    a,t,_=leaf()
    wide,long,pitch=130.,190.,15.
    side,run=np.abs(a)*wide/2,t*long
    q=(run-.62*side)/pitch
    k=np.floor(q).astype(np.int32)
    off=(q-k-.5)*pitch*.85
    beat=frac((1.18*side-.9*np.abs(off))/2.2)*2-1
    comb=np.sqrt(np.clip(1-(beat/.82)**2,0,1))*smooth(7.2,5.,np.abs(off))
    twig,stem=bell(off,.6),bell(side,1.4)
    body=np.maximum(comb,np.maximum(twig,stem))
    tone=(r.random(64)-.5)[(k+8+32*(a>0))%64]
    h=.55*comb+.8*twig+1.3*stem-.06*np.abs(off)
    hue=.6*body+.4*tone+.35*smooth(.2,1,t)+.25*twig
    return foil(wide,long,h,hue,.2+.8*body)

@paints('Blade_Needles')
def one_brush(r):
    """A brush of pine. The needles part from the heel and end where they like."""
    a,t,edge=leaf()
    p=a/(.16+.84*t)*7.5
    k=np.floor(p).astype(np.int32)
    needle=np.sqrt(np.clip(1-((frac(p)*2-1)/.88)**2,0,1))
    tone=(r.random(256)-.5)[(k+128)%256]
    h=.2*needle+.3*tone
    hue=.55*needle+.8*tone+.6*(t-.4)
    return foil(14,50,h,hue,.3+.7*needle-.4*smooth(.25,0,t),edge)

@paints('Blade_Petal')
def one_petal(r):
    a,t,edge=leaf()
    vein=np.cos(TAU*2.6*a/(.25+t))*smooth(.05,.3,t)*smooth(1,.5,edge)
    wave=np.cos(t*21+2*a)*smooth(.45,1,edge)
    h=1.6*(t-.45)**2*4+.05*vein+.22*wave
    hue=.95*smooth(0,.55,t)+.13*vein+.12*wave+.12*cloud(.5*a+.5,t,5,6,r)
    return foil(14,16,h,hue,.45+.55*smooth(0,.4,t)-.05*vein,edge)

@paints('Blade_Fan')
def one_fan(r):
    a,t,edge=leaf()
    way=np.arctan2(a,t*2+.04)
    vein=np.cos(way*34)+.6*np.cos(way*68)*smooth(.35,.7,t)
    cleft=bell(way,.035)*smooth(.55,.9,t)
    h=.06*vein+.5*t*np.cos(way*5)
    hue=.2*vein+.7*t-.8*cleft+.2*cloud(.5*a+.5,t,6,5,r)
    return foil(20,20,h,hue,.4+.6*smooth(0,.4,t)-.4*cleft-.04*vein,edge)

@paints('Blade_Pinna')
def one_pinna(r):
    """A feather of small leaflets. Shade shows between them."""
    a,t,edge=leaf()
    q=(t-.1*np.abs(a))*13
    k=np.floor(q).astype(np.int32)
    dome=np.sqrt(np.clip(1-((frac(q)*2-1)/.84)**2,0,1))
    stalk=bell(a,.075)
    tone=(r.random(64)-.5)[(k+4+32*(a>0))%64]
    body=np.maximum(dome*smooth(1.05,.9,edge),stalk)
    h=.55*dome-.35*np.abs(a)*dome+.5*stalk
    hue=.75*body+.4*tone+.35*stalk+.4*(t-.4)
    return foil(16,40,h,hue,.15+.85*body-.3*smooth(.2,0,t),edge)

@paints('Blade_Sword')
def one_sword(r):
    """Agave. Long fibres, faint bands and a pale margin with dark teeth."""
    x,y=grid(N//2)
    s=np.abs(x*2-1)
    fibre,band=cloud(x,y,44,1,r,2,.6),cloud(x,y,2,11,r)
    rim=smooth(.8,.9,s)
    tooth=np.clip(1-1.7*np.abs(frac(y*26)*2-1),0,1)*smooth(.84,.96,s)
    h=.14*fibre+.8*rim-1.1*tooth
    hue=.32*fibre+1.2*rim+.35*band-1.9*tooth+.3*(y-.5)
    return foil(44,210,h,hue,1-.6*smooth(.2,0,y)-.25*bell(s,.2)-.4*tooth)

@paints('Blade_Frost')
def one_frost(r):
    """A flake of ice: a raised spine, broken facets and lines of growth."""
    a,t,edge=leaf()
    x=.5*a+.5
    near,seam,tag=cells(x+.08*t,t,4,6,r,True)
    line=cloud(x-.3*t,t,30,4,r,2)
    crest=bell(a,.07)
    h=1.6*(1-np.abs(a))+.9*tag*smooth(0,.12,seam)-.5*near+.06*line
    hue=.6*(tag-.5)+.9*crest+.25*line+.7*smooth(.8,1,edge)+.4*smooth(.1,0,seam)
    return foil(30,46,h,hue,1-.5*smooth(.25,0,t)-.3*smooth(.1,0,seam),edge)

@paints('Blade_Gill')
def one_gill(r):
    """The lining of a hood, from hem to stem. Six gills fill one pleat, and
    short ones step in between them at the hem."""
    x,y=grid(N//2)
    p=6*x+.05*cloud(x,y,5,6,r)
    gill=1-np.abs(frac(p)*2-1)
    short=(1-np.abs(frac(p+.5)*2-1))*smooth(.5,.34,y)*.8
    edge=np.maximum(gill,short)
    grit=cloud(x,y,40,30,r,2)
    return foil(80,150,4.4*edge**1.3+.12*grit,.95*edge+.16*grit-.3*y,.15+.85*edge-.15*y)

@paints('Blade_Shelf')
def one_shelf(r):
    """A bracket. Rings of growth follow the brim and velvet runs out across them."""
    x,y=grid(N//2)
    ring=7*y+.5*cloud(x,y,4,2,r)
    zone=steps(ring,.3)
    velvet,fold=cloud(x,y,56,7,r,2),cloud(x,y,6,2,r)
    h=1.7*zone+.2*velvet+1.4*fold*y
    hue=.5*np.sin(zone*2.2)+.35*velvet+.8*smooth(.82,1,y)-.3*bell(frac(ring)-.12,.1)
    return foil(110,150,h,hue,1-.5*bell(frac(ring),.14)-.4*smooth(.2,0,y)+.06*velvet)


# ---- Plain paint.

@paints('Grain')
def grain(r):
    """The drag of a wide brush. Snow, porcelain and lantern paper wear it."""
    x,y=grid(N//2)
    u,v=x+.06*cloud(x,y,2,3,r),y+.05*cloud(x,y,3,2,r)
    stroke,blot=cloud(u,v,4,24,r,3,.6),cloud(x,y,3,3,r,4)
    return relief(.16*stroke+.6*blot,.6*stroke+.7*blot,BARK)


# ---- Files.

def write(path,image):
    h,w,depth=image.shape
    def chunk(tag,data):
        return struct.pack('>I',len(data))+tag+data+struct.pack('>I',zlib.crc32(tag+data))
    rows=np.zeros((h,1+w*depth),np.uint8)
    rows[:,1:]=image.reshape(h,-1)
    head=struct.pack('>IIBBBBB',w,h,8,6 if depth==4 else 2,0,0,0)
    path.write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',head)+chunk(b'IDAT',zlib.compress(rows.tobytes(),6))+chunk(b'IEND',b''))

def read(path):
    """Only for files that write() made."""
    data=path.read_bytes()
    w,h=struct.unpack('>II',data[16:24])
    size,=struct.unpack('>I',data[33:37])
    rows=np.frombuffer(zlib.decompress(data[41:41+size]),np.uint8).reshape(h,-1)
    return rows[:,1:].reshape(h,w,-1)

def paint(name):
    write(OUT/(name+'.png'),MAPS[name](np.random.default_rng(zlib.crc32(name.encode()))))
    return name

TINTS={'Bark':(.36,.22,.15),'Mass':(.13,.3,.07),'Blade':(.2,.42,.09),'Grain':(.6,.58,.62),
       'Bark_Paper':(.75,.72,.75),'Bark_Cherry':(.24,.11,.1),'Bark_Rib':(.09,.38,.18),'Bark_Crust':(.72,.76,.88),
       'Bark_Cane':(.22,.45,.1),'Bark_Flesh':(.7,.55,.74),'Bark_Scale':(.18,.26,.55),
       'Mass_Blossom':(.85,.32,.45),'Mass_Palmate':(.75,.13,.04),'Mass_Fan':(.85,.5,.05),'Mass_Rime':(.55,.68,.95),
       'Mass_Facet':(.25,.65,.8),'Mass_Cap':(.36,.18,.68),'Blade_Petal':(.9,.42,.52),'Blade_Fan':(.9,.58,.07),
       'Blade_Beech':(.8,.25,.05),'Blade_Frost':(.4,.75,.85),'Blade_Gill':(.3,.75,.75),'Blade_Shelf':(.3,.3,.7)}

def lit(name):
    """About what M_Wildwood makes of a map, under one lamp from the upper left.
    The seam of a tile is moved to the middle, where a bad one would show."""
    f=read(OUT/(name+'.png'))
    if name.startswith(('Bark','Mass','Grain')):f=np.roll(f,(256,256),(0,1))
    f=f[:512,:512].astype(np.float32)/255
    sx,sy=(f[...,0]-.5)*4,(f[...,1]-.5)*4
    key=np.clip((.5*sx+.5*sy+.7)/np.sqrt(1+sx*sx+sy*sy),0,1)
    pigment,air=f[...,2:3],f[...,3:4]/.75
    paint_=np.array(TINTS.get(name,TINTS[name.split('_')[0]]),np.float32)
    colour=paint_*mix(np.array((.8,.9,1.06)),np.array((1.2,1.1,.94)),pigment)*(1+1.1*(pigment-.5))
    colour=colour*np.power(np.maximum(air,1e-3),np.array((1.15,1.,.92)))*(.22+1.15*key[...,None])
    if name.startswith('Blade') and name not in('Blade_Fir','Blade_Sword','Blade_Gill','Blade_Shelf'):
        colour=np.where((leaf()[2]<1)[...,None],colour,.012)
    colour=colour.reshape(256,2,256,2,3).mean((1,3))
    return (np.clip(colour,0,1)**(1/2.2)*255+.5).astype(np.uint8)

def main():
    p=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('maps',nargs='*',metavar='map',help='repaint only these')
    p.add_argument('--sheet',action='store_true',help='light every map on Saved/Grove.png')
    p.add_argument('--jobs',type=int,default=min(4,os.cpu_count() or 1))
    args=p.parse_args()
    strange=[m for m in args.maps if m not in MAPS]
    if strange:p.error('no such map: '+', '.join(strange)+'\nchoose from '+' '.join(MAPS))
    OUT.mkdir(parents=True,exist_ok=True)
    stamp_file=OUT/'stamp.txt'
    digest=hashlib.sha256(Path(__file__).read_bytes()).hexdigest()
    fresh=stamp_file.exists() and stamp_file.read_text()==digest
    wanted=args.maps or [m for m in MAPS if not(fresh and (OUT/(m+'.png')).exists())]
    if wanted:
        # A run that is cut short must not pass for a finished one.
        if not args.maps:stamp_file.unlink(missing_ok=True)
        with ProcessPoolExecutor(max(1,args.jobs)) as pool:
            for name in pool.map(paint,wanted):print('painted',name,flush=True)
    if not args.maps:stamp_file.write_text(digest)
    print(len(wanted),'of',len(MAPS),'maps painted in',OUT)
    if args.sheet:
        across=7
        rows=[list(MAPS)[k:k+across] for k in range(0,len(MAPS),across)]
        page=np.zeros((256*len(rows),256*across,3),np.uint8)
        for j,row in enumerate(rows):
            for i,name in enumerate(row):page[256*j:256*j+256,256*i:256*i+256]=lit(name)
            print('row',j+1,' '.join(row))
        write(ROOT/'Saved'/'Grove.png',page)

if __name__=='__main__':main()
