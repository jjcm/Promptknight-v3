"""Scoring the Unreal showcase. Sample-locked to 60 Hz and the motion tracks."""
import json,wave,sys,functools
from pathlib import Path
import numpy as np

from measure import ROOT
from direction import plan
from night_bundle import bundle
sys.path.insert(0,str(ROOT/'Tools/Sound'))
import timbre

FPS=60
HZ=timbre.RATE
D=HZ//FPS
@functools.lru_cache(None)
def load(n):
    with wave.open(str(timbre.AUDIO/(n+'.wav')),'rb') as w:
        assert w.getframerate()==HZ and w.getsampwidth()==2
        return np.frombuffer(w.readframes(w.getnframes()),dtype='<i2').reshape(-1,w.getnchannels()).astype(np.float32)/32768.

def compose(cuts):
    total=sum(s['count'] for s in cuts)*D
    import score
    score.house(extended=True)
    load.cache_clear()
    music=load("HouseLightsLong")
    assert music.shape==(total,2)
    fx=np.zeros_like(music)
    ledger=[]
    @functools.lru_cache(None)
    def actions(key):
        _,_,_,tracks,_,_,drives=bundle(ROOT/'Content/Wardrobe'/(key+'.pns'))
        return {t:v[0] for t,v in tracks.items()},drives

    def layer(sound,seconds,gain,pan=0.,rate=1.):
        pos=round(seconds*HZ)
        if not 0<=pos<total:return
        a=load(sound)
        if rate!=1.:
            t=np.arange(0,len(a)-1,rate)
            a=np.stack([np.interp(t,np.arange(len(a)),v) for v in a.T],1)
        region=fx[pos:pos+len(a)]
        delta=a[:len(region)]*np.sqrt([1.-pan,1.+pan])*gain
        if len(a)>len(delta):
            L=min(10000,len(delta))
            delta[-L:]*=np.linspace(1.,0,L)[:,None]
        region+=delta
        ledger.append(dict(sound=sound,sample=pos,frame=round(pos/D,3),gain=gain,speed=rate))

    for s in cuts:
        key=s['actor'];q=s['clip'];cutspeed=s['speed'];dt=s['count']/FPS
        lengths,drives=actions(key)
        t=s['frame']/FPS
        base=s['at']
        speed=s['speed']
        dur=lengths[q]
        if q.startswith('fire'):
            cycle=drives[q][:,1]
            start=max(0,(np.flatnonzero(cycle>.26)[0]/(len(cycle)-1)*dur-base)/speed)
            layer('Shot'+str(s['gun']),t+start,.431,.072,.89)
            layer('Distant'+str(s['gun']),t+start+.122,.159,-.22)
            latch=(np.flatnonzero(cycle>.18)[-1]/(len(cycle)-1)*dur-base)/speed
            layer('Latch',t+latch,.13,.08,.89)
        elif q.startswith('reload'):
            bank=drives[q]
            for col,sound,gain,pitch in [(0,'Pick',.081,.795),(1,'Slide',.234,.875)]:
                indexes=np.flatnonzero(bank[:,col]>.15)
                when=lambda idx:t+(idx/(len(bank)-1)*dur-base)/cutspeed
                layer(sound,when(indexes[0]),gain,.184,pitch)
                layer("Latch",when(indexes[-1]),(.138,.205)[col],-.078,(1.21,.92)[col])
        elif q=='jump':
            layer('Launch',t+.09,.23,-.146,1.095)
            layer('Aloft',t+.173,.162,-.083)
        elif q=='win' and key=='kite':
            layer('Ready',t+.663,.225,-.21)
        elif q in ('run','walk','sprint') or q.startswith('carry'):
            if key in ('kite','guest_cabinet'):
                layer('Aloft',t+.61,.183,.123,.89 if key=='kite' else 1.19)
                continue
            if key=='guest_moss':
                for n in range(4):
                    layer('Splash'+str(n%3),t+n*.528,.11,-.19+.108*n,.779)
                continue
            mode={'dash':'Paw','sumi':'Splash','guest_scarab':'Claw'}.get(key,'Boot')
            intensity={'sol':.16,'guest_bulk':.184,'sumi':.144,'dash':.114}.get(key,.129)
            if s['view'].endswith('steps'):intensity*=1.137
            for j in range(int(np.floor(base/dur))-1,2+int((base+dt*speed)/dur)):
                phases=[.028,.518] if key!='dash' else [.013,.219,.571,.735]
                for i,phase in enumerate(phases):
                    relative=((j+phase)*dur-base)/speed
                    if not 0<=relative<dt:continue
                    variant=(j*2+i)%3
                    side=1. if i%2 else -1.
                    layer(mode+str(variant),t+relative,intensity,.124*side,(.937,1.041,.987)[variant])
                    if key=='sol' and i==0:layer('Metal',t+relative+.023,.052,.13,1.185)
    # Keep the original score full-width. Short transients sit just above it.
    mix=music*.815+fx
    assert np.all(np.isfinite(mix))
    timbre.write("Debut",mix,np.random.default_rng(431),peak=-5.18,loop=True,drive=.945)
    dest=timbre.AUDIO/'Debut.json'
    dest.write_text(json.dumps(dict(score='House Lights',bpm=112.5,sample_rate=HZ,frames=total//D,
        events=sorted(ledger,key=lambda r:r['sample'])),indent=2)+'\n')
    return dest

if __name__=='__main__':
    print(compose(plan()))
