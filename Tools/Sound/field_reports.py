"""Mix the close and distant gun cues from isolated outdoor Sound takes.

The rendered cues ship in Content/Sound. The source WAV masters and their
continuations are private to the audio workspace. Use --takes to locate them.
"""
import argparse
from pathlib import Path
from fractions import Fraction
import json
import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, sosfilt, resample_poly, fftconvolve

ROOT=Path(__file__).resolve().parents[2]
RATE=48000
CUTS={
    'dry':('Sidearm',3604,1.18),
    'springs':('Field',9351,.23),
    'latch':('Field',152046,.28),
    'carbine':('Field',292272,1.75),
    'heavy':('Field',461856,1.87),
    'blast':('Field',640135,1.95),
    'open':('Crack',4815,2.1),
    'bore':('Bore',5090,1.63),
}
LENGTHS=(.83,.57,1.04,1.33,1.82)
# Mix tuples are source, relative dB, speed and initial delay in milliseconds.
LAYERS=(
    (('dry',0,1.,0),('carbine',-6,1.26,2),('latch',-15,1.09,42)),
    (('dry',0,1.24,0),('blast',-6,1.5,2),('springs',-13,1.21,11)),
    (('open',0,1.13,0),('carbine',-3,1.08,1),('dry',-5,.99,0),('springs',-14,1.4,62)),
    (('bore',0,.98,0),('blast',-1.5,.89,5),('open',-5,.91,9),('latch',-13,.65,385)),
    (('open',0,.83,0),('heavy',-1,.88,1),('bore',-5,.91,4),('springs',-17,.69,525)),
)
# Three variants in each family. The attack and echo change along with cadence.
RATE_MUL=((1,.84,1.09),(1,1.09,.92),(1,.89,.96),(1,.87,1.14),(1,.83,1.12))
GAIN=(.78,.56,.64,.81,.90)

def filt(x,lo=0,hi=0,n=2):
    if lo:x=sosfilt(butter(n,lo,'high',fs=RATE,output='sos'),x)
    if hi:x=sosfilt(butter(n,hi,'low',fs=RATE,output='sos'),x)
    return x

def speed(x,m):
    f=Fraction(1/m).limit_denominator(230)
    return resample_poly(x,f.numerator,f.denominator)

def peak(x):
    return x/max(1.e-8,np.max(np.abs(x)))

def add(dst,x,ms,db):
    j=round(ms*RATE/1000)
    length=min(len(x),len(dst)-j)
    if length>0:dst[j:j+length]+=x[:length]*10**(db/20.)

def source(takes):
    data={}
    for key,(clip,i,duration) in CUTS.items():
        sr,w=wavfile.read(takes/clip/'Original.wav')
        assert sr==RATE and w.dtype==np.int16
        if w.ndim==2:w=w.astype(float).mean(axis=1)
        v=w[i-72:i+round(duration*RATE)].astype(float)
        v[:64]*=np.sin(np.linspace(0,np.pi/2,64))**2
        v[-2304:]*=np.cos(np.linspace(0,np.pi/2,2304))**2
        data[key]=peak(filt(v,34))
    return data

def report(bank,k,v,far):
    rng=np.random.default_rng(1001+k*31+v)
    m=RATE_MUL[k][v]
    length=LENGTHS[k]*(1.32 if far else 1.)/m
    t=np.arange(round(length*RATE))/RATE
    y=np.zeros(len(t))
    for i,(key,db,r,offset) in enumerate(LAYERS[k]):
        if far and key in ('latch','springs'):continue
        x=speed(bank[key],m*r)
        if k<3 and key in ('carbine','blast','open'):
            x=x*np.exp(-np.arange(len(x))/(RATE*(.108,.063,.212)[k]))
        if key in ('latch','springs'):
            x=filt(x,415,7900)
        add(y,x,offset,db)
    # A short, non-periodic pressure wave puts weight under the recorded
    # transients without the upward or downward pitch sweep of a synth.
    grain=rng.normal(size=len(t))
    power=peak(filt(grain,58*m,(172,211,166,137,118)[k]*m)*np.exp(-t/(.038/m))*(1-np.exp(-t/.002)))
    add(y,power,0,(-8,-8,-5,-4,-3)[k])
    # Keep some mid-band punch on small speakers. Avoid bright bolt chatter.
    y=filt(y,46,16800)+.49*filt(y,212,919)
    # Early reflections and a short diffuse outdoor field. Redraw this part
    # per model so the same burst doesn't sound like a row of identical taps.
    trail=np.zeros_like(y)
    for ms,db,hz in [(22,-12,5400),(41,-14,3690),(76,-15,2700),(129,-17,2300),(229,-21,2080)]:
        add(trail,filt(y,105,hz),ms*rng.uniform(.88,1.19),db)
    clouds=rng.normal(size=len(t))*np.exp(-t/(.13+.019*k))*(1.-np.exp(-t/.027))
    late=fftconvolve(filt(y,148,3600),clouds)[:len(t)]
    trail+=peak(late)*np.max(abs(y))*(.116 if far else .055)
    if far:
        # Keep the diffuse part when the direct high frequency report fades.
        y=filt(y*.62+1.46*trail+peak(bank_pad(bank['open'],len(y)))*.31,68,5390)
    else:y+=trail
    y*=np.minimum(1,np.maximum(0,(t[-1]-t)/(.29*length)))**2
    y[:48]*=np.linspace(0,1,48)
    y=peak(y)
    # Over-sample the saturator, then leave headroom for rapid fire and Foley.
    drive=(1.83,1.61,2.01,2.09,2.18)[k]
    z=resample_poly(np.tanh(resample_poly(y,3,1)*drive),1,3)
    z=peak(filt(z,38))*.845
    z[:24]*=np.linspace(0,1,24)
    z[-256:]*=np.linspace(1,0,256)
    return z

def bank_pad(x,n):
    return np.pad(x[:n],(0,max(0,n-len(x))))

def build(takes,output):
    bank=source(takes)
    output.mkdir(exist_ok=True,parents=True)
    notes={}
    for k in range(5):
        for v,suffix in enumerate(('','B','C','Far')):
            far=v==3
            y=report(bank,k,0 if far else v,far)
            name='Distant'+str(k) if far else 'Shot'+str(k)+suffix
            rms=20*np.log10(np.linalg.norm(y[:3840])/np.sqrt(3840))
            crest=np.max(abs(resample_poly(y,3,1)))
            assert -25<rms<-4 and crest<.99,(name,rms,crest)
            assert not (y[-240:]*32767).astype('<i2').any()
            wavfile.write(output/(name+'.wav'),RATE,(y*32767).round().astype('<i2'))
            notes[name]=dict(seconds=round(len(y)/RATE,3),rms80dB=round(float(rms),2),truePeak=round(float(crest),4))
    return notes

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--takes',type=Path,default=ROOT/'Saved/QA/Sound62')
    parser.add_argument('--output',type=Path,default=ROOT/'Saved/AudioSource')
    options=parser.parse_args()
    print(json.dumps(build(options.takes,options.output),indent=2))
