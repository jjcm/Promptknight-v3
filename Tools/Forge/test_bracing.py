"""An artificial stock contact with a short support arm and a loose grip hand."""
from types import SimpleNamespace
import numpy as np
import pose,bracing
from timing import Motion


def example():
    from pathlib import Path
    joints=['pelvis','waist','chest','neck','head']
    parent=[0,0,1,2,3]
    xyz=[[-38,-12,-32],[-36,-11,-21],[-36,-12,0],[-35,-11,20],[-37,-10,31]]
    for k,arm in zip('RL',[
        [[-38,-10,6],[-36,5,5],[-26,13,-14],[-8,5,-6],[-3,5,-5]],
        [[-37,-25,6],[-19,-23,4],[5,-25,7],[26,-8,-4],[28,-3,-1]]]):
        parent.extend([2]+list(range(len(joints),len(joints)+4)))
        xyz.extend(arm)
        joints.extend(b+k for b in ['clavicle','shoulder','elbow','wrist','palm'])
    a=SimpleNamespace(names=joints,index={x:i for i,x in enumerate(joints)},
        p=np.array(xyz,float),h=176.,parent=np.array(parent),kind='biped',face_pts=np.array([[0.,0.,0.]]))
    a.rel=a.p-a.p[a.parent];a.at=lambda name:a.p[a.index[name]]
    rng=np.random.default_rng(613)
    n=122
    v=(rng.random((n,3))-.5)*[.89,3.8,5.] + [-29.28,.17,6.3]
    j=np.tile([a.index['clavicleR'],a.index['chest'],0,0],(n,1))
    w=np.tile([.77,.23,0.,0.],(n,1))
    a.surface=lambda:dict(v=v,joints=j,weights=w)
    poses=[]
    for i in range(14):
        p=pose.Pose(a)
        p.mount(2,np.array([.11,.302,0.])*np.sin(i*2*np.pi/14.),np.eye(3),1.)
        poses.append(p)
    return a,Motion(a,'carry_rifle',poses,.39,True,{},0.,2)


def test():
    a,clip=example()
    M=bracing.Frame(clip);before=M.near();M.model()
    v,_,r,_,_,_=M.pose(M.torch.from_numpy(M.phase))
    np.testing.assert_allclose(v.numpy(),M.points,atol=1.e-7)
    assert (r-M.eye).abs().max()<1.e-7
    # Trial the full LBS Jacobian on a nonzero rotation.
    delta=np.zeros_like(M.phase)
    delta[:,3]=.17;delta[:,4]=-.085;delta[:,5]=.1;delta[:,11]=.18
    assert M.apply(delta)
    import inspect_motion
    p,r=clip.matrices()
    pos=inspect_motion.vertices(a,p,r,M.ids)
    g=np.stack([q.weapon for q in clip.poses])
    which=np.searchsorted(np.sort(M.ids),M.rank)
    dense=pos[:,np.argsort(M.ids)]-g[:,None]
    actual=np.take_along_axis(dense,which[:,:,None],axis=1)
    predicted=M.pose(M.torch.from_numpy(delta))[0].numpy()
    np.testing.assert_allclose(actual,predicted,atol=.0001)
    M.reset()
    result=bracing.fit(clip)
    assert result and result['clearance_after_cm']>-.27
    for f in clip.poses:
        np.testing.assert_allclose(f.weaponR,np.eye(3),atol=1.e-8)
        np.testing.assert_allclose(f.at('palmR')-f.weapon,a.at('palmR')-M.g[clip.poses.index(f)],atol=1.e-7)
        for i,j in enumerate(a.parent):
            if i:np.testing.assert_allclose(f.p[i],f.p[j]+f.r[j]@a.rel[i],atol=1.e-6)
    print('Bracing',result)


def reloading():
    """The distal cuff follows the magazine, with an exact two-link reach."""
    import cuff
    a,clip=example()
    a.length=lambda name:np.linalg.norm(a.rel[a.index[name]])
    M=cuff.Cuff.__new__(cuff.Cuff)
    M.s,M.e,M.w,M.h=[a.index[k+'L'] for k in ('shoulder','elbow','wrist','palm')]
    M.p,M.r=clip.matrices()
    M.rot=np.stack([q.weaponR for q in clip.poses])
    M.catch=np.sin(np.linspace(0.,np.pi,len(M.p)))**2
    M.pivot=M.p[:,M.h]+[1.,2.,.71]
    M.length=[a.length(k+'L') for k in ('elbow','wrist')]
    M.a=a
    trial=M.candidate(np.array([-.029,.043,.136]),.22)
    assert trial is not None
    p,r=trial
    # The moving part and the two extrema of a shot are undisturbed.
    np.testing.assert_allclose(p[[0,-1]],M.p[[0,-1]])
    np.testing.assert_allclose(r[[0,-1]],M.r[[0,-1]])
    assert np.linalg.norm(p[7,M.e]-M.p[7,M.e])>.01
    for i,j in enumerate(a.parent):
        if i:np.testing.assert_allclose(p[:,i],p[:,j]+r[:,j]@a.rel[i],atol=1.e-6)
    np.testing.assert_allclose(np.linalg.det(r),1.,atol=1.e-6)
    assert M.candidate(np.array([-.029,.043,.136]),277.) is None
    print('Cuff contact anchor, shot boundaries, reach and FK passed.')


if __name__=='__main__':
    test()
    reloading()
