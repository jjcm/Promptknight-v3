"""A winged animal can have a long tail by design. Preserve it when requested."""
from types import SimpleNamespace
import numpy as np
from feathers import shorten_tail

def fixture(text,length=99.,radius=2.):
    angle=np.linspace(0,2*np.pi,12,endpoint=False)
    column=np.linspace(-length,0,int(length)+1)
    x,t=np.meshgrid(column,angle,indexing='ij')
    r=radius+17*np.clip(1.+x/30.,0.,1.)
    v=np.stack([x,r*np.sin(t),r*np.cos(t)],axis=-1).reshape(-1,3)
    i=np.arange(len(v)).reshape(-1,len(angle))
    j=np.roll(i,1,axis=1)
    f=np.vstack([np.stack(k,-1).reshape(-1,3) for k in ((i[:-1],i[1:],j[1:]),(j[:-1],i[:-1],j[1:]))])
    normal=np.zeros_like(v)
    normal[:,0]=1.
    return SimpleNamespace(v=v,size=np.array([length,224.,64.]),aux={},
                           spec=dict(original=text),surface=dict(f=f,n=normal))
def swept():
    import flight_tail
    # A drooping, then laterally curling appendage with a wingtip
    # directly above its tip. Give the wing 38% of the tail by error.
    span=192.
    t,q=np.meshgrid(np.linspace(0.,1.,140),np.arange(16)*np.pi/8,indexing='ij')
    r=3.8-2.7*t
    x=-5.-28*t+r*np.cos(q)
    z=-10.-28.*(1.-(1.-t)**2)-r*np.cos(q)
    y=23.*t*t+r*np.sin(q)
    for sign in (1.,-1.):
        points=np.stack([x,y*sign,z],axis=2).reshape(-1,3)
        overhead=points.copy()
        overhead[:,2]=1.
        n=len(points)
        v=np.vstack((points,overhead))
        cloud=dict(v=v,joints=np.tile([18,10,0,1],(2*n,1)),weights=np.tile([.62,.38,0.,0.],(2*n,1)))
        cloud['weights'][n:]=[0.,1.,0.,0.]
        names=['pelvis','head']+['fin'+side+str(k) for side in 'LR' for k in range(8)]+['tail'+str(k) for k in range(8)]
        meta=dict(spec=dict(winged=True),rest=np.zeros((26,3)).tolist(),size=[56.,span,68.],names=names,aux=dict(wing={}))
        note=flight_tail.fit(meta,cloud)
        assert note and note['tip_lateral_cm']*sign>19. and note['wing_at_tip']==0.
        assert abs(note['prior_wing_at_tip']-.38)<1.e-5
        assert np.allclose(cloud['weights'].sum(1),1.) and cloud['weights'].min()>=0.
        assert np.all((cloud['weights'][n:]*(cloud['joints'][n:]==10)).sum(1)==1.)
        assert flight_tail.fit(meta,cloud) is None
        assert flight_tail.trace(overhead,np.zeros(3),span) is None
        assert flight_tail.trace(points*[1.,.03,1.],np.zeros(3),span) is None

def check():
    swept()
    bat=fixture('A bat in a hat')
    original=bat.v.copy()
    shorten_tail(bat)
    report=bat.aux['repair']
    assert report['before_cm']>50 and report['after_cm']<8
    assert np.all(bat.v[original[:,0]>-25.]==original[original[:,0]>-25.])
    assert np.all(np.diff(bat.v[::12,0])>0)
    assert np.isfinite(bat.surface['n']).all()
    for item in (fixture('A fruit bat with a long silver tail'),fixture('A fire dragon'),
                 fixture('A fruit bat',48.),fixture('A bat',99.,12.),fixture('A bat-like robot with a tail')):
        initial=item.v.copy()
        shorten_tail(item)
        assert np.array_equal(initial,item.v)
        assert not item.aux
    print('Winged tail shape and prompt checks passed')
if __name__=='__main__':check()
