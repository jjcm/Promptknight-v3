"""Synthetic density, neckline, shared joint and hand-marker fixtures on Sabin."""
import numpy as np
import deltoid,pose,timing,torso


def mushroom():
    import trimesh
    def sample(radius=.30,legs=2,left=True):
        parts=[]
        def link(p,q,r):
            parts.append(trimesh.creation.cylinder(radius=r,segment=np.array([p,q]),sections=23))
        head=trimesh.creation.icosphere(subdivisions=3)
        head.vertices=head.vertices*[radius,radius,.37]+[0.,0.,.63]
        head.vertices[:,2]=np.maximum(head.vertices[:,2],.57)
        parts.append(head)
        link([0,0,.128],[0,0,.57],.104)
        for side in (-1,1):
            if left or side==1:link([0.,.061*side,.487],[0.,.36*side,.216],.048)
            if legs==2 or side==1:link([0.,.076*side,.0],[0.,.076*side,.155],.054)
        return trimesh.util.concatenate(parts)
    spec=dict(original='A mushroom creature with a red cap',rig='biped')
    a=sample()
    for h in (1.,150.):
        rec=torso.oversized(a.vertices*h,a.faces,h,.313,.788,spec)
        assert rec and rec['area_fit'] and .50<rec['base']/h<.58
        assert .4<rec['shoulder']/h<.47 and .09<rec['stalk']['opening']/h<.15
        assert .19<rec['stalk']['hip']/h<.256
    for controls in (dict(original='A person'),dict(rig='quadruped'),dict(landmarks={'head':[0.,0.,.4]}),
                     dict(original='A man wearing a mushroom hat')):
        assert torso.oversized(a.vertices,a.faces,1.,.313,.788,dict(spec,**controls)) is None
    for shape in (sample(radius=.166),sample(legs=1),sample(left=False)):
        assert torso.oversized(shape.vertices,shape.faces,1.,.313,.788,spec) is None


def oversized():
    import trimesh
    def make(head):
        parts=[]
        def sphere(p,r,level):
            obj=trimesh.creation.icosphere(subdivisions=level)
            obj.vertices=obj.vertices*np.asarray(r)+p
            parts.append(obj)
        def link(p,q,r):
            parts.append(trimesh.creation.cylinder(radius=r,segment=np.array([p,q]),sections=9))
        sphere([0.,0.,.765],head,5)
        sphere([0.,0.,.445],[.047,.052,.125],2)
        link([0,0,.538],[0,0,.623],.031)
        for side in [-1,1]:
            link([0,.023*side,.545],[0,.217*side,.392],.034)
            sphere([0,.222*side,.367],[.04,.048,.069],1)
        return trimesh.util.concatenate(parts)
    a=make([.164,.18,.199])
    p,f=a.vertices,a.faces
    np.testing.assert_array_equal(torso.silhouette(p,f,2400),torso.silhouette(p,f,2400))
    for h in (81.,150.,193.):
        rec=torso.oversized(p*h,f,h,.343,.759)
        assert rec and rec['area_fit']
        assert .536<rec['base']/h<.605
        assert .045<rec['socket']/h<.109
        assert .474<rec['shoulder']/h<.565
    small=make([.071,.074,.199])
    assert torso.oversized(small.vertices,small.faces,1.,.34,.757) is None


def big():
    a=object.__new__(pose.Actor)
    a.kind='biped'
    a.aux={}
    a.h=195.
    a.names=['pelvis','chest','neck','head']
    p=[[0,0,90],[0,0,141],[0,0,158],[0,0,167]]
    parents=[0,0,1,2]
    for s,sign in [('R',1),('L',-1)]:
        k=len(p)
        p.extend([[1,sign*7,154],[1,sign*27,153],[-6,sign*51,135],[3,sign*72,108],[3,sign*81,99]])
        parents.extend([1,k,k+1,k+2,k+3])
        a.names.extend([n+s for n in ['clavicle','shoulder','elbow','wrist','palm']])
    a.p=np.asarray(p,dtype='d')
    a.index={s:i for i,s in enumerate(a.names)}
    a.parent=np.asarray(parents)
    a.rel=a.p-a.p[a.parent]
    a.rel[0]=a.p[0]
    outer=np.array([[x,y,z] for x in (24.,-24.) for y in np.arange(-26,27,1.)
                    for z in np.arange(134,173,1.)])
    base=np.tile([1.,0.,0.,0.],(len(outer)*3,1))
    j=np.zeros(base.shape,'u1')
    j[:len(outer),0]=np.where(outer[:,1]>0.,a.index['shoulderR'],a.index['shoulderL'])
    j[len(outer):,0]=1
    a.m=dict(v=np.vstack((outer,outer*[.997,1,1],outer)),joints=j,weights=base)
    return a


def seam():
    a=big()
    m=a.m
    assert deltoid.strength(a)>.99
    assert deltoid.seam(a,m)>150
    np.testing.assert_allclose(m['weights'].sum(1),1.)
    k=len(m['v'])//3
    for key in ['joints','weights']:
        left,inner,right=np.split(m[key],3)
        np.testing.assert_allclose(left,right)
    dense=np.zeros((3*k,len(a.names)))
    np.add.at(dense,(np.arange(3*k)[:,None],m['joints']),m['weights'])
    narrow=(abs(m['v'][:k,1])<18)&(m['v'][:k,2]>155)&(m['v'][:k,2]<164)
    assert np.max(abs(dense[:k][narrow]-dense[k:2*k][narrow]))<.052
    a.aux['torso']={'shell':True}
    assert deltoid.seam(a,m)==0


def shoulders():
    a=big()
    for hz in (30,60,120):
        shots=[]
        for x in np.linspace(0,1,hz+1):
            frame=pose.Pose(a)
            alpha=np.pi*pose.ease(x)*.42
            for s,sign in [('R',1),('L',-1)]:
                frame.r[a.index['shoulder'+s]]=pose.rx(sign*alpha)
                frame.r[a.index['elbow'+s]]=pose.ry(.87 if sign>0 else -.56)@pose.rx(.89*sign*alpha)
            frame.fk()
            shots.append(frame)
        q=timing.Motion(a,'win',shots,1.,False,{})
        before,rot=q.matrices()
        q.gun=3
        deltoid.follow(q)
        np.testing.assert_array_equal(q.matrices()[1],rot)
        q.gun=-1
        deltoid.follow(q)
        after,turn=q.matrices()
        for s in 'RL':
            for label in ('wrist','palm'):
                k=a.index[label+s]
                np.testing.assert_allclose(before[:,k],after[:,k],atol=1.e-7)
                np.testing.assert_array_equal(rot[:,k],turn[:,k])
            k=a.index['shoulder'+s]
            delta=after[:,k,2]-before[:,k,2]
            if s=='R':assert 2.1<delta[-1]<5.4
            else:assert 0.<delta.max()<.7  # extended elbow runs out of reach
            np.testing.assert_allclose(before[0,k],after[0,k])
        np.testing.assert_allclose(np.linalg.det(turn),1.,atol=1.e-7)
        assert np.max(np.linalg.norm(np.diff(after,axis=0),axis=-1))*hz<145.


if __name__=='__main__':
    mushroom()
    oversized()
    seam()
    shoulders()
    print('Sparse sleeves, oversize head, neck layers and overhead wrist markers passed')
