"""Measure the animated face against the separate pieces of a held prop."""
import numpy as np
from pathlib import Path
import json
import clearance

def headspace(clip):
    from inspect_motion import vertices
    a=clip.actor
    m=a.surface()
    mask=(m['joints'][:,0]==a.index['head'])&(m['weights'][:,0]>.48)
    if a.kind=='biped':mask&=m['v'][:,0]>-.06*a.h
    ids=np.flatnonzero(mask)
    _,keep=np.unique(np.round(m['v'][ids],2),axis=0,return_index=True)
    if len(keep)<6:return
    p,r=clip.matrices()
    q=np.stack([row.weapon for row in clip.poses])
    rot=np.stack([row.weaponR for row in clip.poses])
    scale=clip.poses[0].weaponS
    for j in range(0,len(q),28):
        k=slice(j,j+28)
        v=vertices(a,p[k],r[k],ids[keep])
        xyz=np.einsum('nvi,nij->jnv',v-q[k,None,:],rot[k])/scale
        yield k,xyz,scale

def clearance_path(clip,margin=1.1):
    centers,ext=clearance.boxes(clip.gun)
    gap=np.full(len(clip.poses),99.)
    dy=np.zeros(len(gap))
    for k,(x,y,z),s in headspace(clip):
        for (cx,cy,cz),(wx,wy,wz) in zip(centers,ext):
            rim=np.maximum(np.abs(x-cx)-wx,np.abs(z-cz)-wz)
            d=s*np.maximum(rim,np.abs(y-cy)-wy)
            gap[k]=np.minimum(gap[k],d.min(1))
            active=(s*rim<margin)&(s*(y-cy)<(wy*s+margin))
            need=margin+s*(y-cy+wy)
            dy[k]=np.maximum(dy[k],np.where(active,need,0.).max(1))
    return gap,dy

if __name__=='__main__':
    import argparse
    from export import load_clip
    from pose import Actor
    p=argparse.ArgumentParser()
    p.add_argument("stage")
    p.add_argument("roles",nargs='+')
    p.add_argument("--styles",nargs="+",default=["aim","fire"])
    x=p.parse_args()
    for role in x.roles:
        a=Actor(json.load(open('assets/'+role+'/creature.json'))['bind'])
        folder=Path('runs')/role/x.stage
        results={}
        for path in sorted(folder.glob("*.npz")):
            if path.stem.split('_')[0] not in x.styles:continue
            clip=load_clip(a,folder,path.stem)
            gap,dy=clearance_path(clip)
            results[path.stem]=(round(float(gap.min()),2),round(float(dy.max()),2))
        print(role,results,flush=True)
