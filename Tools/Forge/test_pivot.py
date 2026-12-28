"""Synthetic two-view occlusion, limb transport and planted squat tests."""
import numpy as np
import feet,pose,pivot,timing


def player():
    a=object.__new__(pose.Actor)
    a.h=170.
    a.kind='biped'
    a.aux={}
    a.names=[]
    xyz=[]
    parent=[]
    def link(name,p,j=None):
        parent.append(a.names.index(j) if j else 0)
        a.names.append(name)
        xyz.append(p)
    link('pelvis',[0,0,90])
    link('waist',[0,0,111],'pelvis')
    link('chest',[0,0,131],'waist')
    link('neck',[0,0,142],'chest')
    link('head',[0,0,151],'neck')
    link('crest',[0,0,172],'head')
    for s,k in pose.SIDES:
        link('shoulder'+s,[1,21*k,135],'chest')
        link('elbow'+s,[-3,29*k,108],'shoulder'+s)
        link('wrist'+s,[5,34*k,83],'elbow'+s)
        link('palm'+s,[8,35*k,76],'wrist'+s)
        link('hip'+s,[0,10*k,90],'pelvis')
        link('knee'+s,[2,10*k,46],'hip'+s)
        link('ankle'+s,[0,11*k,7],'knee'+s)
        link('toe'+s,[13,11*k,3],'ankle'+s)
    a.p=np.array(xyz,float)
    a.parent=np.array(parent)
    a.rel=a.p-a.p[a.parent]
    a.rel[0]=a.p[0]
    a.index={n:i for i,n in enumerate(a.names)}
    return a


def test_pivot(hz,action='turn',depth=1.):
    a=player()
    ix=a.index
    rows=[]
    for t in np.linspace(0.,1.,hz+1):
        f=pose.Pose(a)
        amount=np.sin(t*np.pi)**2*depth
        for name,angle in [('pelvis',1.13),('waist',1.38),('chest',1.59),
                           ('neck',-.95),('head',-1.53),('crest',-1.48)]:
            f.r[ix[name]]=pose.rz(angle*amount)@pose.ry(.081*amount)
        for s,k in pose.SIDES:
            for name in ('hip','knee','ankle','toe'):
                f.r[ix[name+s]]=f.rot('pelvis')@pose.rx(-k*.149*amount)
            for name in ('shoulder','elbow','wrist','palm'):
                f.r[ix[name+s]]=f.rot('chest')@pose.rx(-k*.32*amount)
        f.fk()
        rows.append(f)
    clip=timing.Motion(a,action,rows,1.,False,{})
    p,r=clip.matrices()
    pivot.align(clip)
    q,s=clip.matrices()
    np.testing.assert_allclose(np.linalg.det(s),1.,atol=1.e-8)
    np.testing.assert_allclose(p[:,0],q[:,0])
    np.testing.assert_allclose(np.linalg.norm(p-p[:,a.parent],axis=2),
                               np.linalg.norm(q-q[:,a.parent],axis=2),atol=1.e-6)
    for joint in ('crest','wristL','kneeR','elbowL','ankleR'):
        def rel(b):
            j=ix[joint]
            return pivot.inverse(b[:,a.parent[j]])@b[:,j]
        np.testing.assert_allclose(rel(r),rel(s),atol=1.e-8)
    turn=np.linalg.norm(timing.vectors(pivot.inverse(s[:,ix['chest']])@s[:,ix['head']]),axis=1)
    assert np.max(turn)<np.radians(72.)
    if action=='turn':
        vel=np.linalg.norm(timing.vectors(s[1:]@pivot.inverse(s[:-1])),axis=2)
        assert np.max(vel)*hz<21.,(hz,np.max(vel)*hz)
        assert np.max(pivot.heading(s[:,ix['head']]))>.48
        assert np.max(pivot.heading(s[:,ix['chest']]))>.56
        for name,base in [('ankle','pelvis'),('wrist','chest')]:
            spread=q[:,ix[name+'R']]-q[:,ix[name+'L']]
            assert np.min(np.sum(spread*s[:,ix[base],:,1],axis=1))>0.
    elif depth<.2:
        np.testing.assert_array_equal(s,r)
        np.testing.assert_array_equal(q,p)
    pivot.align(clip)
    np.testing.assert_array_equal(clip.matrices()[1],s)


def test_crouch():
    a=player()
    for s,k in pose.SIDES:
        leg=['hip'+s,'knee'+s,'ankle'+s]
        angles=np.linspace(-.95,.95,137)
        guide=np.array([1.,k*.18,0.])
        result=[]
        for r in angles:
            f=pose.Pose(a)
            start=f.at(leg[0])
            f.point(leg[0],pose.ry(-1.3*r))
            f.point(leg[1],pose.ry(-r+.42))
            f.point(leg[2])
            target=start+np.array([36.,k*14.,-30.])
            direction=pose.unit(target-start)
            pole=feet.knee_dir(f,k,*leg,guide,.42,target)
            assert abs(pole@direction)<1.e-7
            assert pole@guide>.32
            feet.two_links(f,*leg,target,pole,pose.rz(.066*k))
            np.testing.assert_allclose(f.at(leg[2]),target,atol=.002)
            result.append(f.at(leg[1]))
        step=np.linalg.norm(np.diff(result,axis=0),axis=1)
        assert np.max(step)<2.,np.max(step)


if __name__=='__main__':
    for rate in (24,60,120):
        test_pivot(rate)
        test_pivot(rate,'hit')
        test_pivot(rate,'idle',.12)
    test_crouch()
    print('Passed turn, gaze, limb frames and two-leg plant tests')
