"""Synthetic disconnected sculpts. Optional real inputs are immutable bind folders."""
from pathlib import Path
from types import SimpleNamespace
import sys
import numpy as np
import trimesh
import feelers

def synthetic(signs=(-1,1),droop=False):
    shell=trimesh.creation.icosphere(subdivisions=3)
    shell.vertices=shell.vertices*[17.,14.,16.]+[23.,0.,52.]
    pieces=[shell]
    for side in signs:
        for t in np.linspace(0.,1.,7):
            sample=trimesh.creation.icosphere(subdivisions=1)
            sample.vertices=sample.vertices*[.43,.37,.62]+[35+20*t+6*t*t,side*(5+9*t),71+29*t-(10 if side<0 and droop else 0)]
            pieces.append(sample)
    mesh=trimesh.util.concatenate(pieces)
    n=len(mesh.vertices)
    m=dict(v=np.array(mesh.vertices,'f'),f=mesh.faces[:,::-1].astype('i'),n=mesh.vertex_normals.astype('f'),
           tan=np.tile([0.,0.,1.,1.],(n,1)),uv=np.zeros((n,2)),
           tex=np.full((256,256,3),[18,31,89],dtype='u1'),
           joints=np.tile(np.array([2,0,0,0],dtype='u1'),(n,1)),weights=np.tile([1.,0.,0.,0.],(n,1)),
           bind_vital=np.full(n,255))
    return SimpleNamespace(kind='crawler',h=100.,spec=dict(prompt='a cheerful cricket'),index=dict(head=2),surface=lambda:m)

def check(a,expected):
    m=a.surface()
    prev={k:v.copy() for k,v in m.items()}
    result=feelers.repair(a,lambda:(m['tex'],np.zeros((*m['tex'].shape[:2],4),np.uint8)))
    if not expected:
        assert result is None and all(np.array_equal(m[k],v) for k,v in prev.items())
        return
    report,pieces=result
    assert len(pieces)==2 and 0<report['p95_fit_cm']<a.h*.018
    assert m['f'].min()==0 and m['f'].max()==len(m['v'])-1
    assert m['weights'].shape==m['joints'].shape==(len(m['v']),4)
    assert np.max(abs(m['weights'].sum(1)-1))<.00015
    assert all(np.isfinite(m[field]).all() for field in ('v','n','uv','tan'))
    added=m['f'][-report['new_faces']:]
    A,B,C=m['v'][added].transpose(1,0,2)
    assert ((np.cross(B-A,C-A)*m['n'][added[:,0]]).sum(1)<0).all()
    for curve,ids in pieces:
        assert (m['weights'][ids,0]==1).all() and (m['joints'][ids,0]==a.index['head']).all()
        assert ((m['uv'][ids]>=0)&(m['uv'][ids]<1)).all()
        if "bind_vital" in m:assert (m["bind_vital"][ids]==255).all()
        part=trimesh.Trimesh(m['v'],added[np.isin(added[:,0],ids)],process=False)
        part.remove_unreferenced_vertices()
        assert part.is_watertight and part.is_winding_consistent
        assert len(part.split())==1
    assert feelers.repair(a,None) is None

if __name__=="__main__":
    check(synthetic(),True)
    check(synthetic(()),False)
    check(synthetic((1,)),False)
    check(synthetic(droop=True),False)
    for hint in ('a spider with a tiny crown','a cricket with floating antennae','a cricket without feelers'):
        a=synthetic()
        a.spec['prompt']=hint
        check(a,False)
    if len(sys.argv)>1:
        import pose
        check(pose.Actor(Path(sys.argv[1])),True)
        check(pose.Actor(Path(sys.argv[2])),False)
    print("Antennae sweep, UVs, winding, attachment and preservation checks passed.")
