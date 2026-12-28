"""Paint the surfaces of every building: relief, normals, hollows and pigment.

Everything is drawn here from noise and geometry. No photograph or library is used.

    python3 Tools/Art/building_maps.py            paint, test and light the maps
    python3 Tools/Art/building_maps.py --check    test the maps that are on disk

Writes Art/Buildings/MasonryRelief.png, MasonryPigment.png and Masonry.json, and lit
swatches in Saved/Buildings. Tools/Art/masonry.py turns the first three into M_Masonry.

Each surface is a band as wide as the image, so it repeats along u in hardware. The
bands are cut into prints which the shader deals out at random, one to a brick or a
board. All prints of a surface agree along their edges, where there is only joint.

Rows run UP the wall. Row index and +v are the same direction, which is why the images
look upside down, and why green points up in the engine without a flipped channel.

    Relief   RG normal along +u and +v, B height with 1 at the outer face, A open to the sky
    Pigment  RGB multiplies the painted colour and .5 leaves it alone, A joints from .1 to .9

Both are linear. The pigment of a surface averages to exactly .5 outside the joints, so a
building keeps the colour it was painted. Alpha never reaches zero, because the texture
importer is free to repaint pixels that are fully transparent.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import time

import numpy as np
from PIL import Image
from scipy.spatial import cKDTree

ROOT=Path(__file__).resolve().parents[2]
OUT=ROOT/'Art'/'Buildings'
SWATCHES=ROOT/'Saved'/'Buildings'
SORTER=ROOT/'Source'/'PromptsNight'/'NightFacade.cpp'
SIZE=4096
GUTTER=16


def surface(name,px,cols,rows,unit,depth,reach,bond=(0.,0.),lifts=0,joint=(1.,0.),gain=(1.,1.)):
    """One band.

    px      height of the band in pixels
    cols    prints across the band, and rows up it
    unit    size of a print in centimetres, along the course and up the wall
    depth   how far the joints lie back in cm, for parallax. 0 turns it off
    reach   size of a pixel in cm at which the relief has faded out
    bond    shift of each course in prints, and how much of it is random
    lifts   0 deals prints, 1 slides whole courses, 2 also brushes them together
    joint   brightness of a joint against the paint, and how much it is mortar
    gain    strength of the relief and of the pigment
    """
    return dict(name=name,px=px,cols=cols,rows=rows,unit=unit,depth=depth,reach=reach,
                bond=bond,lifts=lifts,joint=joint,gain=gain)


# The order is shared with ESkin in NightFacade.cpp. Plain comes first and has no band.
SURFACES=[
    surface('Plaster',512,16,1,(64.,128.),1.36,6.,lifts=2,gain=(1.10,1.22)),
    surface('Brick',384,32,6,(32.,13.),1.3,4.5,bond=(.5,.12),joint=(1.1,1.)),
    surface('Ashlar',384,16,3,(72.,32.),1.5,9.,bond=(.5,.3),joint=(.72,.45)),
    surface('Stone',384,16,1,(64.,96.),1.68,5.,lifts=2),
    surface('Flags',512,8,2,(112.,56.),1.4,10.,bond=(.5,.3),joint=(.62,.4)),
    surface('Boards',512,4,4,(256.,24.),.9,7.,bond=(.375,.26),joint=(.36,0.)),
    surface('Timber',256,16,1,(64.,48.),.67,5.,lifts=2),
    surface('EndGrain',128,32,1,(40.,40.),.4,4.),
    surface('Tiles',256,32,2,(26.,22.),1.6,7.,bond=(.5,0.),joint=(.42,0.)),
    surface('Thatch',192,16,1,(64.,44.),2.,8.,lifts=1,joint=(.5,0.)),
    surface('Mosaic',128,64,2,(11.,11.),.35,4.,joint=(.85,.7)),
]
# These borrow a band. A door is planked without butt joints, and a tile that was
# modelled by hand only needs the unevenness of something that came out of a kiln.
BORROWED=[
    dict(name='Planks',source='Boards',bond=(0.,0.)),
    dict(name='Fired',source='Stone',gain=(.45,.55)),
]


def ease(low,high,x):
    """Smooth step. It falls instead of rising when low is above high."""
    t=np.clip((x-low)/(high-low),0,1)
    return t*t*(3-2*t)


def wrap(x,period):
    return (x+period/2)%period-period/2


def lowpass(shape,blur):
    rows,cols=shape
    fy=np.fft.fftfreq(rows)[:,None]
    fx=np.fft.rfftfreq(cols)[None,:]
    return np.exp(-2*np.pi**2*((fy*blur[0])**2+(fx*blur[1])**2))


def field(shape,blur,seed):
    """Seamless noise with a mean of 0 and a deviation of 1. Blur is in pixels."""
    keep=lowpass(shape,blur)
    keep[0,0]=0
    grain=np.random.default_rng(seed).standard_normal(shape)
    out=np.fft.irfft2(np.fft.rfft2(grain)*keep,s=shape)
    return (out/max(out.std(),1e-9)).astype(np.float32)


def soften(a,blur):
    return np.fft.irfft2(np.fft.rfft2(a)*lowpass(a.shape,blur),s=a.shape).astype(np.float32)


def slab(x,y,half_x,half_y,corner):
    """Signed distance to a rounded rectangle, negative inside."""
    qx,qy=np.abs(x)-(half_x-corner),np.abs(y)-(half_y-corner)
    return np.hypot(np.maximum(qx,0),np.maximum(qy,0))+np.minimum(np.maximum(qx,qy),0)-corner


def tint(tone,warm,amount):
    """Colour a grey multiplier. Warm runs from about -2 to 2."""
    return np.stack([tone*(1+amount*warm),tone*(1-.1*amount*warm),tone*(1-1.4*amount*warm)],-1)


class Bench:
    """A sheet of pixels measured in centimetres, with its own dice."""
    def __init__(self,shape,wide,high,seed):
        rows,cols=shape
        self.shape=shape
        self.wide,self.high=wide,high
        self.cm=(high/rows,wide/cols)
        self.rand=np.random.default_rng(seed)
        self.seed=seed*100000
        self.y=np.repeat(((np.arange(rows)+.5)*self.cm[0])[:,None],cols,1).astype(np.float32)
        self.x=np.repeat(((np.arange(cols)+.5)*self.cm[1])[None,:],rows,0).astype(np.float32)

    def noise(self,up,along):
        """Seamless noise. The two sizes are blur radii in cm."""
        self.seed+=1
        return field(self.shape,(up/self.cm[0],along/self.cm[1]),self.seed)


class Grid(Bench):
    """A band divided into prints. px and py are measured from the middle of each."""
    def __init__(self,L,seed):
        wide,high=L['unit']
        super().__init__((L['px'],SIZE),wide*L['cols'],high*L['rows'],seed)
        self.deck=(L['rows'],L['cols'])
        self.row=np.arange(L['px'])[:,None]*L['rows']//L['px']
        self.col=np.arange(SIZE)[None,:]*L['cols']//SIZE
        self.px=(self.x-(self.col+.5)*wide).astype(np.float32)
        self.py=(self.y-(self.row+.5)*high).astype(np.float32)
        self.rim=np.minimum(wide/2-np.abs(self.px),high/2-np.abs(self.py))
        # 0 along the edges of a print, where all of them have to be alike.
        self.still=ease(.1,.45,self.rim)

    def each(self,low,high):
        """One number for every print, spread evenly."""
        return (low+(high-low)*self.rand.random(self.deck)).astype(np.float32)[self.row,self.col]

    def deal(self,spread):
        """One number for every print, around zero."""
        return (spread*np.clip(self.rand.standard_normal(self.deck),-2,2)).astype(np.float32)[self.row,self.col]

    def area(self,r,c):
        high,wide=self.shape[0]//self.deck[0],SIZE//self.deck[1]
        return np.s_[r*high:(r+1)*high,c*wide:(c+1)*wide]


def develop(L,bench,h,tone,joint=None,slope=1.):
    """Turn a relief in cm, 0 at the outer face, into the eight channels of a band."""
    cy,cx=bench.cm
    joint=np.zeros(h.shape,np.float32) if joint is None else np.clip(joint,0,1)
    # How far a point lies below what surrounds it, close by and further off.
    tight=soften(h,(.8/cy,.8/cx))-h
    broad=soften(h,(3./cy,3./cx))-h
    cavity=np.clip(1-np.clip(.9*tight,0,.6)-np.clip(.32*broad,0,.3),.08,1)
    dx=slope*(np.roll(h,-1,1)-np.roll(h,1,1))/(2*cx)
    dy=slope*(np.roll(h,-1,0)-np.roll(h,1,0))/(2*cy)
    # A cliff in a height map has no use for its last few degrees, and mips average
    # better without them.
    calm=1/np.sqrt(1+(dx*dx+dy*dy)/1.3)
    dx,dy=dx*calm,dy*calm
    length=np.sqrt(1+dx*dx+dy*dy)
    nx,ny=-dx/length,-dy/length
    relief=np.stack([.5+.5*(nx-nx.mean()),.5+.5*(ny-ny.mean()),1+h/(L['depth'] or 1.),cavity],-1)
    # Dirt settles in hollows and hands polish the edges.
    tone=np.maximum(tone*(1-.5*(1-cavity)+.14*np.clip(-1.6*tight,0,.6))[...,None],.05)
    face=(1-joint)[...,None]
    tone=tone*(face.sum((0,1))/(tone*face).sum((0,1)))
    pigment=np.concatenate([.5*tone,(.1+.8*joint)[...,None]],-1)
    eight=lambda a:np.clip(a*255+.5,0,255).astype(np.uint8)
    return eight(relief),eight(pigment),float(joint.mean())


def wood(b,pitch,knots):
    """Figured grain along x. Returns relief in cm and a tone around 0."""
    y=b.y.copy()
    core=np.zeros(b.shape,np.float32)
    ring=np.zeros(b.shape,np.float32)
    for _ in range(knots):
        long,wide=b.rand.uniform(2.6,6.),b.rand.uniform(1.1,2.3)
        dx=wrap(b.x-b.rand.random()*b.wide,b.wide)
        dy=wrap(b.y-b.rand.random()*b.high,b.high)
        # The grain parts in front of a knot and closes again behind it.
        y-=dy*.86*np.exp(-.5*((dx/(2.3*long))**2+(dy/(1.5*wide))**2))
        q=np.hypot(dx/long,dy/wide)
        inside=ease(1.05,.72,q)
        core=np.maximum(core,inside)
        ring=np.where(inside>0,.5+.5*np.cos(2*np.pi*q*2.4),ring)
    t=y/pitch+.55*b.noise(3.4,55.)+.16*b.noise(1.,16.)
    line=(.5+.5*np.cos(2*np.pi*t))**4
    fine=(.5+.5*np.cos(2*np.pi*(3*t+.25*b.noise(.6,10.))))**2
    fibre=b.noise(.10,6.)
    relief=(1-core)*(-.11*line-.035*fine)+.024*fibre-core*(.03+.06*ring)
    tone=(1-core)*(-.15*line-.05*fine)+.035*fibre+.045*b.noise(4.,60.)-core*(.16+.12*ring)
    return relief,tone


def plaster(L):
    b=Bench((L['px'],SIZE),1024.,128.,1)
    cy,cx=b.cm
    rand=b.rand
    h=.20*b.noise(8.,11.)+.07*b.noise(2.6,3.4)
    tone=.053*b.noise(12.,18.)
    # Sweeps of the float. Each one flattens what it crosses and leaves a lip.
    for _ in range(1500):
        long,half=rand.uniform(12,30),rand.uniform(2.6,6.5)
        angle,bow=rand.normal(0,.45),rand.uniform(-.014,.014)
        ny,nx=int((long+half+2)/cy),int((long+half+2)/cx)
        iy=(rand.integers(b.shape[0])+np.arange(-ny,ny+1))%b.shape[0]
        ix=(rand.integers(SIZE)+np.arange(-nx,nx+1))%SIZE
        y,x=(np.arange(-ny,ny+1)*cy)[:,None],(np.arange(-nx,nx+1)*cx)[None,:]
        s=x*np.cos(angle)+y*np.sin(angle)
        t=y*np.cos(angle)-x*np.sin(angle)-bow*s*s
        on=ease(long,long-5,np.abs(s))
        pad=on*ease(half,half*.7,np.abs(t))
        spot=np.ix_(iy,ix)
        h[spot]+=pad*(rand.normal(0,.05)-.55*h[spot])+.14*on*np.exp(-((t-half)/.7)**2)
        tone[spot]+=pad*rand.normal(0,.044)
    pits=ease(2.3,3.,b.noise(.3,.3))
    worn=ease(1.6,1.85,b.noise(11.,14.)+.14*b.noise(1.,1.2))
    crack=ease(.02,.005,np.abs(b.noise(9.,13.)))*ease(.9,1.6,b.noise(24.,34.))
    h+=.018*b.noise(.2,.2)+.03*b.noise(.55,.6)-.16*pits-.2*worn-.2*crack
    tone+=.022*b.noise(20.,1.5)+.03*b.noise(1.6,2.)-.09*worn-.2*crack-.08*pits
    # Sand pressed into the lime. Retain islands of pale trowelled paint
    # in the shade as well as the fine normal response in direct light.
    floated=b.noise(3.5,8.)+.47*b.noise(.65,.73)
    grit=ease(.85,1.41,floated)
    brush=.046*b.noise(2.6,6.)+.037*b.noise(.8,1.1)
    h+=brush+.073*grit-.17*worn
    tone+=.051*grit+.68*brush-.05*worn
    h-=np.percentile(h,99.5)
    return develop(L,b,h,tint(1+tone,.6*b.noise(15.,22.)+.8*worn,.022),slope=1.5)


def brick(L):
    g=Grid(L,2)
    w,h=L['unit']
    lean=g.each(-.02,.02)
    x=g.px+g.each(-.2,.2)+lean*g.py
    y=g.py+g.each(-.14,.14)-lean*g.px
    d=slab(x,y,w/2-.78-g.each(0,.25),h/2-.78-g.each(0,.2),g.each(.5,1.4))
    d=d+.09*g.noise(.55,.55)+.12*g.noise(1.9,1.9)
    # A third have lost a corner.
    end,side=np.sign(g.each(-1,1)),np.sign(g.each(-1,1))
    bite=g.each(-4.4,2.3)-np.hypot(x-end*(w/2-.9),y-side*(h/2-.9))+.22*g.noise(.6,.6)
    d=np.maximum(d,bite)
    pits=ease(2.1,2.9,g.noise(.28,.3))
    face=g.each(-.34,0)+g.each(-.012,.012)*x+g.each(-.02,.02)*y
    face=face+.07*g.noise(2.4,2.8)+.035*g.noise(.5,.6)+.014*g.noise(.2,.2)-.3*pits
    bed=-1.08+g.still*(.05*g.noise(.35,.35)+.06*g.noise(1.2,1.6))
    lip=(1-(1-np.clip(-d/g.each(.75,1.25),0,1))**2.3)*g.still
    burnt=(g.each(0,1)<.09).astype(np.float32)
    tone=1+g.deal(.1)+.05*g.noise(2.,2.4)+.04*g.noise(.4,.5)-.12*pits-.3*burnt
    warm=g.deal(.6)+.35*g.noise(3.,4.)-burnt
    return develop(L,g,bed+(face-bed)*lip,tint(tone,warm,.045),1-ease(-.04,.3,-d)*g.still)


def ashlar(L):
    g=Grid(L,3)
    w,h=L['unit']
    # Some prints are one long block and some are a pair.
    cut=np.where(g.each(0,1)<.42,g.each(.36,.64),1.)
    left=g.px/w+.5<cut
    middle=np.where(left,cut/2,(1+cut)/2)-.5
    half=np.where(left,cut/2,(1-cut)/2)*w
    pick=lambda low,high:np.where(left,g.each(low,high),g.each(low,high))
    lean=pick(-.006,.006)
    x=g.px-middle*w+lean*g.py
    y=g.py-lean*(g.px-middle*w)
    d=slab(x,y,half-pick(.5,.72),h/2-pick(.5,.72),pick(.5,1.5))
    d=d+.10*g.noise(.9,1.)+.10*g.noise(3.4,4.)+.7*np.maximum(g.noise(1.5,1.7)-1.35,0)
    lip=(1-(1-np.clip(-d/pick(1.5,2.4),0,1))**1.9)*g.still
    # The mason draws a smooth margin first and works the middle with a chisel.
    inner=ease(2.6,4.4,-d)
    angle=pick(-.6,.6)+np.where(pick(0,1)<.5,np.pi/2,0)
    comb=(x*np.cos(angle)+y*np.sin(angle))/1.55+.22*g.noise(1.4,1.8)
    tooled=(.5+.5*np.sin(2*np.pi*comb))*ease(.3,.6,pick(0,1))*ease(-1.,.6,g.noise(4.,5.))
    pits=ease(2.2,3.,g.noise(.4,.45))
    face=pick(-.28,-.12)+pick(-.004,.004)*x+pick(-.007,.007)*y+inner*(pick(0,.16)-.085*tooled)
    face=face+.10*g.noise(5.,6.)+.06*g.noise(1.5,1.7)+.022*g.noise(.35,.4)-.28*pits
    bed=-1.28+g.still*.05*g.noise(.5,.5)
    shade=np.where(left,g.deal(.075),g.deal(.075))
    tone=1+shade+.045*g.noise(4.,5.)+.035*g.noise(.8,.9)-.04*tooled*inner-.1*pits+.02*g.noise(14.,1.)
    warm=np.where(left,g.deal(.6),g.deal(.6))+.45*g.noise(6.,8.)
    return develop(L,g,bed+(face-bed)*lip,tint(tone,warm,.03),1-ease(-.04,.4,-d)*g.still)


def stone(L):
    b=Bench((L['px'],SIZE),1024.,96.,4)
    count=1150
    box=np.array([b.high,b.wide])
    seeds=b.rand.random((count,2))*box
    spots=np.stack([b.y+.9*b.noise(2.5,2.5),b.x+.9*b.noise(2.5,2.5)],-1).reshape(-1,2)
    gap,near=cKDTree(seeds,boxsize=box).query(spots%box,k=2)
    gap,near=gap.reshape(*b.shape,2),near.reshape(*b.shape,2)
    lean=np.clip(b.rand.standard_normal((count,2)),-2,2)*.075
    level=np.clip(b.rand.standard_normal(count),-2,2)*.10
    shade=np.clip(b.rand.standard_normal(count),-2,2)
    # Each blow of the hammer leaves a flat. Two meet in a soft arris.
    flat=lambda i:level[i]+lean[i,0]*wrap(b.y-seeds[i,0],b.high)+lean[i,1]*wrap(b.x-seeds[i,1],b.wide)
    mine=.5+.5*ease(0,1.6,gap[...,1]-gap[...,0])
    pits=ease(2.1,2.9,b.noise(.34,.36))
    h=flat(near[...,0])*mine+flat(near[...,1])*(1-mine)
    h=h+.07*b.noise(3.,3.4)+.045*b.noise(.9,1.)+.018*b.noise(.26,.26)-.24*pits
    h=(h-np.percentile(h,99.5)).astype(np.float32)
    tone=1+.035*(shade[near[...,0]]*mine+shade[near[...,1]]*(1-mine))
    tone=tone+.05*b.noise(7.,9.)+.035*b.noise(1.2,1.3)+.03*b.noise(.3,.3)-.12*pits
    return develop(L,b,h,tint(tone.astype(np.float32),.6*b.noise(9.,12.),.03),slope=1.15)


# Ways to fill one print with slabs, as left, low, right and high.
PAVING=[
    [(0,0,1,1)],
    [(0,0,.38,.5),(0,.5,.38,1),(.38,0,1,1)],
    [(0,0,.5,1),(.5,0,1,1)],
    [(0,0,.62,1),(.62,0,1,.5),(.62,.5,1,1)],
    [(0,0,.42,1),(.42,0,1,.46),(.42,.46,1,1)],
    [(0,0,.34,1),(.34,0,.68,1),(.68,0,1,1)],
    [(0,0,1,.45),(0,.45,.55,1),(.55,.45,1,1)],
    [(0,0,.6,.5),(.6,0,1,.5),(0,.5,.35,1),(.35,.5,1,1)],
]


def flags(L):
    g=Grid(L,5)
    w,h=L['unit']
    rows,cols=g.deck
    d=np.full(g.shape,9.,np.float32)
    x,y=np.zeros(g.shape,np.float32),np.zeros(g.shape,np.float32)
    slabs=np.zeros(g.shape,int)
    count=0
    for r in range(rows):
        for c in range(cols):
            spot=g.area(r,c)
            for x0,y0,x1,y1 in PAVING[(3*r+c)%len(PAVING)]:
                lx,ly=g.px[spot]-((x0+x1)/2-.5)*w,g.py[spot]-((y0+y1)/2-.5)*h
                e=slab(lx,ly,(x1-x0)*w/2-.72,(y1-y0)*h/2-.72,g.rand.uniform(1.2,3.4))
                nearer=e<d[spot]
                for whole,part in ((d,e),(x,lx),(y,ly),(slabs,count)):
                    whole[spot]=np.where(nearer,part,whole[spot])
                count+=1
    pick=lambda low,high:(low+(high-low)*g.rand.random(count)).astype(np.float32)[slabs]
    d=d+.12*g.noise(1.,1.)+.16*g.noise(4.,4.)+.8*np.maximum(g.noise(1.7,1.7)-1.4,0)
    lip=(1-(1-np.clip(-d/pick(1.4,2.4),0,1))**2)*g.still
    # One slab in six has cracked right across under a cart.
    angle=pick(0,np.pi)
    split=np.abs(x*np.cos(angle)+y*np.sin(angle)+pick(-6,6)+.9*g.noise(2.4,2.4)+.25*g.noise(.6,.6))
    crack=ease(.34,.08,split)*(pick(0,1)<.17)
    pits=ease(2.1,2.9,g.noise(.4,.4))
    face=pick(-.26,-.04)+pick(-.004,.004)*x+pick(-.006,.006)*y-.10*ease(10.,24.,-d)
    face=face+.09*g.noise(8.,8.)+.055*g.noise(1.7,1.7)+.022*g.noise(.35,.35)-.26*pits-.5*crack
    bed=-1.18+g.still*(.07*g.noise(.4,.4)+.07*g.noise(1.6,1.6))
    tone=1+pick(-.13,.13)+.045*g.noise(5.,5.)+.035*g.noise(.7,.7)-.1*pits-.25*crack
    warm=pick(-1.2,1.2)+.4*g.noise(7.,7.)
    return develop(L,g,bed+(face-bed)*lip,tint(tone,warm,.03),1-ease(-.04,.4,-d)*g.still)


def boards(L):
    g=Grid(L,6)
    w,h=L['unit']
    rows,cols=g.deck
    grain,tone=np.zeros(g.shape,np.float32),np.zeros(g.shape,np.float32)
    for r in range(rows):
        for c in range(cols):
            one=Bench((g.shape[0]//rows,SIZE//cols),w,h,600+r*cols+c)
            grain[g.area(r,c)],tone[g.area(r,c)]=wood(one,one.rand.uniform(2.3,3.6),int(one.rand.integers(0,4)))
    x,y=g.px,g.py
    d=slab(x,y,w/2-.3,h/2-g.each(.3,.46),.45)+.04*g.noise(.5,9.)+.03*g.noise(.3,1.2)
    lip=(1-(1-np.clip(-d/.6,0,1))**2.2)*g.still
    nail=np.hypot(np.abs(x)-(w/2-5.2),np.abs(y)-(h/2-5.6))
    head=ease(.62,.45,nail)
    # Some boards have cupped and some lie a little proud.
    face=g.each(-.2,0)-.16*(y/(h/2))**2*g.each(-.4,1.)+g.each(-.006,.006)*y
    face=face+grain+.05*g.noise(3.,30.)-.16*ease(1.25,.5,nail)+.12*head
    bed=np.float32(-.86)
    end=ease(16.,0.,w/2-np.abs(x))
    tone=1+tone+g.deal(.075)-.1*end+.03*ease(h/2,2.,np.abs(y))-.5*head
    warm=g.deal(.7)+.3*g.noise(5.,40.)
    return develop(L,g,bed+(face-bed)*lip,tint(tone,warm,.035),1-ease(-.03,.26,-d)*g.still)


def timber(L):
    b=Bench((L['px'],SIZE),1024.,48.,7)
    rand=b.rand
    # 16 lines to the band, so that the figure closes on itself.
    grain,tone=wood(b,3.,26)
    hewn=-.16*np.abs(b.noise(4.2,8.))-.05*np.abs(b.noise(2.,4.))
    check=np.zeros(b.shape,np.float32)
    for _ in range(46):
        half,wide=rand.uniform(9,46),rand.uniform(.12,.28)
        dx=wrap(b.x-rand.random()*b.wide,b.wide)
        dy=wrap(b.y-rand.random()*b.high,b.high)-rand.uniform(.1,.5)*np.sin(dx*rand.uniform(.04,.11)+rand.uniform(0,6.3))
        room=wide*np.sqrt(np.clip(1-(dx/half)**2,0,1))
        check=np.maximum(check,np.where(room>.01,ease(1.2,.4,np.abs(dy)/np.maximum(room,.01)),0))
    h=hewn+grain-.5*check
    h=(h-np.percentile(h,99.5)).astype(np.float32)
    tone=1+tone-.42*check+.04*b.noise(3.,22.)
    return develop(L,b,h,tint(tone,.55*b.noise(6.,40.),.03),slope=1.15)


def endgrain(L):
    g=Grid(L,8)
    h,tone=np.zeros(g.shape,np.float32),np.ones(g.shape,np.float32)
    for c in range(g.deck[1]):
        b=Bench((L['px'],SIZE//L['cols']),*L['unit'],800+c)
        rand=b.rand
        x,y=b.x-b.wide/2-rand.uniform(-4,4),b.y-b.high/2-rand.uniform(-4,4)
        angle=np.arctan2(y,x)
        r=np.hypot(x,y)*(1+.05*np.sin(2*angle+rand.uniform(0,6.3))+.03*np.sin(5*angle+rand.uniform(0,6.3)))
        r=r+.22*b.noise(2.2,2.2)
        ring=(.5+.5*np.cos(2*np.pi*r/rand.uniform(1.05,1.5)))**2.5
        split=np.zeros(b.shape,np.float32)
        for _ in range(int(rand.integers(2,5))):
            aim,far=rand.uniform(-np.pi,np.pi),rand.uniform(7,17)
            out=np.cos(angle-aim)*np.hypot(x,y)
            off=np.abs(np.sin(angle-aim)*np.hypot(x,y)+.12*b.noise(1.4,1.4))
            split=np.maximum(split,ease(.6,1.4,out)*ease(far,far-2,out)*ease(1.3,.4,off/(.14+.025*np.maximum(out,0))))
        saw=np.sin(2*np.pi*(b.x*.9+b.y*.42)/1.1+.8*b.noise(3.,3.))
        h[g.area(0,c)]=-.08*ring+.018*saw-.45*split+.03*b.noise(.5,.5)
        tone[g.area(0,c)]=1-.13*ring-.4*split-.16*np.exp(-(r/7)**2)+.05*b.noise(3.,3.)+.06*ease(9,16,r)
    return develop(L,g,h-.03,tint(tone,.3*g.noise(4.,4.),.03))


def tiles(L):
    g=Grid(L,9)
    w,h=L['unit']
    x,up=g.px+g.each(-.25,.25),g.py+h/2
    # The tail is rounded, and it is the thick end. The head runs under the next course.
    tail=.35+g.each(0,.5)+g.each(2.,3.)*np.clip(np.abs(x)/(w/2-.3),0,1)**3
    low=up-tail+.07*g.noise(.6,.7)
    side=w/2-.32-np.abs(x)+.05*g.noise(1.2,.5)
    lip=(1-(1-np.clip(low/1.25,0,1))**2.3)*(1-(1-np.clip(side/.75,0,1))**2)*g.still
    face=g.each(-.2,0)-.9*up/h-.24*(x/(w/2))**2*g.each(.2,1.)+g.each(-.012,.012)*x
    face=face+.05*g.noise(1.8,2.2)+.02*g.noise(.35,.35)
    bed=np.float32(-1.36)
    tone=1+g.deal(.11)+.04*g.noise(5.,.8)+.04*g.noise(1.6,2.)-.34*ease(h*.7,h,up)
    warm=g.deal(.7)+.3*g.noise(3.,3.)
    joint=1-ease(0,.4,np.minimum(low,side))*g.still
    return develop(L,g,bed+(face-bed)*lip,tint(tone,warm,.04),joint)


def thatch(L):
    b=Bench((L['px'],SIZE),1024.,44.,10)
    def comb(a,lean):
        # A course has a cut edge below and lies under the next, so it need not close.
        return np.stack([np.roll(line,int(round(lean*i))) for i,line in enumerate(a)])
    straw=np.maximum.reduce([comb(b.noise(6.,.30),.22),comb(b.noise(5.,.26),-.20),b.noise(8.,.34)])
    straw=(straw-straw.mean())/straw.std()
    clump=b.noise(14.,3.2)
    # Blurred over far more than the band is high, noise only varies along it.
    hem=np.maximum(1.5+.5*b.noise(400.,1.6)+.4*b.noise(400.,.45),.4)
    low=b.y-hem
    lip=1-(1-np.clip(low/1.7,0,1))**2
    still=ease(b.high,b.high-.9,b.y)
    face=-.12-1.45*b.y/b.high+.15*straw+.16*clump
    bed=np.float32(-1.86)
    tone=1+.15*straw+.06*clump+.05*b.noise(20.,30.)-.38*ease(b.high*.78,b.high,b.y)
    tone=tone+.12*np.exp(-np.abs(low-1.4)/2.2)
    joint=1-ease(0,.7,low)*still
    return develop(L,b,bed+(face-bed)*lip*still,tint(tone,.5*straw+.5*clump,.03),joint)


def mosaic(L):
    g=Grid(L,11)
    w,h=L['unit']
    d=slab(g.px+g.each(-.06,.06),g.py+g.each(-.06,.06),w/2-.3,h/2-.3,g.each(.25,.6))+.035*g.noise(.6,.6)
    lip=(1-(1-np.clip(-d/.55,0,1))**2.4)*g.still
    # No two were set quite flat, which is what makes a glazed wall glitter.
    face=g.each(-.05,0)+g.deal(.014)*g.px+g.deal(.014)*g.py+.016*g.noise(1.3,1.3)
    bed=np.float32(-.3)
    tone=1+g.deal(.1)+.05*g.noise(1.6,1.6)-.14*np.exp(-np.maximum(-d,0)/.8)
    return develop(L,g,bed+(face-bed)*lip,tint(tone,g.deal(.7),.035),1-ease(-.02,.2,-d)*g.still)


PAINTERS=dict(Plaster=plaster,Brick=brick,Ashlar=ashlar,Stone=stone,Flags=flags,Boards=boards,Timber=timber,
              EndGrain=endgrain,Tiles=tiles,Thatch=thatch,Mosaic=mosaic)


def catalogue(done):
    """The table that the material reads, in the order of ESkin."""
    plain=surface('Plain',64,1,1,(64.,64.),0.,1.,gain=(0.,0.))
    rows=[dict(plain,top=GUTTER,cover=0.)]+done
    by_name={row['name']:row for row in rows}
    for entry in BORROWED:
        change={k:v for k,v in entry.items() if k!='source'}
        rows.append(dict(by_name[entry['source']],**change))
    return rows


def paint():
    OUT.mkdir(parents=True,exist_ok=True)
    relief=np.empty((SIZE,SIZE,4),np.uint8)
    pigment=np.empty((SIZE,SIZE,4),np.uint8)
    relief[:]=(128,128,255,255)
    pigment[:]=(128,128,128,26)
    done=[]
    top=GUTTER
    for L in SURFACES:
        start=time.time()
        a,b,cover=PAINTERS[L['name']](L)
        # A band meets a different material above and below. Its own rows go on past
        # both edges so that filtering never reaches the neighbour.
        rows=np.arange(-GUTTER,L['px']+GUTTER)%L['px']
        end=top+L['px']+GUTTER
        if end>SIZE:raise ValueError('The bands do not fit')
        relief[top-GUTTER:end],pigment[top-GUTTER:end]=a[rows],b[rows]
        done.append(dict(L,top=top,cover=round(cover,4)))
        print('%-9s rows %4d to %4d  joints %4.1f%%  %.1f s'%(L['name'],top,top+L['px'],100*cover,time.time()-start))
        top=end+GUTTER
    maps={}
    for stem,image in (('MasonryRelief',relief),('MasonryPigment',pigment)):
        file=OUT/(stem+'.png')
        Image.fromarray(image).save(file)
        maps[stem]=hashlib.sha256(file.read_bytes()).hexdigest()
    table=dict(size=SIZE,gutter=GUTTER,maps=maps,surfaces=catalogue(done))
    (OUT/'Masonry.json').write_text(json.dumps(table,indent=1)+'\n')


def load():
    table=json.loads((OUT/'Masonry.json').read_text())
    images=[]
    for stem in ('MasonryRelief','MasonryPigment'):
        file=OUT/(stem+'.png')
        if hashlib.sha256(file.read_bytes()).hexdigest()!=table['maps'][stem]:
            raise ValueError(stem+'.png does not belong to Masonry.json')
        with Image.open(file) as image:
            if image.mode!='RGBA' or image.size!=(SIZE,SIZE):raise ValueError(stem+' has the wrong form')
            images.append(np.array(image))
    return table,images[0],images[1]


def check(table,relief,pigment):
    """Test what the shader relies on. Raises on the first surface that breaks it."""
    if any(s['depth']<=0 for s in table['surfaces'][1:]):raise ValueError('A finish has no physical depth')
    if min(relief[...,3].min(),pigment[...,3].min())<8:raise ValueError('Alpha reaches zero')
    for s in table['surfaces'][1:1+len(SURFACES)]:
        name,top,px=s['name'],s['top'],s['px']
        cut,dye=relief[top:top+px]/255.,pigment[top:top+px]/255.
        for image in (relief,pigment):
            if (image[top-GUTTER:top]!=image[top+px-GUTTER:top+px]).any() or \
               (image[top+px:top+px+GUTTER]!=image[top:top+GUTTER]).any():
                raise ValueError(name+' does not close on itself')
        joint=np.clip((dye[...,3]-.1)*1.25,0,1)
        mean=(2*dye[...,:3]*(1-joint)[...,None]).sum((0,1))/(1-joint).sum()
        if np.abs(mean-1).max()>.02:raise ValueError('%s shifts the paint by %s'%(name,mean))
        if abs(joint.mean()-s['cover'])>.01:raise ValueError(name+' has the wrong share of joints')
        flat=np.abs(cut[...,:2].mean((0,1))-.5).max()
        if flat>.006:raise ValueError('%s leans by %.3f'%(name,flat))
        # A slope that rises along +u must turn its normal towards -u.
        turn=[np.corrcoef((np.roll(cut[...,2],1,k)-np.roll(cut[...,2],-1,k)).ravel(),cut[...,1-k].ravel())[0,1] for k in (1,0)]
        if min(turn)<.35:raise ValueError('%s has a normal that does not follow its height, %s'%(name,turn))
        loose=0.
        if s['joint'][0]!=1. or s['lifts']==0 and name!='EndGrain':
            high,wide=px//s['rows'],SIZE//s['cols']
            edges=[joint[::high],joint[high-1::high]]
            if s['lifts']==0:edges+=[joint[:,::wide],joint[:,wide-1::wide]]
            loose=1-min(float(e.min()) for e in edges)
            if loose>.25:raise ValueError('%s has prints that do not meet, %.2f'%(name,loose))
        print('%-9s normal follows height %.2f %.2f  contrast %.3f  loosest edge %.2f'%(
            name,turn[0],turn[1],dye[...,:3].std()*2,loose))
    # The sorter turns centimetres into prints with its own copy of the sizes.
    text=SORTER.read_text() if SORTER.exists() else ''
    lines=re.findall(r'\{TEXT\("(\w+)"\),([\d.]+),([\d.]+)\}',text)
    if not lines:
        print('NightFacade.cpp has no surfaces yet, sizes were not compared')
        return
    ours=[(s['name'],float(s['unit'][0]),float(s['unit'][1])) for s in table['surfaces']]
    theirs=[(name,float(a),float(b)) for name,a,b in lines]
    if ours!=theirs:raise ValueError('NightFacade.cpp disagrees. Maps %s, code %s'%(ours,theirs))
    print('NightFacade.cpp agrees on %d surfaces'%len(ours))


# Lit swatches -----------------------------------------------------------------
# The same arithmetic as Masonry.ush, so that a mistake in the maps, the prints or
# the joints can be seen without opening the editor. Paint is sRGB with a finish.
PAINTS=dict(Plaster=(0xf2cd9e,.93),Brick=(0x9a4a3c,.86),Ashlar=(0xe4b26a,.88),Stone=(0x7b779b,.88),Flags=(0x8d86a0,.88),
            Boards=(0xa25f3c,.8),Timber=(0x5d303c,.78),EndGrain=(0xf0bd86,.85),Tiles=(0xc8482f,.66),Thatch=(0xe8b74e,.86),
            Mosaic=(0x27a9b5,.28),Planks=(0x9c5637,.8),Fired=(0x1f9986,.55))


def fetch(image,x,y):
    x,y=x*SIZE-.5,y*SIZE-.5
    x0,y0=np.floor(x).astype(int),np.floor(y).astype(int)
    fx,fy=(x-x0)[...,None],(y-y0)[...,None]
    at=lambda j,i:image[(y0+j)%SIZE,(x0+i)%SIZE]/255.
    return (at(0,0)*(1-fx)+at(0,1)*fx)*(1-fy)+(at(1,0)*(1-fx)+at(1,1)*fx)*fy


def swatch(index,s,relief,pigment,wide=440,high=300,px=4):
    frac=lambda a:a-np.floor(a)
    def draw(a):
        a=frac(a*.1031)
        a=a*(a+33.33)
        return frac(a*(a+a))
    v,u=np.mgrid[0:high*px,0:wide*px].astype(np.float64)
    u,v=(u+.5)/px/s['unit'][0]+3.2,(v+.5)/px/s['unit'][1]+1.1
    cols,rows=s['cols'],s['rows']
    row=np.floor(v)
    rank=row%64
    luck=draw(rank+17*index+1)
    x=u+s['bond'][0]*rank+s['bond'][1]*luck
    base,cell=s['top']/SIZE,s['px']/rows/SIZE
    turn=1.
    ax,ay=x/cols+luck,base+(v-row)*cell
    if not s['lifts']:
        col=np.floor(x)
        node=np.stack([col%64+3,rank+17*index+1,col%64+3],-1)
        roll=frac(node*[.1031,.1030,.0973])
        roll=roll+(roll*(roll[...,[1,0,2]]+33.33)).sum(-1,keepdims=True)
        roll=frac((roll[...,[0,0,1]]+roll[...,[1,2,2]])*roll[...,[2,1,0]])
        turn=np.where(roll[...,2]<.5,-1.,1.)
        ax=(np.floor(roll[...,0]*cols)+.5+(x-col-.5)*turn)/cols
        ay=base+(np.floor(roll[...,1]*rows)+v-row)*cell
    cut,dye=fetch(relief,ax,ay),fetch(pigment,ax,ay)
    if s['lifts']==2:
        rise=v-row
        blend=(.5-.5*ease(0,.16,np.minimum(rise,1-rise)))[...,None]
        other=draw((rank+np.where(rise<.5,-1,1))%64+17*index+1)
        cut=cut*(1-blend)+fetch(relief,u/cols+other,ay)*blend
        dye=dye*(1-blend)+fetch(pigment,u/cols+other,ay)*blend
        gain=1/np.sqrt(blend**2+(1-blend)**2)
        cut[...,:2]=.5+(cut[...,:2]-.5)*gain
        dye[...,:3]=.5+(dye[...,:3]-.5)*gain
    n=(cut[...,:2]*2-1)*np.stack([np.broadcast_to(turn,u.shape),np.ones(u.shape)],-1)*s['gain'][0]
    joint=np.clip((dye[...,3:]-.1)*1.25,0,1)
    shade,grout=s['joint']
    hue,rough=PAINTS[s['name']]
    color=(np.array([hue>>16,(hue>>8)&255,hue&255])/255.)**2.2
    luma=color@[.2126,.7152,.0722]
    fill=color*shade*(1-grout)+(luma*shade*np.array([1.05,1.,.93])+.03)*grout
    face=np.maximum(color+(color-fill)*.7*s['cover']/(1-s['cover']),color*.3)
    tone=face*(1+(2*dye[...,:3]-1)*s['gain'][1])*(1-joint)+fill*joint
    nz=np.sqrt(np.clip(1-(n**2).sum(-1),.1,1))
    sun=np.array([.46,.50,.73])
    lit=np.clip(n[...,0]*sun[0]+n[...,1]*sun[1]+nz*sun[2],0,None)[...,None]
    half=(sun+[0,0,1])/np.linalg.norm(sun+[0,0,1])
    shine=np.clip(n[...,0]*half[0]+n[...,1]*half[1]+nz*half[2],0,1)[...,None]**(2/max(rough,.2)**4)
    image=tone*(.30*cut[...,3:]+1.05*lit)+.05/max(rough,.2)**2*shine*lit
    SWATCHES.mkdir(parents=True,exist_ok=True)
    Image.fromarray((np.clip(image[::-1],0,1)**(1/2.2)*255+.5).astype(np.uint8)).save(SWATCHES/(s['name']+'.png'))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--check',action='store_true',help='test the maps on disk and leave them alone')
    if not parser.parse_args().check:paint()
    table,relief,pigment=load()
    check(table,relief,pigment)
    for index,s in enumerate(table['surfaces']):
        if index:swatch(index,s,relief,pigment)
    print('Swatches in',SWATCHES)
