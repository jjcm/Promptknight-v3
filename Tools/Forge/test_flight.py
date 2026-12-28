"""Regression fixtures for fragile membranes, folded toes and a long bill."""
from types import SimpleNamespace
import numpy as np
import membrane,cradle,flight_neck

def size(n):
    return np.repeat([[1.,0.,0.,0.]],n,axis=0),np.tile(np.arange(4),(n,1))
def flag(a,m):
    return (m['weights']*(m['joints']==a.index['head'])).sum(axis=1)

def wings():
    # Two scalloped skins slope forward at the leading edge. Make an
    # enclosed hole on the left and keep the notch on the right.
    y,x=np.meshgrid(np.linspace(-112.,112.,225),np.arange(-24.,25.))
    v=np.stack((x,y,.33*x+.014*y),axis=2).reshape(-1,3)
    g=np.arange(len(v)).reshape(x.shape)
    i,j,k,l=g[:-1,:-1],g[:-1,1:],g[1:,:-1],g[1:,1:]
    f=np.vstack([np.stack(t,2).reshape(-1,3) for t in [(i,j,k),(k,j,l)]])
    x,y,_=v[f].mean(1).T
    f=f[((x*x+(y+68.)**2)>1.2**2)&~((np.abs(y-77.)<11.)&(x>7.))]
    wt,j=size(len(v))
    m=dict(v=v,n=np.tile([0.,0.,1.],(len(v),1)),f=f,joints=j,weights=wt,
           tex=np.full((512,512,3),112,'u1'),uv=np.full((len(v),2),.5))
    a=SimpleNamespace(spec=dict(winged=True,original="A purple bat with curled feet."),kind='ray',size=[48.,224.,71.],
        names=['pelvis','head','right','left'],aux=dict(wing=dict(radius=19.)))
    assert membrane.applicable(a)
    out=membrane.lining(a,m,180)
    assert out is not None
    count=len(out['v'])
    x,y,z=out['v'].T
    assert np.any(x*x+(y+68.)**2<1.3**2) and not np.any((abs(y-77.)<8.)&(x>12.))
    assert len(out['weights'])==count and out['f'].max()<count and np.isfinite(out['uv']).all()
    assert np.allclose(out['weights'].sum(1),1.) and out['uv'].min()>=0. and out['uv'].max()<=1.
    assert np.allclose(out['n'][:count//2],-out['n'][count//2:])
    for original in ['A torn bat wing','An eagle','A bat with perforated webbing','A blackbird with webbed and feathered wings']:
        a.spec['original']=original
        assert not membrane.applicable(a)

def paws():
    pts=[]
    for side in (-1,1):
        pts.extend([[7.,side*8.,-21.],[20.,side*4.6,-20.]])
        for y in range(3,7):
            pts.extend([[14.,side*y,-16.],[11.,side*y,-16.]])
    v=np.array(pts)
    ids,match=cradle.choose(v,np.zeros(3),224.)
    assert match and (v[ids,0]==20).all()
    a=SimpleNamespace(size=[96.,224.,61.],index=dict(head=1),p=np.zeros((4,3)),names=['pelvis','head','l','r'])
    weights,joints=size(len(v))
    m=dict(v=v,joints=joints[:,[1,0,2,3]],weights=weights)
    assert flag(a,m)[ids].min()==1
    assert cradle.anchor(m,a)
    assert flag(a,m)[ids].max()==0
    v[1,2]=-10.
    ids,match=cradle.choose(v,np.zeros(3),224.)
    assert not match and (v[ids,0]==7).all()

def skull():
    # Overweight the front of a barrel-shaped torso on purpose.
    x,z=np.meshgrid(np.arange(1.,54.),np.arange(1.,64.))
    v=np.column_stack([x.ravel(),np.zeros(x.size),z.ravel()])
    g=np.arange(len(v)).reshape(x.shape)
    i,j,k,l=g[:-1,:-1],g[:-1,1:],g[1:,:-1],g[1:,1:]
    f=np.vstack([np.stack(t,2).reshape(-1,3) for t in [(i,j,k),(k,j,l)]])
    wt,j=size(len(v))
    m=dict(v=v,joints=j[:,[1,0,2,3]],weights=wt,f=f)
    a=SimpleNamespace(size=[96.,224.,61.],index=dict(head=1),p=np.array([[0.,0.,30.]]),
        names=['pelvis','head','l','r'],at=lambda _:np.array([15.,0.,51.]),surface=lambda:m)
    eyes={'pts'+str(i):np.array([[[14.,s*6.,2.],[14.,s*6.,6.]]]) for i,s in enumerate((-1,1))}
    assert flight_neck.trim(a,eyes)
    grid=flag(a,m).reshape(x.shape)
    assert grid[22,26]<.02 and grid[49,26]>.97 and grid[45,50]>.93
    assert grid[34,32]<.12 and grid[57,21]>.92

if __name__=='__main__':
    wings()
    paws()
    skull()
    print('Flight membrane, toes and skull passed')
