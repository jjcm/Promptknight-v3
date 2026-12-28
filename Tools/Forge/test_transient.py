"""Compressed camera time, smooth toe stops and loaded elbow support."""
import numpy as np
from test_handpose import actor
import pose,timing,transient,steady


def pace(hz):
    a=actor()
    rows=[]
    for t in np.linspace(0.,1.,hz+1):
        f=pose.Pose(a)
        u=pose.ease((t-.46)/.061)
        f.root(np.array([7.*t,12.,38.*u]))
        f.r[a.index['shoulderR']]=pose.rx(.94*u)
        f.fk()
        rows.append(f)
    task=timing.Motion(a,'start',rows,1.,False,dict(clock={'frames':np.linspace(1.,119.,hz+1).tolist()}))
    p,r=task.matrices()
    task.gun=0
    transient.advance(task)
    assert 'pace' not in task.meta
    np.testing.assert_array_equal(task.matrices()[1],r)
    task.gun=-1
    transient.advance(task)
    time=np.array(task.meta['clock']['frames'])
    assert time[0]==1. and time[-1]==119. and (np.diff(time)>0).all()
    assert 0.<task.meta['pace']['moved_ms']<=58.
    x,q=task.matrices()
    assert np.linalg.norm(np.diff(x,axis=0),axis=2).max()<.85*np.linalg.norm(np.diff(p,axis=0),axis=2).max()
    np.testing.assert_allclose(np.linalg.det(q),1.,atol=1.e-6)
    transient.advance(task)
    np.testing.assert_array_equal(q,task.matrices()[1])


def jump(hz,loop):
    a=actor()
    boot=a.index['ankleR']
    rows=[]
    n=hz+int(not loop)
    for k in range(n):
        t=k/hz
        f=pose.Pose(a)
        f.root(np.array([0.,0.,-7.*np.sin(t*np.pi*2.)]))
        angle=1.12 if k==(0 if loop else n-5) else .35+.12*np.sin(t*2.*np.pi)
        f.point('ankleR',pose.ry(angle))
        f.point('toeR',pose.ry(angle))
        rows.append(f)
    clip=timing.Motion(a,'fall' if loop else 'jump',rows,1.,loop,{})
    p,r=clip.matrices()
    transient.fold(clip)
    pp,rr=clip.matrices()
    assert 'shoe' in clip.meta and set(clip.meta['shoe'])=={'R'}
    assert steady.acceleration(rr[:,boot],hz,loop)<.22*steady.acceleration(r[:,boot],hz,loop)
    np.testing.assert_array_equal(pp[:,0],p[:,0])
    np.testing.assert_array_equal(rr[:,boot],rr[:,a.index['toeR']])
    if not loop:np.testing.assert_array_equal(rr[[0,-1]],r[[0,-1]])


def elbows():
    a=actor()
    rows=[]
    for i in range(61):
        f=pose.Pose(a)
        f.r[a.index['elbowR']]=pose.ry(-.44*pose.ease((30-i)/5.))
        f.fk()
        rows.append(f)
    clip=timing.Motion(a,'down',rows,1.,False,dict(hand_edit={'R':{'plant':30}}))
    p,r=clip.matrices()
    transient.cushion(clip)
    report=clip.meta['hand_edit']['R']['cushion']
    assert 0.<report['peak_cm']<a.h*.025
    pp,rr=clip.matrices()
    np.testing.assert_array_equal(pp[30:],p[30:])
    np.testing.assert_array_equal(rr[30:],r[30:])
    np.testing.assert_array_equal(rr[:,a.index['wristR']],r[:,a.index['wristR']])
    np.testing.assert_array_equal(pp[:,a.index['wristL']],p[:,a.index['wristL']])


if __name__=='__main__':
    for rate in (30,60,120):
        pace(rate)
        jump(rate,True)
        jump(rate,False)
    elbows()
    print('Transient time, planted hands, jump endpoints, loop closure and armed exclusions passed')
