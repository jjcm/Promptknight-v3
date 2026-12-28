"""Offline mix preview. Uses the same distance knots as UNightSound.

    python Tools/Sound/range_test.py Saved/AudioSource Saved/QA/Ears
Audition in-engine too. Device compression and spatialisation vary by platform.
"""
from field_reports import GAIN, RATE, filt, speed, add
from scipy.io import wavfile
from pathlib import Path
import sys
import numpy as np

distance_gain = [(0,1),(.04,.69),(.18,.423),(.42,.28),(.80,.19),(.94,.134),(1,0)]
cadence = [(.203,.344,.13),(.079,.061,.101),(.125,.28,.108),(.803,.49,.395),(1.197,1.45,.65)]
counts = [(3,2,5),(7,10,6),(5,3,6),(1,2,2),(1,1,1)]

def get(folder, name):
    sr,w=wavfile.read(folder/(name+'.wav'))
    assert w.ndim==1 and sr==RATE and w.dtype==np.int16
    return w.astype(float)/32768.

def preview(folder,target):
    rng=np.random.default_rng(84)
    target.mkdir(parents=True,exist_ok=True)
    def out(name,y):
        p=float(max(abs(y)))
        assert p>0 and p<1.,(name,p)
        print(name,'peak %.2f dBFS'%(20*np.log10(p)))
        wavfile.write(target/(name+'.wav'),RATE,np.round(y*32767).astype('<i2'))
    for k in range(5):
        stack=np.zeros(8*RATE)
        for v,suffix in enumerate(('','B','C')):
            y=get(folder,'Shot%d%s'%(k,suffix))
            for i in range(counts[k][v]):
                z=speed(y,rng.uniform(.966,1.039))*GAIN[k]
                add(stack,z,100+2500*v+cadence[k][v]*i*1000,0)
        out('Family%d'%k,stack)
    field=np.zeros(10*RATE)
    near=get(folder,'Shot2')
    far=get(folder,'Distant2')
    last=2.
    for j,d in enumerate((6,45,75,126,274,482,590)):
        strength=np.interp((d-6.2)/(600.-6.2),*zip(*distance_gain))
        a=np.clip((d-45.)/65.,0.,1.)
        blend=a*a*(3.-2.*a)
        direct=np.pad(near,(0,len(far)-len(near)))*(1-blend)
        echo=far*blend
        cutoff=17500*(650/17500)**np.clip((d-13.)/(516.-13.),0.,1.)
        y=filt(direct+echo,hi=cutoff)*strength*GAIN[2]
        vol=np.linalg.norm(y)
        print('%3dm   %4.0f Hz    %.1f dB'%(d,cutoff,20*np.log10(vol/np.sqrt(len(y)))))
        if j>0:assert vol < last*1.12
        last=vol
        for r in range(3):add(field,speed(y,rng.uniform(.97,1.03)),50+j*1395+r*125,0.)
    out('Range',field)
if __name__=='__main__':preview(Path(sys.argv[1]),Path(sys.argv[2]))
