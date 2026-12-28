"""The collar is fixed, the crown follows only its own film and stray points are refused."""
from types import SimpleNamespace as NS
import numpy as np
import topknot
from scipy.spatial.transform import Rotation


def model():
    h=160.
    head=np.array([0.,0.,103.])
    actor=NS(h=h,kind='biped',names=['pelvis','head'],index={'pelvis':0,'head':1},
             parent=np.array([-1,0]),p=np.stack([head-[0.,0.,35.],head]),at=lambda label:head,
             spec={'prompt':'a person with dark curly hair in a high ponytail'})
    # A roughly round skull with a tall updo, narrow tie and a single
    # bulge beyond it. There is no separate hair mesh or manual label.
    z,theta=np.mgrid[6:57:89j,0:np.pi*2.:45j].reshape(2,-1)
    rad=np.interp(z,[6,16,25,34,45,49,57],[9.,15.,16.,9.,17.,15.,2.])
    v=np.c_[np.sin(theta)*rad,np.cos(theta)*rad,z]+head
    m=dict(v=v,joints=np.tile([1,0,0,0],(len(v),1)),weights=np.tile([1.,0,0,0],(len(v),1)))
    actor.surface=lambda:m
    return actor


def run(hz,travel=True,turns=3.):
    a=model()
    fit=topknot.locate(a)
    assert fit is not None and 31.<fit['link']['joints'][0,2]-a.at('head')[2]<38.
    m=a.surface()
    prior={k:x.copy()for k,x in m.items()}
    frames=[]
    for angle in np.arange(2*hz)*np.pi/hz:
        r=np.tile(np.eye(3),(2,1,1))
        p=a.p.copy()
        if travel:
            r[1]=Rotation.from_rotvec([0.,.15*np.sin(turns*angle),.05*np.cos(angle)]).as_matrix()
            p[1,2]+=4.*np.cos(angle*4.)
        frames.append(NS(r=r,p=p))
    a,clips,report=topknot.install(a,{'test':dict(poses=frames,length=2.,loop=True)})
    assert len(report)==1 and len(a.names)==5
    for before,after in zip(frames,clips['test']['poses']):
        np.testing.assert_array_equal(before.r,after.r[:2])
        np.testing.assert_array_equal(before.p,after.p[:2])
        assert after.a is a
        np.testing.assert_allclose(np.linalg.det(after.r),1.,atol=1.e-7)
    np.testing.assert_array_equal(prior['v'],m['v'])
    base=prior['v'][:,2]<=fit['link']['joints'][0,2]
    np.testing.assert_array_equal(prior['joints'][base],m['joints'][base])
    np.testing.assert_array_equal(prior['weights'][base],m['weights'][base])
    np.testing.assert_allclose(m['weights'].sum(1),1.)
    assert topknot.locate(a) is None
    return report[0]['track']['test']['peak_cm']


if __name__=='__main__':
    assert run(60,False)<1.e-4
    peaks=np.array([run(hz)for hz in [24,30,45,60,90,120]])
    assert .43<peaks.min()<peaks.max()<.65 and np.ptp(peaks)<.08,peaks
    fast=run(60,turns=7.)
    assert 1.6<fast<5.2 and fast>3.*peaks.max(),fast
    for description in ['high ponytail under a helmet','long braid','curly hair','double topknot']:
        a=model()
        a.spec['prompt']=description
        assert topknot.locate(a) is None
    a=model()
    a.surface()['joints'][-3,:]=0
    assert topknot.locate(a) is None
    print('High puff, film lock, head pin, frame rates and false positives passed',peaks)
