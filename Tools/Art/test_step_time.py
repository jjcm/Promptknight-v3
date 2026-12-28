"""Exercise quiet, missing, buried and incorrect footstep cues using the game samples."""
import numpy as np
from route_film import SAVED,pcm,step_time


def test():
    events=[('Boot0','Frost3','Leaf3'),('Claw1','Salt4','Frost4'),
            ('Splash2','Soil0','Leaf0'),('Paw2','Salt1','Sand1')]
    rng=np.random.default_rng(8715)
    bank={}
    tries=0
    for shoe,major,minor in events:
        for pitch in [.914,1.01,1.133]:
            a,b=np.sqrt([.63,.37])
            event=(.40,shoe,pitch,major,a,minor,b)
            def shifted(key):
                x=pcm(SAVED/'AudioSource'/(key+'.wav')).mean(1)[:7200]
                return np.interp(np.arange(0,len(x),pitch),np.arange(len(x)),x)
            high,low=shifted(major),shifted(minor)
            main=shifted(shoe)
            tracks=[main,high,low]
            n=min(map(len,tracks))
            tracks=np.array([x[:n]for x in tracks])
            for volume in [.023,.052,.095]:
                noise=rng.normal(0.,.00021,36000)
                def render(layer):
                    copy=noise.copy()
                    copy[18600:18600+n]+=(np.asarray(layer)*volume)@tracks
                    return copy
                mix=[.883,.62*a,.62*b]
                dt,confidence,error=step_time(render(mix),bank,event)
                assert abs(dt+.0125)<.0002 and confidence>.51 and error<.04
                assert step_time(noise,bank,event) is None
                assert step_time(np.zeros_like(noise),bank,event) is None
                assert step_time(render([0.,.62*a,.62*b]),bank,event) is None
                assert step_time(render([.883,.62,0.]),bank,event)[2]>.3
                tries+=1
    print(tries,'voicings verified against 144 controls')


if __name__=='__main__':test()
