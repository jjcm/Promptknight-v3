"""Test both hands, incomplete scans, seam welding, contact and FK."""
from pathlib import Path
from types import SimpleNamespace
import numpy as np
from scipy.spatial.transform import Rotation
import handtree,phalanges,grasp,palmfit,pose


class Model:
    kind='biped'
    def __init__(self,count=5):
        self.names=['root']
        parent=[-1]
        rest=[[0.,0.,77.]]
        vertices=[];faces=[];joints=[];normals=[]
        for k,side in enumerate('RL'):
            hand=np.array([[0.,0.,1.],[.8,.6,0.],[-.6,.8,0.]])
            hand[1]*=1.-2*k
            center=np.array([0.,58.*(1-2*k),81.])
            n=len(self.names)
            self.names+=[b+side for b in ('shoulder','elbow','wrist','palm')]
            parent.extend([0,n,n+1,n+2])
            rest.extend(center+np.outer([-43.,-19.8,7.7,14.3],hand[:,0]))
            def tube(start,end,steps,cols,radius,link):
                along=pose.unit(np.array(end)-start)
                basis=pose.frame(along,[.046,0.,1.])
                first=len(vertices)
                for i,t in enumerate(np.linspace(0.,1.,steps)):
                    for j,theta in enumerate(np.linspace(0.,np.pi*2,cols,endpoint=False)):
                        y,z=radius(t)
                        normal=basis@[0.,np.cos(theta),np.sin(theta)]
                        rel=basis@[0.,y*np.cos(theta),z*np.sin(theta)]
                        x=(1.-t)*np.array(start)+t*np.array(end)
                        vertices.append(center+hand@(x+rel))
                        normals.append(hand@normal)
                        joints.append(link)
                        if i:
                            a=first+i*cols+j
                            b=first+i*cols+(j+1)%cols
                            faces.extend([[a-cols,b-cols,a],[b-cols,b,a]])
            tube([-20.,0.,0.],[10.,0.,0.],61,18,
                 lambda t:(np.interp(t,[0.,.5,.64,.86,1.],[4.85,4.42,2.94,4.611,5.36]),
                           np.interp(t,[0.,.5,.64,.86,1.],[4.15,3.68,2.63,2.22,1.36])),n+1)
            for i,(start,end) in enumerate([([5.,2.89,.23],[8.44,11.95,7.04]),
                    ([9.,3.89,0.],[19.1,6.03,.31]),([9.6,1.36,0.],[20.8,1.41,.2]),
                    ([9.4,-1.43,0.],[18.4,-2.37,.08]),([9.1,-3.97,0.],[14.98,-6.21,.11])][:count]):
                tube(start,end,21,10,lambda t:[(1.25 if not i else 1.09)*min(1.,5.7*(1.04-t))]*2,n+3)
        # A duplicated triangle corner should not lose arm ownership.
        f=np.array(faces)
        ids=f[::11,1].copy()
        f[::11,1]=len(vertices)+np.arange(len(ids))
        j=np.r_[joints,np.asarray(joints)[ids]][:,None]*np.array([1,0,0,0])
        self.data=dict(v=np.vstack([vertices,np.array(vertices)[ids]]),joints=j,
                       n=np.vstack([normals,np.array(normals)[ids]]),f=f,
                       weights=np.tile([1.,0.,0.,0.],(len(j),1)))
        self.meta=dict(names=self.names,rest=np.asarray(rest).tolist(),spec={'rig':'biped'},aux={})
        self.aux=self.meta['aux']
        self.index={name:i for i,name in enumerate(self.names)}
        self.parent=np.array(parent)
        self.original=np.asarray(rest)
        handtree.fit(self.meta,self.data)
        self.p=np.array(self.meta['rest'])
        self.rel=self.p-self.p[self.parent]
        self.rel[0]=self.p[0]
    def surface(self):return self.data
    deform=pose.Actor.deform


def nested_thumb():
    # Two almost coincident shells on a thin glove. Its short thumb ends
    # inside the four-finger web. No single cut yields all five fingers.
    from scipy.sparse import coo_matrix,block_diag
    xyz=[]
    edges=[]
    def branch(r0,r1,x,parent):
        previous=parent
        for t in np.linspace(r0,r1,51):
            idx=len(xyz)
            xyz.append([x*t**2,np.sqrt(t*t-x*x*t**4),.0])
            if previous>=0:edges.append((previous,idx))
            previous=idx
        return previous
    wrist=branch(.07,.408,0.,-1)
    branch(.414,.651,.64,wrist)
    fan=branch(.414,.698,-.115,wrist)
    for x in (-.32,-.17,.06,.21):branch(.703,.991,x,fan)
    points=np.array(xyz)
    row,col=zip(*edges)
    graph=coo_matrix((np.ones(len(edges)),(row,col)),shape=(len(xyz),)*2)
    shells=block_diag([graph,graph],format='csr')
    vertices=np.vstack([points,points+[0.,0.,.015]])
    runs=handtree._separation(shells,vertices,np.linalg.norm(vertices,axis=1),1.)
    complete=[g for count,t,g in runs if count==5 and t>.7]
    assert len(complete)>=4
    radii=[np.linalg.norm(vertices[ids],axis=1).max() for ids in complete[0]]
    assert .64<min(radii)<.66 and sum(r>.98 for r in radii)==4
    # Distinct sets of lobes should never be fused just because they
    # contain similar numbers of vertices.
    for shift in (.4,.7):
        split=np.vstack([points,points+[0.,0.,shift]])
        runs=handtree._separation(shells,split,np.tile(np.linalg.norm(points,axis=1),2),1.)
        assert not any(k==5 for k,_,_ in runs)


def run():
    nested_thumb()
    assert 'handFans' not in Model(2).aux
    cartoon=Model(4)
    assert all(phalanges.basis(cartoon,k).count==4 for k in range(2))
    a=Model()
    left,right=phalanges.basis(a,1),phalanges.basis(a,0)
    assert left.count==right.count==5
    np.testing.assert_allclose(left.chains,right.chains,atol=.091)
    for i,h in enumerate((right,left)):
        assert np.linalg.norm(a.p[h.wrist]-a.original[h.wrist])>6.
        assert h.influence.min()>=-1.e-7
        assert np.all(h.influence.max(0)>.4)
        assert np.max(h.influence.sum(1))<=1.00001
        r=h.rotations(h.straight)
        np.testing.assert_allclose(h.place(r),h.rest,atol=1.e-5)
        np.testing.assert_allclose(h.joints(r),h.chains,atol=1.e-5)
        assert abs(np.linalg.det(h.hand)-(1.-2*i))<1.e-5
    # Exercise the same sampled solid, flexion and gradients as production.
    fit=grasp.Fit(a,right,0,0,.84)
    x=np.linspace(-.035,.131,len(fit.zero))
    energy,grad=fit.gradient(x)
    rng=np.random.default_rng(217)
    for step in rng.normal(size=(5,len(x))):
        direction=pose.unit(step)
        h=1.e-6
        delta=(fit.gradient(x+direction*h)[0]-fit.gradient(x-direction*h)[0])/(2*h)
        assert abs(grad@direction-delta)<.003*max(2.,abs(delta)),(grad@direction,delta)
    # Distal bones must reproduce the positions predicted by the solver.
    hands=[right,left]
    tracks={}
    for name in ('aim_pistol','fire_pistol','reload_pistol','idle'):
        edits={}
        if name!='idle':
            edits['fingers']={}
            for k,digit in enumerate(hands):
                c,A,q=grasp.seed(digit,0,k,.84)
                press=q.copy()
                press[9]+=.14
                info=dict(contact=[],hold=q.tolist(),press=press.tolist(),loaded=[],pull_cm=.36)
                if k and name=='reload_pistol':
                    info['regrip']=grasp.seed(digit,0,k,.84,True)[2].tolist()
                edits['fingers'][digit.key]=info
        frames=[pose.Pose(a) for _ in range(12)]
        for i,p in enumerate(frames):
            p.mount(0,np.array([26.-np.sin(i*.38),0.,93.]),pose.ry(i*.007),.84)
            for h in hands:
                p.r[h.wrist]=p.r[h.palm]=pose.rx(.5)@pose.ry(-.712)
                p.p[h.palm]=p.p[h.wrist]+p.r[h.wrist]@a.rel[h.palm]
        tracks[name]=dict(poses=frames,length=.223,weapon=-1 if name=='idle' else 0,edit=edits)
    n=len(a.names)
    a,results,summary=phalanges.bake(a,tracks)
    assert len(a.names)==n+30 and summary['R']['chains']==5
    weights=a.data['weights']
    np.testing.assert_allclose(weights.sum(1),1.,atol=1.e-6)
    assert np.min(weights)>=0.
    for name,track in results.items():
        poses=track['poses']
        for h in hands:
            info=track['edit'].get('fingers',{}).get(h.key)
            ang=phalanges.action(h,name,track,info)
            if name=='fire_pistol' and h is right:assert np.ptp(ang[:,9])>.02
            if name=='reload_pistol' and h is left:assert np.ptp(ang[:,7])>.08
            for i,p in enumerate(poses):
                q=p.p[1:]-p.p[a.parent[1:]]
                np.testing.assert_allclose(np.linalg.norm(q,axis=1),np.linalg.norm(a.rel[1:],axis=1),atol=1.e-6)
                skin=a.deform(p)['v'][h.ids]
                prediction=p.p[h.palm]+h.place(h.rotations(ang[i]))@(p.r[h.palm]@h.hand).T
                distal=h.influence.sum(1)>.027
                err=np.linalg.norm(skin-prediction,axis=1)[distal]
                assert np.quantile(err,.97)<.085,(name,h.key,i,np.quantile(err,[.5,.9,.97,.99,1.]))
    print('Open hand mirrors, finger branches, field derivative, contact skin, action timing and local joint transforms passed')


if __name__=='__main__':run()
