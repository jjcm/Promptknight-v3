"""Keep eye and skull framing consistent across poses, aspect ratios and tones."""
from types import SimpleNamespace
import numpy as np
from portraits import compose
import studio

def check():
    for kind in ('biped','ray','radial','crawler','hover','quadruped','serpent'):
        for high in [False,True]:
            a=SimpleNamespace(kind=kind,index={'head':1},spec={'winged':high},size=[88.,209.,140.],h=140.)
            head=np.array([15.,0.,109.])
            p=SimpleNamespace(at=lambda name:head)
            u=np.linspace(0.,2*np.pi,100)
            face=np.array([11.*np.sin(2.*u),18.*np.cos(u),(27. if high else 18.)*np.sin(u)]).T
            v=np.vstack([head+face,np.array([[1.,80.,48.],[1.,-80.,48.],[0.,3.,2.]])])
            j=np.zeros((len(v),1),int)
            j[:len(face),0]=1
            m=dict(v=v,weights=np.ones_like(j),joints=j,uv=np.linspace(-.1,1.12,len(v)*2).reshape(-1,2))
            eye=[dict(v=np.array([head+[12.,s*10.,3.]])) for s in [-1.,1.]]
            for yaw in [0,20,40]:
                cam=studio.camera(yaw,6.)
                for pigment in [8,91,254]:
                    m['tex']=np.full((17,19,4),pigment,dtype=np.uint8)
                    for layers in ([],eye):
                        center,width,lights=compose(a,p,m,cam,layers)
                        frame=(v[:len(face)]-center)@cam/width+.5
                        assert np.all((frame[:,:2]>=0.)&(frame[:,:2]<=1.)),(kind,yaw,frame.min(0),frame.max(0))
                        if layers:
                            pts=(np.vstack([e['v'] for e in eye])-center)@cam/width+.5
                            assert np.all((pts[:,:2]>.135)&(pts[:,:2]<.865)),pts
                        diffuse,rim=lights(np.r_[np.eye(3),-np.eye(3)])
                        assert .65<=diffuse.min()<=diffuse.max()<=1.85
                        assert rim.shape==(6,4) and rim[:,3].min()>=0.
    print('Portrait framing and lighting passed for seven body types')

if __name__=='__main__':check()
