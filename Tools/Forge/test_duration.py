"""Production clock uses this skin's completed takes only."""
import duration
for stage in ['queue','track','failed','ready','video','export']:
    assert duration.setup(stage,'ray') is None
for form in ['ray','hover','biped','radial','crawler','quadruped','serpent']:
    assert 2080<duration.setup('concept',form)<2400
    assert duration.setup('reader',form,False)>duration.setup('reader',form,True)
    assert duration.setup('reader',form,True,40)>duration.setup('reader',form,True,36)
    assert duration.finish(form,.917)>=duration.finish(form,.936)>duration.finish(form,.967)>duration.finish(form,.985)
history=[]
t=1000.
for cadence in [36.,48.,29.]:
    history.append(dict(stage='queue',at=t))
    t+=500.
    for n in range(11,39):
        left=duration.batch(history,n,38,t,'ray')
        if n==11:assert left==round(27*35.1+95+194)
        if n>=18:assert abs(left-((38-n)*cadence+194))<3
        history.append(dict(stage='video',films=n,at=t))
        t+=135. if n==11 else cadence
assert 760<duration.setup('concept','quadruped',shots=44)-duration.setup('concept','quadruped',shots=44,steps=2)<775
assert duration.batch([],0,44,0,'ray',steps=2)==round(17.7*44+95+194)
shots=[dict(stage='video',films=i,at=i*15.6) for i in range(12)]
assert duration.batch(shots,12,44,12*15.6,'ray',steps=2)==round(15.6*32+194)
print('Estimated remaining time verified after holds, warm-up and camera restarts')
