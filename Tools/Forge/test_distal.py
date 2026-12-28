"""A returning point keeps its own weights, seams and painted surface."""
import numpy as np
from types import SimpleNamespace
import distal

def fixture(legacy=False,seven=True):
    arms=np.arange(8)*np.pi/4.+np.pi/8.
    names=[f't{i}_{j}' for i in range(8) for j in range(10)]
    rest=np.array([[np.cos(t)*r,np.sin(t)*r,z] for t in arms for r,z in zip([13,26,38,52,66,70,75,81,74,63],[20,17,12,8,6,7,12,22,31,29])])
    n=10
    src=3 if seven else 5
    dst=4
    graft=dict(donor=3,degrees=202.5,vertices=n)
    if not legacy:graft['source']=np.arange(n).tolist()
    setup=dict(type='posterior_graft',rawBranches=7 if seven else 6,originalVertices=n,grafts=[graft])
    a=SimpleNamespace(kind='radial',aux=dict(gripArms=[0,7],repair=setup),p=rest,names=names,index={key:j for j,key in enumerate(names)},h=112)
    chain=np.array([3,4,5,6,7,7,7,8,8,8])
    bad=chain.copy()
    bad[-3:]=3
    m=dict(joints=np.zeros((n*2+1,4),'u1'),weights=np.zeros((n*2+1,4),'f'))
    m['weights'][:,0]=1.
    m['joints'][:,0]=np.r_[chain+src*10,bad+dst*10,43]
    v=rest[chain+src*10].copy()
    v[:,2]+=.1*np.arange(n)
    w=rest[bad+dst*10].copy()
    w[:,2]+=.1*np.arange(n)
    uv=np.c_[np.arange(n)/n,.1+np.arange(n)/n]
    m.update(v=np.vstack([v,w,w[-1]]),n=np.tile([0.,0.,1.],(2*n+1,1)),
             uv=np.vstack([uv,uv,[.05,.05]]),tan=np.tile([.1,.9,0.,1.],(n*2+1,1)))
    return a,m


def check(legacy,seven):
    a,m=fixture(legacy,seven)
    prior={k:v.copy() for k,v in m.items()}
    summary=distal.follow(a,m)
    assert len(summary)==1 and summary[0]['crossed']==3
    np.testing.assert_array_equal(m['uv'],prior['uv'])
    for k in ('v','weights','joints','n','tan'):
        np.testing.assert_array_equal(m[k][:12],prior[k][:12])
        np.testing.assert_array_equal(m[k][-1,:3],m[k][-2,:3])
    np.testing.assert_array_equal(m['joints'][-4:,0],np.full(4,48))
    np.testing.assert_allclose(m['weights'].sum(1),1.)
    np.testing.assert_allclose(np.linalg.norm(m['tan'][-4:,:3],axis=1),1.)
    np.testing.assert_allclose(m['v'][-1,:2],a.p[48,:2])
    assert not distal.follow(a,m)
    a,m=fixture(legacy,seven)
    a.aux['gripArms']=[4,7]
    assert not distal.follow(a,m)
    a,m=fixture(legacy,seven)
    m['uv'][2]=[3,3]
    assert not distal.follow(a,m)


if __name__=='__main__':
    for old in [True,False]:
        for seven in [True,False]:check(old,seven)
    print('Returning curl checks passed for new and archived six- and seven-arm reconstructions')
