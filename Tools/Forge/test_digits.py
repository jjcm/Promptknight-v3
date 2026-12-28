"""Synthetic hollows, rigid mittens and independently animated knuckles."""
from types import SimpleNamespace
import numpy as np
import digits,pose,palmfit


class Model:
    kind='biped'
    def __init__(self,solid=False):
        self.names=['root','wristR','palmR','wristL','palmL']
        self.p=np.array([[0.,0.,0.],[5,27,2],[5,27,-7],[5,-27,2],[5,-27,-7]])
        self.parent=np.array([0,0,1,0,3])
        self.index={s:i for i,s in enumerate(self.names)}
        self.rel=self.p-self.p[self.parent]
        v=[];f=[];n=[];ids=[]
        for k,palm in enumerate([2,4]):
            for radius in ([.42] if solid else [.261,.483]):
                sign=np.array([1.,1.-k*2,1.])
                start=len(v)
                for i,x in enumerate(np.linspace(-.59,.94,23)):
                    for j,y in enumerate(np.arange(48)*np.pi/24):
                        normal=np.array([0.,np.cos(y),np.sin(y)])*sign
                        v.append(self.p[palm]+9.*(normal*radius+sign*[x,-.43,-.14]))
                        ids.append(palm)
                        n.append(normal*(-1. if radius<.4 else 1.))
                        if not i:continue
                        a=start+48*i+j
                        b=start+48*i+(j+1)%48
                        f.extend([[a-48,b-48,b],[a-48,b,a]])
        # Split UV vertices across a knuckle, including one representative
        # that has no area and is skipped by the original sample selection.
        v.extend(v[:1104]);ids.extend(ids[:1104]);n.extend(n[:1104])
        self.data=dict(v=np.array(v),n=np.array(n),f=np.array(f),
                       weights=np.tile(np.array([1.,0.,0.,0.]),(len(v),1)),
                       joints=np.array(ids)[:,None]*np.array([[1,0,0,0]]))
    def surface(self):return self.data
    def length(self,name):return np.linalg.norm(self.rel[self.index[name]])


def run():
    solid=Model(True)
    assert digits.inspect(solid,0) is None and digits.inspect(solid,1) is None
    before=solid.p.copy()
    same,clips,report=digits.bake(solid,{'idle':{}})
    assert same is solid and not report and np.array_equal(before,same.p)
    model=Model()
    r,l=(digits.inspect(model,k) for k in range(2))
    assert r and l and r.inward>.96 and l.inward>.96
    assert np.allclose(r.anchors*[1,-1,1],l.anchors)
    assert np.all(r.influence>=0.) and np.max(r.influence.sum(1))<=1.00001
    assert np.allclose(r.influence,l.influence)
    X=model.data['v'][r.indices]-model.p[r.palm]
    hold=np.array([.04,-.07,.1,-.09,.11,-.06,.06,.035])
    press=hold.copy()
    press[3]-=.17
    np.testing.assert_allclose(r.flex(X,hold)*[1,-1,1],l.flex(X*[1,-1,1],hold))
    settings=dict(hold=hold.tolist(),press=press.tolist(),original=[],after=[],peak=[])
    n=31
    Q=pose.rz(.43)@pose.ry(-.82)
    def edit(armed):
        return dict(poses=[SimpleNamespace(p=model.p@Q.T,r=np.repeat(Q[None],5,axis=0))
                  for _ in range(n)],length=.6,weapon=2,loop=False,
                  mechanism=np.stack([np.sin(np.linspace(0,np.pi,n))**2]*2,1),
                  edit={'digits':{'L':settings,'R':settings}} if armed else {})
    clips={'idle':edit(False),'fire_rifle':edit(True),'reload_rifle':edit(True)}
    model,takes,report=digits.bake(model,clips)
    assert set(report)=={'R','L'} and len(model.names)==13
    assert len(clips['idle']['poses'][0].p)==5
    m=model.surface()
    assert np.max(m['joints'])<len(model.names)
    np.testing.assert_allclose(m['weights'].sum(1),1.)
    for label in ['joints','weights']:
        np.testing.assert_allclose(m[label][:1104],m[label][-1104:])
    for glove,side in [(r,'R'),(l,'L')]:
        ii=[model.index['digit'+side+str(i)] for i in range(4)]
        assert (model.parent[ii]==glove.palm).all()
        for name,take in takes.items():
            poses=take['poses']
            assert all(np.allclose(frame.p[ii],model.p[ii]@Q.T) for frame in poses)
            idle=np.broadcast_to(Q,(4,3,3))
            seated=Q@glove.rotations(hold)
            for frame in (poses[0],poses[-1]):
                np.testing.assert_allclose(frame.r[ii],idle if name=='idle' else seated)
            if name=='idle':continue
            if side=='R' and name=='fire_rifle':
                assert np.linalg.norm(poses[n//2].r[ii[1]]-seated[1])>.21
                assert np.allclose(poses[n//2].r[ii[2:]],seated[2:])
            elif side=='L' and name=='reload_rifle':
                np.testing.assert_allclose(poses[n//2].r[ii],idle)
            else:
                np.testing.assert_allclose(poses[n//2].r[ii],seated)
    print('Checked mirrored openings, closed mittens, UV seams, wrist space, recoil and reload')


if __name__=='__main__':run()
