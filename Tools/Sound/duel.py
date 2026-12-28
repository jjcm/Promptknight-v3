"""Build the two Last Lantern alternate in-game loops from the private WAVs.

.venv/bin/python Tools/Sound/duel.py master0.wav master1.wav
NIGHT_ART=sounds.py bash Tools/ue.sh assets -NightDuelAudio
Keep the supplied masters and their delivery links outside the public tree.
"""
import argparse
from pathlib import Path
import numpy as np
from scipy import signal
from scipy.io import wavfile

SR=48000

def mix(path, downbeat, out, overlap, gain, name):
    hz, sound=wavfile.read(path)
    assert hz==SR and sound.dtype==np.int16 and sound.shape[1]==2
    x=sound.astype(float)/32768.
    # Thin out the sub and the upper mids shared with footfall transients.
    x=signal.sosfilt(signal.butter(2,42,btype='highpass',fs=hz,output='sos'),x,axis=0)
    x-=.24*signal.sosfiltfilt(signal.butter(2,[1800,5300],btype='bandpass',fs=hz,output='sos'),x,axis=0)
    a,b,n=[round(z*SR) for z in (downbeat-.058,out-.058,overlap)]
    assert 0<n<a<b<len(x)
    # Rotate the edit so the next sample at wrap is the actual next sample
    # in the same take. Land the opening hit cleanly after the crossfade.
    y=x[a:b].copy()
    theta=.5*np.pi*np.linspace(0,1,n)[:,None]
    y[-n:]=np.cos(theta)*y[-n:]+np.sin(theta)*x[a-n:a]
    y*=10**(gain/20)
    y*=min(1.,.75/abs(y).max())
    assert np.abs(y[0]-y[-1]).max()<.025
    dest=Path("Saved/AudioSource")/(name+".wav")
    dest.parent.mkdir(exist_ok=True,parents=True)
    wavfile.write(dest,hz,np.round(32767*y).astype(np.int16))
    print(name,len(y)/hz,'s',round(20*np.log10(abs(y).max()),2),'dBFS peak')
if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('masters',type=Path,nargs=2)
    m=parser.parse_args().masters
    # The two performances settle into slightly different tempos.
    mix(m[0],16.045,79.54,1.67,.35,"LanternA")
    mix(m[1],8.205,72.215,1.72,.25,"LanternB")
