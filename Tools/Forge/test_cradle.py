"""Check the flight mount over a rotating, asymmetrically weighted wing rig."""
from types import SimpleNamespace
import numpy as np
import cradle
from pose import rx,ry,rz

def check():
    span=216.
    x,y=np.meshgrid(np.arange(-9.,22.),np.arange(-18.,19.))
    v=np.array([x.ravel(),y.ravel(),(12+.014*(x*x+y*y)).ravel()]).T
    j=np.tile(np.array([0,1]),(len(v),1))
    u=.5+.4*np.sin(v[:,1]/13.)
    m=dict(v=v,joints=j,weights=np.stack((u,1-u),axis=1))
    a=SimpleNamespace(size=[94.,span,52.],p=np.array([[0.,0.,29.],[2.,-.1,17.]]),surface=lambda:m)
    pins=cradle.pins(a)
    assert v[pins[0],1]<-2 and v[pins[1],1]>2
    assert len(set(n for _,n in cradle.hardware()))==12
    worst=0.
    for gun in range(5):
        for closed in [True,False]:
            clip=SimpleNamespace(actor=a,duration=1.6,poses=[],meta={},gun=gun,loop=closed)
            for t in np.linspace(0.,2.*np.pi if closed else 4.,45,endpoint=False):
                p=SimpleNamespace(a=a,p=a.p+np.array([[1.,0.,0.],[0.,1.,5.]])*np.cos(t),
                    r=np.array([rx(.29*np.sin(t)),ry(.28*np.cos(t))]),weaponId=gun,
                    weapon=np.array([8.,15.*np.sin(t),-5.]),weaponS=.7+.23*np.cos(t),
                    weaponR=rz(.31*np.sin(t))@ry(.4*np.sin(2.*t)))
                clip.poses.append(p)
            cradle.align(clip)
            for p in clip.poses:
                links=cradle.mounts(p)
                assert len(links)==12
                for side,i in enumerate(pins):
                    touch=sum(w*(p.p[k]+p.r[k]@(v[i]-a.p[k])) for w,k in zip(m['weights'][i],j[i]))
                    np.testing.assert_allclose(touch,links[side*6+5][1],atol=1e-9)
                    at=(touch-p.weapon)@p.weaponR/p.weaponS
                    assert at[2]>=clip.meta['cradle']['overhead']-1e-8
                    start=cradle.points(gun,2*side-1,at)[0]
                    last=p.weapon+p.weaponR@start*p.weaponS
                    for pair in range(3):
                        idx=side*6+pair*2
                        _,mid,rot,scale=links[idx]
                        assert abs(np.linalg.det(rot)-1.)<1e-8
                        cap=links[idx+1][1]
                        half=rot[:,0]*scale[0]*.5
                        worst=max(worst,np.linalg.norm(mid-half-last),np.linalg.norm(mid+half-cap))
                        last=cap
    assert worst<1e-6,worst
    print('Flying weapon contact, 450 poses. Maximum gap',worst)

if __name__=='__main__':check()
