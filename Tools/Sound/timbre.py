"""Original PromptKnight instruments. Offline stereo bus and mono effects."""
from pathlib import Path
import wave,sys,json
from math import pi
import numpy as np
from scipy.signal import butter,sosfilt,fftconvolve
ROOT=Path(__file__).resolve().parents[2]
AUDIO=ROOT/'Saved'/'AudioSource'
RATE=48000
D=2*pi
tune=lambda note:440.*(2.**((note-69.)/12.))

def timeline(length):
    return np.arange(round(RATE*length))/RATE

def gate(t,up,down,tail=0.):
    z=(1-np.exp(-t/max(up,.000001)))*np.exp(-t/down)
    if tail:z*=np.clip((t[-1]-t)/tail,0.,1.)
    return z

def tone(t,hz,end=None,fall=.019,phase=0.):
    if end==None:end=hz
    return np.sin(D*(end*t+(hz-end)*fall*(-np.expm1(-t/fall)))+phase)

def noise(t,rng,low=0,high=0):
    x=rng.standard_normal(len(t))
    if low or high:
        mode='bandpass' if low and high else 'low' if high else 'high'
        w=[low,high] if low and high else low+high
        x=sosfilt(butter(2,w,mode,fs=RATE,output='sos'),x)
    return x/(np.std(x)+.00001)

def rail(f,n=1):
    return np.sin(f)+.22*np.sin(f*2.004)+.037*np.sin(f*2.999)+.05*np.sin(f*3.996*n)

def bell(note,duration=1.93,damp=.65):
    t=timeline(duration)
    f=D*t*tune(note)
    base=np.sin(f+.34*np.sin(f*2.02)*np.exp(-t*27))
    over=.26*np.sin(f*3.993)+.11*np.sin(f*5.7)+.12*np.sin(f*2.001)
    return (base+over*np.exp(-t*7.7)) * gate(t,.0028,damp,.31*duration)

def damped(note,duration=.75,rng=None):
    t=timeline(duration)
    f=D*t*tune(note)
    q=np.sin(f+.45*np.sin(2.013*f)*np.exp(-t*6.25))+.48*np.sin(f*1.999)+.1*np.sin(f*4.008)
    click=0 if rng is None else .06*noise(t,rng,940,6900)*np.exp(-t*96)
    return (q+click)*gate(t,.00152,duration*.298,.21*duration)

def rim(rng):
    t=timeline(.23)
    return gate(t,.00075,.037,.054)*(.47*noise(t,rng,996,8701)+tone(t,1123,726,.0032)+.6*tone(t,446))

def shaker(rng,tail=.059):
    t=timeline(.317)
    return noise(t,rng,6400,15210)*gate(t,.0037,tail,.076)

def kick():
    t=timeline(.51)
    return gate(t,.001,.13,.074)*(tone(t,184,53,.024)+.26*tone(t,541,98,.009)*np.exp(-t*64))

def snare(rng):
    t=timeline(.344)
    hit=1.04*tone(t,303,201,.011)*np.exp(-t*29)
    for d in [0,.009,.018,.023]:
        hit+=.41*noise(t,rng,1142,11200)*gate(np.maximum(t-d,0.),.001,.049)
    return hit*gate(t,.0009,.32,.107)

def add(x,y,index=0):
    if index<0:
        y=y[-index:]
        index=0
    end=min(index+len(y),len(x))
    if end>index:x[index:end]+=y[:end-index]

def reverb(x,rng,time=.48,low=330,high=9800):
    t=timeline(time)
    f=noise(t,rng,low,high)*gate(t,.017,.165*time,.09*time)
    h=fftconvolve(x,f/np.linalg.norm(f))
    return np.r_[np.zeros(round(.019*RATE)),h]

def write(name,y,rng,peak=-1.8,loop=False,drive=1.22):
    assert np.isfinite(y).all()
    y=y-y.mean(0)
    if not loop:
        y[:12]*=np.linspace(0.,1.,12).reshape((-1,)+(1,)*(y.ndim-1))
        y[-400:]*=np.linspace(1.,0.,400).reshape((-1,)+(1,)*(y.ndim-1))
    y=np.tanh(y*drive/max(.021,np.quantile(abs(y),.99998)))
    y*=10.**(peak/20)/max(1.e-6,np.max(abs(y)))
    # TPDF dither on the 16-bit import copy. No dependence on a device mixer.
    dither=(rng.random(y.shape)-rng.random(y.shape))*.5
    out=np.clip(np.rint(y*32767+dither),-32768,32767).astype('<i2')
    AUDIO.mkdir(parents=True,exist_ok=True)
    with wave.open(str(AUDIO/(name+'.wav')),'wb') as wav:
        wav.setparams((1 if out.ndim==1 else out.shape[1],2,RATE,len(out),'NONE',''))
        wav.writeframes(out.tobytes())
    print(name,'%.3f s %.2f dB rms'%(len(out)/RATE,20*np.log10(np.sqrt(np.mean(y**2)))),flush=True)

class Desk:
    def __init__(self,seconds,loop=False):
        self.track=np.zeros((round(seconds*RATE),2),dtype='f')
        self.loop=loop
    def place(self,at,line,level=1.,pan=0.):
        v=np.array([np.cos((1.+pan)*pi/4),np.sin((1.+pan)*pi/4)])*level
        pos=round(at*RATE)
        if self.loop:pos%=len(self.track)
        stereo=line[:,None]*v
        add(self.track,stereo,pos)
        if self.loop and pos+len(line)>len(self.track):add(self.track,stereo[len(self.track)-pos:])
    def mix(self,x,gain):
        add(self.track,x,gain)
    def delay(self,seconds,gain,flip=True):
        n=int(seconds*RATE)
        dry=self.track[:,::-1].copy() if flip else self.track.copy()
        if self.loop:self.track+=np.roll(dry,n,axis=0)*gain
        else:add(self.track,dry*gain,n)
    def room(self,rng,gain,length):
        dry=self.track.mean(axis=1)
        for k in range(2):
            tail=reverb(dry,rng,length)*gain
            add(self.track[:,k],tail)
            if self.loop:add(self.track[:,k],tail[len(dry):])
    def save(self,name,rng,**opt):
        write(name,self.track,rng,loop=self.loop,**opt)
