"""Render the field recording mix for all twenty surfaces, including long slides.

python Tools/Sound/recorded.py --fetch
NIGHT_ART=sounds.py bash Tools/ue.sh assets -NightRecordedAudio
python Tools/Sound/recorded.py --packages

See Docs/Sound.md and field_sources.tsv for the CC0 libraries and file digests.
The compiled game plays SoundWaves. No downloads or processing take place at runtime.
"""
import argparse
import hashlib
import math
import subprocess
import warnings
from functools import lru_cache
from pathlib import Path
from urllib.request import urlopen

import numpy as np
from scipy import signal
from scipy.io import wavfile

PROJECT=Path(__file__).resolve().parents[2]
SOURCE=PROJECT/'Saved/FieldSources'
OUTPUT=PROJECT/'Saved/AudioSource'
MANIFEST=Path(__file__).with_name('field_sources.tsv')
BASE='https://raw.githubusercontent.com/rowink/CC0-Sounds-Web/main/public/sounds/'


def prepare(folder,fetch):
    """Pin the exact contact takes even if the catalogue gets reorganised."""
    for row in MANIFEST.read_text().splitlines():
        digest,relative=row.split('\t')
        if '..' in relative or not relative.endswith(('.wav','.ogg')):
            raise ValueError(relative)
        path=folder/Path(relative).name
        if not path.exists():
            if not fetch:
                raise FileNotFoundError(f'{path} missing, run with --fetch')
            with urlopen(BASE+relative,timeout=30) as response:
                data=response.read(8*1024*1024)
            if hashlib.sha256(data).hexdigest()!=digest:
                raise ValueError(f'Unexpected download for {path.name}')
            path.parent.mkdir(parents=True,exist_ok=True)
            path.write_bytes(data)
        elif hashlib.sha256(path.read_bytes()).hexdigest()!=digest:
            raise ValueError(f'Unexpected recording {path.name}')


RATE=48000
GROUND="Soil Frost Leaf Sand Salt Bog Deck Tile Grass Trail Surf Wade Stone Pave Stair Steps Steel Glass Cloth Thatch".split()
SHOES="Heel Sole Nail Pad Shell Prong Curl".split()
HARD=set("Salt Deck Tile Trail Stone Pave Stair Steps Steel Glass".split())
def n(t):return round(t*RATE)
def clock(s):return np.arange(n(s))/RATE
def s_curve(x):
    x=np.clip(x,0,1)
    return x*x*(3.-2.*x)
def fades(x,a=.001,b=.008):
    y=x.copy()
    if a:y[:n(a)]*=s_curve(np.linspace(0,1,min(len(y),n(a))))
    if b:y[-n(b):]*=s_curve(np.linspace(1,0,min(len(y),n(b))))
    return y
def band(x,lo,hi,order=2):
    if not lo and not hi:return x
    sos=signal.butter(order,[lo,hi] if lo and hi else lo or hi,btype='band' if lo and hi else 'high' if lo else 'low',fs=RATE,output='sos')
    return signal.sosfilt(sos,x)
def rms(x):return np.sqrt(np.mean(x*x))
def unit(x):
    return x/max(rms(x),1e-9)
def lay(buf,item,start=0.,level=1.):
    pos=n(start)
    h=max(0,-pos);b=max(pos,0)
    size=min(len(buf)-b,len(item)-h)
    if size>0:buf[b:b+size]+=item[h:h+size]*level
def rate(x,ratio):
    v=round(1000*ratio)
    d=math.gcd(v,1000)
    return signal.resample_poly(x,1000//d,v//d)
def pressure(x):
    # Spectral weight calibrated near 500 Hz to avoid overlevelled sub bass.
    a=band(x,56.,9700.)
    b=band(x,880.,6300.)
    return np.sqrt((a@a+.9*(b@b))/RATE)
def mix(x,e):
    return x*(e/max(pressure(x),1e-10))
def loop(x,d=.43):
    a=n(d)
    w=np.linspace(0,np.pi*.5,a)
    x=x.copy()
    x[-a:]=x[-a:]*np.cos(w)+x[:a]*np.sin(w)
    return x[a:]
def write(key,x,target=None,repeat=False):
    y=np.nan_to_num(x)
    if not repeat:y=fades(y,.0007,.015)
    if target is not None:y=mix(y,target)
    for i in range(3):
        if np.max(abs(y))<.9:break
        y=.94*np.tanh(y/.94)
        if target is not None:y=mix(y,target)
    if max(abs(y.min()),y.max())>.97:y=y*.95/np.max(abs(y))
    wavfile.write(OUTPUT/(key+'.wav'),RATE,np.rint(y*32767.).astype('<i2'))
@lru_cache(None)
def read(path):
    with warnings.catch_warnings():
        warnings.simplefilter("ignore")
        sr,y=wavfile.read(path)
    y=y.astype(float)/max(1.,2**(8*y.dtype.itemsize-1) if y.dtype.kind=='i' else 1.)
    if y.ndim==2:y=y.mean(1)
    if sr!=RATE:
        g=math.gcd(sr,RATE)
        y=signal.resample_poly(y,RATE//g,sr//g)
    return y
def prng(key):
    return np.random.default_rng(int(hashlib.sha256(key.encode()).hexdigest()[:8],16))

# bed, material, shift, blend, lowpass. Keep the grain of actual field contacts.
SOURCES={
 'Soil':('DirtyGround','Gravel',.93,.12,6900),
 'Frost':('Snow','Snow_Hard',.95,.25,7900),
 'Leaf':('Leaves','Grass',1.02,.22,9900),
 'Sand':('Sand','snow',.88,.13,6500),
 'Salt':('Snow_Hard','Rock',1.12,.25,9700),
 'Bog':('Mud','WaterV1',.90,.23,8100),
 'Deck':('Wood','wood',.88,.34,6700),
 'Tile':('Tile','Rock',1.04,.19,7300),
 'Grass':('Grass','grass',.95,.16,7900),
 'Trail':('Gravel','DirtyGround',.93,.19,8100),
 'Surf':('Sand','WaterV1',1.08,.57,8100),
 'Wade':('WaterV1','splash',1.04,.32,8500),
 'Stone':('Rock','Gravel',.93,.17,7100),
 'Pave':('concrete','Tile',.88,.38,6200),
 'Stair':('Wood','impactPlank_medium',1.12,.35,7300),
 'Steps':('Tile','concrete',.83,.34,6200),
 'Steel':('MetalV1','MetalV2',1.04,.38,8300),
 'Glass':('Tile','impactGlass_light',1.16,.12,9600),
 'Cloth':('carpet','cloth',.88,.25,3900),
 'Thatch':('Leaves','wood',.82,.34,7200),
}
@lru_cache(None)
def grab(name,i,walk=False):
    if name[0].isupper():
        group=name+('_Walk' if walk else '_Run')
        if name=='Grass' and walk:group='Walk_Grass_Mono'
        if name=='WaterV1':group='WaterV1_Walk'
        files=sorted(SOURCE.glob('Footsteps_'+group+'_*.wav'))
        return read(files[i%len(files)])
    if name=='rpg':key=f'footstep{i%10:02}'
    elif name.startswith('impact'):key=f'{name}_{i%3:03}'
    elif name=='splash':key=f'splash_{i%5+1:02}'
    elif name=='cloth': key=f'cloth{i%4+1}'
    else:key=f'footstep_{name}_{i%5:03}'
    data=subprocess.check_output(['ffmpeg','-v','error','-nostdin','-i',str(SOURCE/(key+'.ogg')),
                                  '-ar',str(RATE),'-ac','1','-f','f32le','-'])
    return np.frombuffer(data,dtype='<f4').astype(float)
def clean(x):
    y=band(x,40,14000,2)
    e=np.sqrt(np.mean(y[:len(y)//96*96].reshape(-1,96)**2,axis=1))
    cut=max(0,np.flatnonzero(e>np.max(e)*.104)[0]*96-n(.007))
    return fades(y[cut:],.0015,.010)
def take(name,i,ratio=1.,walk=False):
    y=clean(grab(name,i,walk))
    y=y[:n(.59)]
    return rate(y,ratio)
def step(name,i,walk=False):
    a,b,k,w,top=SOURCES[name]
    speed=k*[.99,1.014,1.01,.975,1.021][i]
    y=clock(.46 if walk else .411)*0.
    main=take(a,i,speed,walk)
    sec=take(b,i+2,speed*.97,walk)
    # Align the onset rather than the largest crackle. Keep early scuffs.
    lay(y,mix(main,1.),.002)
    lay(y,mix(sec,1.),(.029,.011,.023,.009,.016)[i],w)
    t=np.arange(len(y))/RATE
    y=y*(1-s_curve((t-(.21 if walk else .158))/.22))
    y=band(y,58,top,3)
    if name in HARD:
        # Floor reflections at ankle height. Reuse the live take.
        dry=y.copy()
        for sec,gain in ((.013,.093),(.031,-.061),(.063,.042)):
            lay(y,dry,sec,gain)
    base=.061 if name not in ('Wade','Surf','Cloth','Frost') else {'Cloth':.046,'Frost':.064,'Wade':.069,'Surf':.067}[name]
    write(('Walk' if walk else '')+name+str(i),y,base*[1.,.935,1.04,.985,.95][i])
def shoe(name,i):
    a,r,h,extra,amount={'Heel':('Wood',.96,550,'rpg',.24),'Sole':('DirtyGround',.95,480,'carpet',.21),
        'Nail':('Tile',1.19,670,'wood',.17),'Pad':('carpet',1.09,450,'cloth',.18),
        'Shell':('MetalV2',.94,820,'impactGlass_light',.05),'Prong':('Rock',1.17,740,'Gravel',.23),
        'Curl':('Mud',.8,515,'WaterV1',.2)}[name]
    # Four carpet and cloth takes wrap together on the last soft paw.
    if name=='Pad' and i==4:
        r*=.964
    y=clock(.29)*0
    lay(y,mix(band(take(a,i+2,r),61,h),1),.004)
    lay(y,mix(band(take(extra,i+3,.88),225.,2800.),1),.015,amount)
    write(name+str(i),y,.026 if name not in ('Pad','Curl') else .022)
@lru_cache(None)
def fibre(source):
    pool=[]
    for i in range(5):
        a=clean(grab(source,i,i%2))
        if len(a)>n(.07):pool.append(a)
    return pool
def rub(source,rng,t,coarse,scale):
    # Overlap many little windows at low speeds. Every drawn window has
    # real texture. Reseed the position on each pass, not a repeating whoosh.
    pool=fibre(source)
    y=t*0
    at=-.18
    while at<t[-1]:
        src=pool[rng.integers(len(pool))]
        k=rng.uniform(.60,1.06)*scale
        dur=rng.uniform(.052,.19) if not coarse else rng.uniform(.012,.078)
        m=min(n(dur),int((len(src)-2)/k))
        left=rng.uniform(0,max(0,len(src)-m*k-1))
        idx=left+np.arange(m)*k
        idx0=idx.astype(int)
        z=src[idx0]+(src[idx0+1]-src[idx0])*(idx-idx0)
        window=np.hanning(m)
        z=z*window
        if rms(z)>.00015:
            lay(y,z/(rms(z)+.001),at,rng.uniform(.46,1.))
        at+=rng.uniform(.009,.034) if not coarse else rng.uniform(.024,.073)
    return y
def slide(name):
    a,b,k,w,top=SOURCES[name]
    rng=prng(name+'Slide')
    t=clock(5.8)
    cloth=unit(band(rub('cloth',rng,t,False,.88),110,3900))
    scrape=unit(band(rub(a,rng,t,False,k),250,min(6200,top)))
    trim=unit(band(rub(b,rng,t,True,k),470,min(7200,top)))
    weight=unit(band(rub('DirtyGround',rng,t,False,.89),61,349))
    # Vary knee pressure. More fine grit in shallow damp materials.
    v=rng.random(19)*.39+.72
    y=(cloth*.54+.74*scrape+trim*min(.28,.13+w*.5)+.36*weight)
    y*=np.interp(t,np.linspace(0,max(t),len(v)),v)
    y=band(y,88.,5250.,3)
    env=np.sqrt(np.maximum(1e-7,signal.fftconvolve(y*y,np.hanning(4081)/2040.,mode='same')))
    y=np.tanh(.37*y/(.56+.44*env))
    steady=loop(y[n(.81):],.63)
    head=y[:n(.925)].copy()
    t=np.arange(len(head))/RATE
    head=unit(head)*s_curve(t/.081)*(1-s_curve((t-.381)/.528))
    lay(head,mix(band(take('cloth',0,.89),82,4600),.37),.003)
    lay(head,mix(band(take(a,0,.78),62,4100),.215),.048)
    lay(head,mix(band(take('carpet',2,.74),72,432),.29),.066)
    head=np.tanh(.49*head)
    write('Slide'+name,head,.119)
    write('Glide'+name,steady,.26,True)


def landing(name,i):
    # A paired plant, slightly out of phase. A separate weight layer follows
    # character mass, and the materials follow the floor under the capsule.
    a,b,k,w,top=SOURCES[name]
    y=clock(.46)*0.
    for src,slot,ratio,when,gain in ((a,i,.91,.002,1.),(a,i+2,.82,.048,.64),(b,i+2,.79,.071,w+.18)):
        lay(y,mix(take(src,slot,k*ratio),gain),when)
    t=np.arange(len(y))/RATE
    y=band(y,62,top,3)*(1.-s_curve((t-.21)/.24))
    write(f'{name}Drop{i}',y,.084 if name in HARD else .071)


def weight(i):
    y=clock(.34)*0.
    lay(y,mix(band(take('DirtyGround',i,.71),54,290),1.),.001)
    lay(y,mix(band(take('carpet',i,.83),80,685),.32),.018)
    lay(y,mix(band(take('cloth',i,.96),172,3100),.057),.043)
    write(f'Weight{i}',y,.063)


def render():
    OUTPUT.mkdir(parents=True,exist_ok=True)
    for name in GROUND:
        for i in range(5):
            for walk in (False,True):
                step(name,i,walk)
        for i in range(3):
            landing(name,i)
        slide(name)
    for name in SHOES:
        for i in range(5):
            shoe(name,i)
    for i in range(3):
        weight(i)


def verify(packages):
    catalog={f'{prefix}{k}{i}':seconds for k in GROUND
             for prefix,seconds in (('',.411),('Walk',.46)) for i in range(5)}
    catalog.update({f'{k}{i}':.29 for k in SHOES for i in range(5)})
    catalog.update({f'{prefix}{k}':seconds for k in GROUND
                    for prefix,seconds in (('Glide',4.36),('Slide',.925))})
    catalog.update({f'{k}Drop{i}':.46 for k in GROUND for i in range(3)})
    catalog.update({f'Weight{i}':.34 for i in range(3)})
    copies={}
    for cue,seconds in catalog.items():
        path=OUTPUT/(cue+'.wav')
        sr,pcm=wavfile.read(path)
        if sr!=RATE or pcm.dtype!=np.int16 or pcm.shape!=(n(seconds),):
            raise ValueError(f'{cue} has unexpected channel count, rate or length')
        y=pcm.astype(float)/32768.
        if rms(y)<.002 or np.max(abs(y))>.975:
            raise ValueError(f'{cue} is silent or clipped')
        if cue.startswith('Glide') and abs(y[0]-y[-1])>max(.025,6*rms(np.diff(y))):
            raise ValueError(f'{cue} has a join that may click')
        digest=hashlib.md5(path.read_bytes(),usedforsecurity=False).hexdigest()
        if digest in copies:
            raise ValueError(f'{cue} duplicates {copies[digest]}')
        copies[digest]=cue
        if packages and digest.encode() not in (PROJECT/'Content/Sound'/(cue+'.uasset')).read_bytes():
            raise ValueError(f'Reimport {cue}')
    print('Verified',len(catalog),'distinct recordings on',len(GROUND),'surfaces',
          'with Unreal package stamps' if packages else '')


def main():
    global SOURCE,OUTPUT
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sources',type=Path,default=SOURCE)
    parser.add_argument('--output',type=Path,default=OUTPUT)
    mode=parser.add_mutually_exclusive_group()
    mode.add_argument('--fetch',action='store_true',help='Download missing CC0 source takes')
    mode.add_argument('--check',action='store_true',help='Check existing WAVs without rendering')
    mode.add_argument('--packages',action='store_true',help='Also check Unreal import stamps')
    args=parser.parse_args()
    SOURCE=args.sources
    OUTPUT=args.output
    if not (args.check or args.packages):
        prepare(SOURCE,args.fetch)
        render()
    verify(args.packages)


if __name__=='__main__':
    main()
