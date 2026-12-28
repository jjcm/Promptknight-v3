"""Check wrist endpoints, mirrored hands and sleeve volume under a hard twist."""
from types import SimpleNamespace
from scipy.spatial.transform import Rotation
import numpy as np
import sleeve_roll


class Tube:
    kind='biped'
    def __init__(self):
        self.names=['root','elbowL','wristL','elbowR','wristR']
        self.index={k:i for i,k in enumerate(self.names)}
        self.parent=np.array([0,0,1,0,3])
        self.p=np.array([[0.,0.,0.],[2,-20,101],[27,-20,101],[2,20,101],[27,20,101]])
        self.rel=self.p-self.p[self.parent]
        u,a=np.meshgrid(np.linspace(0.,1.,41),np.linspace(-np.pi,np.pi,50))
        u=u.ravel()
        a=a.ravel()
        v=np.column_stack([u*25.,4.*np.cos(a),4.*np.sin(a)])+self.p[1]
        wrist=np.clip((u-.71)/.29,0.,1.)
        self.m=dict(v=v,joints=np.tile([1,2,0,0],(len(u),1)),
                    weights=np.stack([1.-wrist,wrist,0.*wrist,0.*wrist],1))
    def surface(self):return self.m


def deform(a,p):
    m=a.m
    pts=m['v']
    j,w=m['joints'],m['weights']
    d=pts[:,None]-a.p[j]
    v=(p.p[j]+np.einsum('vbij,vbj->vbi',p.r[j],d))*w[:,:,None]
    return v.sum(1)


def absolute(a,x):
    r=np.repeat(np.eye(3)[None],5,axis=0)
    r[2]=Rotation.from_rotvec([x,0.,0.]).as_matrix()
    return SimpleNamespace(p=a.p.copy(),r=r)


def run():
    a=Tube()
    # q/-q is the same frame, including on a swing/twist branch cut.
    rng=np.random.default_rng(41)
    q=Rotation.random(1800,random_state=rng).as_quat()
    q=np.vstack([q,[[1.,0.,0.,0.],[0.,1.,0.,0.],[0.,0.,1.,0.],[0.,0.,0.,1.]]])
    axis=np.array([1.,0.,0.])
    x=sleeve_roll.twist(q,axis)
    assert np.isfinite(x).all()
    np.testing.assert_allclose(x,sleeve_roll.twist(-q,axis),atol=1.e-12)
    assert np.max(np.abs(x[-4:]))<1.e-12
    still={'aim_rifle':dict(poses=[absolute(a,0.),absolute(a,.29)])}
    assert not sleeve_roll.bake(a,still)[-1] and len(a.names)==5
    b=Tube()
    calm=absolute(b,.33)
    peak=absolute(b,1.78)
    gesture={'aim_pistol':dict(poses=[calm,calm]),'down':dict(poses=[calm]*5+[peak]+[calm]*15,length=.35)}
    assert not sleeve_roll.bake(b,gesture)[-1]
    gesture['down']['poses'][6:16]=[peak]*10
    assert set(sleeve_roll.bake(b,gesture)[-1])=={'L'}
    bend=absolute(a,np.deg2rad(122.))
    tracks={'aim_rifle':dict(poses=[bend,bend]),'idle':dict(poses=[absolute(a,0.)])}
    def radius(v):return np.linalg.norm(v[:,1:]-a.p[1,1:],axis=1)
    old=radius(deform(a,bend))
    a,baked,meta=sleeve_roll.bake(a,tracks)
    assert list(meta)==['L'] and len(a.names)==7
    assert a.names[5:]==['rollL0','rollL1'] and (a.parent[5:]==1).all()
    np.testing.assert_allclose(a.m['weights'].sum(1),1.,atol=1.e-10)
    idle=baked['idle']['poses'][0]
    np.testing.assert_allclose(deform(a,idle),a.m['v'],atol=1.e-10)
    new=baked['aim_rifle']['poses'][0]
    np.testing.assert_allclose(bend.r,new.r[:5])
    np.testing.assert_allclose(bend.p,new.p[:5])
    now=radius(deform(a,new))
    assert now.min()>.89*4 and old.min()<.5*4
    assert np.max(now)<4.0001
    print('Sleeve under 122 degrees of twist, minimum radius',round(old.min(),3),'to',round(now.min(),3),'of 4 cm')


if __name__=='__main__':run()
