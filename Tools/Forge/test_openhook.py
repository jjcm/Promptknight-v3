"""Exercise the material-frame clearance solve on a returning, moving hook."""
from types import SimpleNamespace
import numpy as np
import openhook,pose,timing


def film(name,contact=True):
    # Ten links in each of eight branches. Only the first can close around the shaft.
    path=np.array([[8.,0,6],[18,0,6],[28,0,6],[37,0,6],[49,0,6],[61,0,6],
                   [72,0,8],[81,0,18],[70,0,31],[48,0,24]])
    points=np.vstack([pose.I[0]*0.,np.tile(path,(8,1))])
    parent=np.arange(len(points))-1
    parent[1::10]=0
    names=['pelvis']+[f't{arm}_{i}'for arm in range(8)for i in range(10)]
    a=SimpleNamespace(names=names,index={k:i for i,k in enumerate(names)},kind='radial',h=91.,
                      p=points,parent=parent,rel=points-points[parent])
    shaft=np.array([[x,4*np.cos(t),6+4*np.sin(t)] for x in np.arange(31,55,1.1)
                    for t in np.arange(0.,6.28,.48)])
    cap=np.array([[x,2.5*np.cos(t),23.+2.5*np.sin(t)] for x in range(41,54) for t in np.arange(0.,6.28,.37)])
    v=np.vstack([shaft,cap])
    ids=np.zeros((len(v),4),int)
    ids[:,0]=np.where(v[:,2]>13,10,np.where(v[:,0]<43,4,5))
    w=np.zeros_like(ids,dtype=float)
    w[:,0]=1.
    a.surface=lambda:dict(v=v,joints=ids,weights=w)
    poses=[]
    for i in range(84):
        f=pose.Pose(a)
        t=2.*np.pi*i/84
        f.p[0]=np.array([np.sin(t)*10.,0,11.+3.*np.cos(t)])
        f.r[:]=pose.rz(.48*np.cos(t))
        if contact:f.r[6:11]=f.r[5]@pose.ry(-.84*(.5-.5*np.cos(t)))
        f.fk()
        poses.append(f)
    return timing.Motion(a,name,poses,1.7,True,{})


def sample():
    c=film('fall')
    p,r=c.matrices()
    openhook.open_arms(c)
    report=c.meta['hooks']['0']
    assert report['before_cm']<0 and report['after_cm']>1.6,report
    x,y=c.matrices()
    np.testing.assert_array_equal(x[:,:7],p[:,:7])
    np.testing.assert_array_equal(y[:,:6],r[:,:6])
    np.testing.assert_array_equal(y[:,11:],r[:,11:])
    for f in c.poses:
        reference=f.p.copy()
        f.fk()
        np.testing.assert_allclose(reference,f.p,atol=1.e-6)
        np.testing.assert_allclose(np.linalg.det(f.r),1.,atol=1.e-7)
    openhook.open_arms(c)
    np.testing.assert_array_equal(y,c.matrices()[1])
    for d in [film('fall',False),film('idle'),film('jump')]:
        if d.name=='jump':d.gun=3
        p,r=d.matrices()
        openhook.open_arms(d)
        assert not d.meta
        np.testing.assert_array_equal(p,d.matrices()[0])
        np.testing.assert_array_equal(r,d.matrices()[1])
    print('Flight clearance, loop, FK and no-contact checks passed',report)


if __name__=='__main__':sample()
