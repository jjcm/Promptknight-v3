"""Exercise the C++ surface fit on a single bad pose hiding between samples."""
from types import SimpleNamespace as NS
import numpy as np
import tension,influences


def fixture():
    names=['pelvis','chest','head','elbowR','palmR','ankleR']
    p=np.array([[0.,0.,80.],[0.,0.,108.],[0.,0.,130.],[0.,0.,93.],[0.,0.,82.],[0.,0.,4.]])
    # Small sleeve patch with a duplicated UV seam and a free fitting slot.
    v=np.array([[0.,10.,95.],[0.,10.6,95.],[.85,11.,95.],[.72,9.3,95.],[0.,10.,95.],
                [0.,1.,3.],[0.,1.,146.],[1.,2.,80.],[0.,3.,146.],[0.,5.,3.],[3.,4.,146.]],'f')
    j=np.zeros((len(v),4),'u1')
    j[:,0]=[1,3,3,1,1,5,2,4,2,5,2]
    m=dict(v=v,joints=j,weights=np.tile(np.array([1.,0.,0.,0.],'f'),(len(v),1)),
           f=np.array([[0,1,2],[4,2,3],[5,9,7],[6,8,10]]))
    index={name:i for i,name in enumerate(names)}
    a=NS(kind='biped',h=160.,size=np.array([34.,110.,160.]),index=index,names=names,
         p=p,at=lambda name:p[index[name]],surface=lambda:m,parent=np.array([-1,0,1,1,3,0]))
    frames=[NS(r=np.tile(np.eye(3),(len(p),1,1)),p=p.copy()) for _ in range(155)]
    frames[49].r[3]=np.diag([-1.,-1.,1.])
    frames[49].weapon=np.array([1.,.5,3.2])
    return a,frames


def assert_valid(a):
    m=a.surface()
    for w,j in zip(m['weights'],m['joints']):
        assert abs(w.sum()-1.)<1.e-6 and np.min(w)>=0.
        assert len(np.unique(j[w>0]))==np.sum(w>0)
    assert np.all(influences.quantize(a).sum(1)==255)


def check():
    a,frames=fixture()
    v=a.surface()
    copy={k:x.copy() for k,x in v.items()}
    assert [id(q) for q in tension.extremes(frames,3)]==[id(frames[j]) for j in [0,49]]
    stationary=tension.fit(a,[dict(poses=frames[:30])])
    assert stationary['points']==0
    for k,x in copy.items():np.testing.assert_array_equal(v[k],x)
    stats=tension.fit(a,[dict(poses=frames)],samples=3)
    assert stats['before']>17. and stats['remaining']<3. and stats['points']>=2,stats
    for k in ('joints','weights'):
        np.testing.assert_array_equal(v[k][0],v[k][4])
        np.testing.assert_array_equal(v[k][5:],copy[k][5:])
    for k in ('v','f'):np.testing.assert_array_equal(v[k],copy[k])
    np.testing.assert_array_equal(frames[49].weapon,[1.,.5,3.2])
    assert_valid(a)
    # A reprojected body starts from learned weights. Only move the
    # requested fraction of the original solve, including duplicated seams.
    b,frames=fixture()
    partial=tension.fit(b,[dict(poses=frames)],samples=3,relaxation=.56)
    assert 0.<partial['peak']<stats['peak']
    np.testing.assert_allclose(partial['peak'],stats['peak']*.56,rtol=.001)
    assert_valid(b)
    for k in ('weights','joints'):
        np.testing.assert_array_equal(b.surface()[k][0],b.surface()[k][4])
    for value in (-.01,0.,1.001,np.nan):
        with np.testing.assert_raises(ValueError):tension.fit(b,[],relaxation=value)
    # Common root motion cannot change the edge metric.
    b,frames=fixture()
    for i,f in enumerate(frames):f.p+=np.array([24.,0.,-2.4])*i
    tension.fit(b,[NS(poses=frames)],samples=3)
    for k in ('joints','weights'):np.testing.assert_allclose(b.surface()[k],v[k],atol=1.e-6)
    # The virtual attachment must not be published or counted as a face.
    b,frames=fixture()
    mount=dict(edges=np.array([[1,2],[2,0],[0,1]]),remove=np.zeros(len(v['v']),bool),
               seat=np.array([0.,10.,94.]),radius=4.)
    result=tension.fit(b,[dict(poses=frames)],mount=mount)
    assert result['remaining']<2.8 and result['peak']>5.,result
    assert_valid(b)
    for k in ('v','f'):np.testing.assert_array_equal(b.surface()[k],copy[k])


if __name__=='__main__':
    check()
    print('Brief sleeve spike, spare weights, UV seam, root drift, fixed grip, sole and pendant checks passed')
