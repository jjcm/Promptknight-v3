"""Audition the weapons in short bursts, using live gain, rate and pitch ranges."""
from pathlib import Path
import argparse, wave
import numpy as np
from scipy.signal import resample_poly

def audition(source,dest):
    rate=48000
    take=np.zeros((rate*14,2),np.float64)
    rng=np.random.default_rng(20361)

    def cue(key,at,gain,pan=0.,vary=True):
        with wave.open(str(source/(key+'.wav')),'rb') as src:
            assert src.getframerate()==rate and src.getsampwidth()==2,key
            data=np.frombuffer(src.readframes(src.getnframes()),'<i2').astype(np.float64)/32768.
            data=data.reshape(-1,src.getnchannels()).mean(axis=1)
        if vary:data=resample_poly(data,1000,int(rng.integers(966,1039)))
        i=int(at*rate)
        take[i:i+len(data)]+=data[:,None]*gain*np.sqrt([1.-pan,1.+pan])
    cue('Swap',.10,.34)
    for gun,at,n,rate_s,gain in [
        (0,.48,3,.203,.593), (1,1.69,11,.079,.43),
        (2,3.36,6,.125,.51), (3,5.02,2,.803,.74), (4,6.95,1,1.197,.86)
    ]:
        for j in range(n):
            t=at+rate_s*j
            cue('Shot'+str(gun),t,gain)
            if j+1==n:cue('Crit' if gun in (1,4) else 'Tag',t+.04,.279 if gun in (1,4) else .216)
    for j in range(8):
        cue('Distant1',8.4+.079*j,.23,-.82)
        cue('Distant2',8.56+.125*j,.19,.65)
        if j%3==0:cue('UnderFire',8.45+.079*j,.34)
    for i,impact in enumerate(('Splinter','Rubble','Shard')):
        t=10.+1.1*i
        cue('Rush',t-.145,.37)
        cue('Anvil',t,.55)
        cue(impact,t+.014,.48)
    peak=np.abs(take).max()
    print('Sample peak %.2f, RMS %.2f dB before headroom' % (peak, 10*np.log10((take*take).mean())))
    take*=.89/max(peak,.9)
    dest.parent.mkdir(parents=True,exist_ok=True)
    with wave.open(str(dest),'wb') as out:
        out.setparams((2,2,rate,len(take),'NONE',''))
        out.writeframes(np.rint(take*32767.).astype('<i2').tobytes())

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source',type=Path,default=Path('Saved/AudioSource'))
    parser.add_argument('--dest',type=Path,default=Path('Saved/QA/Weapons.wav'))
    opt=parser.parse_args()
    audition(opt.source,opt.dest)
