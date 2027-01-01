"""Free sleeves, landing support, action timing and unmodified prop checks."""
import numpy as np
import gestures,handplant,handpose,pose,timing


def actor():
    a=object.__new__(pose.Actor)
    a.kind='biped'
    a.h=176.
    a.aux={}
    a.names=['pelvis','head']+[j+s for s in 'RL' for j in ['shoulder','elbow','wrist','palm','knee','ankle','toe']]
    a.index={name:i for i,name in enumerate(a.names)}
    parents=[0,0]
    p=[[0,0,62],[31,0,74]]
    skin=[]
    colors=[]
    for s,sgn in [('R',1),('L',-1)]:
        n=len(p)
        parents.extend([0,n,n+1,n+2,0,n+4,n+5])
        p.extend([[24,sgn*22,49],[9,sgn*28,24],[32,sgn*22,10],[38,sgn*22,6],
                  [20,sgn*18,4],[-18,sgn*17,6],[-20,sgn*16,3]])
        for j,r in [(n+2,3.),(n+3,6.),(n+4,4.),(n+5,4.),(n+6,3.)]:
            for x in np.linspace(-2.,2.,7):
                for b in np.arange(24)*np.pi/12.:
                    skin.append(p[j]+np.array([x,np.cos(b)*r,np.sin(b)*r]))
                    colors.append([j,0,0,0])
    a.p=np.array(p,dtype='d')
    a.parent=np.array(parents)
    a.rel=a.p-a.p[a.parent]
    a.rel[0]=a.p[0]
    a.m=dict(v=np.array(skin,'f'),joints=np.array(colors,'u1'),
             weights=np.tile([1.,0.,0.,0.],(len(skin),1)),f=np.arange(len(skin)).reshape(-1,3))
    return a


def half_turn():
    from scipy.spatial.transform import Rotation
    mark=Rotation.from_euler('xyz',[.55,.31,-.46]).as_matrix()
    for hz in (24,60,120):
        x=np.linspace(-1.,2.,round(.277*hz)*3+1)
        weights=pose.ease(x)
        for side in (1.,-1.):
            swivel=side*(np.pi+.32*(x-.48))
            raw=Rotation.from_rotvec(swivel[:,None]*np.array([.6,0.,.8])).as_matrix()@mark
            short=timing.interp(raw,mark,weights)
            planted=handplant.settle(raw,mark,weights)
            def step(series):
                return np.linalg.norm(timing.vectors(series[1:]@series[:-1].swapaxes(1,2)),axis=1).max()
            assert step(short)>2.
            assert step(planted)*hz<20.
            np.testing.assert_array_equal(planted[(x<=0.)|(x>=1.)],short[(x<=0.)|(x>=1.)])
            normal=handplant.settle(raw,np.eye(3),weights*0.)
            np.testing.assert_allclose(normal,raw,atol=1.e-10)
            easy=Rotation.from_rotvec(.27*swivel[:,None]*np.array([.6,0.,.8])).as_matrix()@mark
            np.testing.assert_array_equal(handplant.settle(easy,mark,weights),timing.interp(easy,mark,weights))


def reversal():
    a=actor()
    for hz in [24,60,120]:
        frames=[]
        for theta in np.arange(hz)*(np.pi*2./hz):
            row=pose.Pose(a)
            for sign,s in [(1,'L'),(-1,'R')]:
                w=a.index['wrist'+s]
                h=a.index['palm'+s]
                forward=pose.unit(a.rel[w])
                offset=pose.unit(np.cross(forward,[0.,1.,0.]))
                sweep=timing.matrices(theta*offset)
                turn=timing.matrices(sign*theta*forward)
                row.r[w]=sweep@turn@pose.axis(a.rel[h],forward)
                row.r[h]=row.r[w]
            row.fk()
            frames.append(row)
        motion=timing.Motion(a,'walk',frames,1.,True,{})
        points,raw=motion.matrices()
        motion.gun=2
        handpose.finish(motion)
        np.testing.assert_array_equal(raw,motion.matrices()[1])
        assert not motion.meta
        motion.gun=-1
        handpose.finish(motion)
        p,r=motion.matrices()
        for s in 'RL':
            w=a.index['wrist'+s]
            h=a.index['palm'+s]
            rec=motion.meta['hand_edit'][s]
            assert rec['before']>179.99 and 31.<rec['after']<52.
            np.testing.assert_allclose(points[:,w],p[:,w],atol=1.e-8)
            np.testing.assert_allclose(r[:,w],r[:,h])
            np.testing.assert_allclose(np.linalg.det(r[:,w]),1.,atol=1.e-7)
            turn=timing.vectors(r[:,w]@np.roll(r[:,w],1,axis=0).transpose(0,2,1))
            assert np.linalg.norm(turn,axis=1).max()*hz<14.
        handpose.finish(motion)
        np.testing.assert_array_equal(r,motion.matrices()[1])


def drop():
    a=actor()
    n=81
    src=np.linspace(4.,97.,n)
    frames=[]
    for index in range(n):
        row=pose.Pose(a)
        row.p[0,2]+=81.*(1.-pose.ease((index-26)/4.))
        row.fk()
        frames.append(row)
    motion=timing.Motion(a,'down',frames,1.35,False,dict(clock={'frames':src.tolist()}))
    gestures.fall_timing(motion)
    timeline=np.array(motion.meta['clock']['frames'])
    np.testing.assert_allclose(timeline[[0,-1]],src[[0,-1]])
    assert np.min(np.diff(timeline))>0. and timeline.shape==src.shape
    p,r=motion.matrices()
    assert np.max(np.linalg.norm(np.diff(p[:,1],axis=0),axis=1))<9.5
    gestures.fall_timing(motion)
    np.testing.assert_array_equal(p,motion.matrices()[0])
    # A fall to the knees takes load through each planted glove.
    motion.meta['foot_roll']='supported forward landing'
    handpose.finish(motion)
    p,r=motion.matrices()
    for side in 'RL':
        record=motion.meta['hand_edit'][side]
        assert record['error_cm']<.3 and record['slide_cm']<.08
        assert len(record['settle'])==n and record['settle'][-1]==1.
        w=a.index['wrist'+side]
        np.testing.assert_allclose(p[-1,w],p[-13,w],atol=.08)
        assert np.min(np.linalg.det(r[:,w]))>.999999


def fingers():
    from test_phalanges import Model
    import handtree,phalanges
    a=Model()
    template=a.aux['handFans']['L']
    reflected=handtree.other_hand(a.meta,a.data,template)
    assert reflected and reflected['side']=='R' and reflected['matched']=='L'
    assert reflected['fraction95']<.01
    np.testing.assert_allclose(reflected['axes'],a.aux['handFans']['R']['axes'],atol=.01)
    # The same cue cannot fabricate a corresponding missing finger.
    different=a.data.copy()
    different['v']=a.data['v'].copy()
    tip=np.array(reflected['digits'][-1][-1])
    near=np.linalg.norm(different['v']-tip,axis=1)<4.
    assert np.sum(near)>16
    different['v'][near]+=[8.,10.,18.]
    assert handtree.other_hand(a.meta,different,template) is None
    h=phalanges.basis(a,0)
    aim=np.diag([1.,-1.,-1.])@h.hand.T
    R,pressure=handplant.pressure(a,h,aim,.31*h.length)
    assert pressure is not None
    np.testing.assert_allclose(np.linalg.det(R),1.,atol=.000001)
    offset=handplant.contact_shift(a,h,R,pressure,h.ids)
    field=-(a.data['v'][h.ids]-a.p[h.wrist])@R[2]
    labels=h.influence.reshape(-1,h.count,3).sum(2)
    before,after=[],[]
    for finger in labels.T:
        before.append(field[finger>.5].max())
        after.append((field-offset)[finger>.5].max())
    print('Pad depth range',round(float(np.ptp(before)),3),'to',round(float(np.ptp(after)),3))
    assert np.ptp(after)<np.ptp(before)*.2
    q=pose.Pose(a)
    info={'hand_edit':{'R':{'settle':[0.,.25,.7,1.],'press':pressure.tolist()}}}
    datum=dict(poses=[q for _ in range(4)],edit=info,length=.15,loop=False,weapon=-1)
    _,result,_=phalanges.bake(a,{'down':datum})
    applied=result['down']['poses'][-1]
    first=a.index['fingerR0']
    np.testing.assert_allclose(applied.r[first:first+h.size],h.hand@h.rotations(pressure)@h.hand.T,atol=1.e-6)


def tail():
    import seated
    # One high heel, an elbow and an asymmetric tail. Recover the tilted
    # ground plane even with a dense cloud well above the lower surface.
    slopes=np.array([.138,-.071])
    xy=np.array([[-22.,-19.],[22.,-19.],[0.,31.]])
    box=np.c_[xy,4.-xy@slopes]
    rng=np.random.default_rng(711)
    points=np.vstack([box,rng.uniform([-15.,-12.,12.],[16.,17.,34.],(440,3))])
    fit=seated.support(points,np.array([0.,0.,31.]),19.,np.zeros(2))
    np.testing.assert_allclose(fit,slopes,atol=1.e-6)
    stable=seated.support(points,np.array([100.,45.,31.]),9.,np.zeros(2))
    assert np.isfinite(stable).all() and np.linalg.norm(stable)<.422


if __name__=='__main__':
    half_turn()
    reversal()
    drop()
    fingers()
    tail()
    print('Free-wrist singularities, held contacts, mirrored chains, action clock and two-hand landing passed')
