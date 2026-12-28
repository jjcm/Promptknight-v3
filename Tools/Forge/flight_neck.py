"""Seat the flight skull using both eye sockets, shoulder line and bill.

The head pivot alone cannot separate a protruding breast from a lower
jaw. The game evaluates these same weights for deformation and hits.
"""
import json,shutil,argparse
from pathlib import Path
import numpy as np
from scipy.spatial import cKDTree
from scipy.sparse import coo_matrix
import pose

def limits(a,eyes):
    centres=np.asarray([np.mean(eyes['pts'+s],axis=(0,1)) for s in ('0','1')])+a.at('head')
    middle=centres.mean(0)
    gap=np.abs(centres[1,1]-centres[0,1])
    span=a.size[1]
    if not (.015*span<gap<.195*span and
            np.abs(middle[1])<gap*.36 and np.ptp(centres[:,2])<gap*.54):return
    # A strongly tilted skull can put the beak below the cheek. Allow
    # extra room down and forward of the eyes, above the throat.
    height=np.mean([np.ptp(eyes['pts'+s][:,:,2]) for s in ('0','1')])
    r=np.clip(.82*gap+.334*height,.035*span,.11*span)
    return middle,r

def trim(a,eyes):
    fit=limits(a,eyes)
    if fit is None:return
    c,r=fit
    m=a.surface()
    head=a.index['head']
    j,w=m['joints'],m['weights']
    verts,anchor,indices=np.unique(np.round(m['v'],4),axis=0,return_index=True,return_inverse=True)
    indices=indices.ravel()
    x,y,z=((verts-c)/r).T
    # Keep the jaw and bill solid. Use a wider transition around the
    # nape, which is normally hidden by feathers or the back of a hood.
    rim=1.105+np.clip(.602*x,-.156,.74)
    chin=pose.ease((z+rim+.231)/.462)
    base=a.p[0]
    rise=float(np.clip((c[2]-base[2])/max(c[0]-base[0],1.),.35,1.12))
    neck=x+1.13+.35*pose.ease((rise-.365)/.30)+min(.495,rise*.93)*z
    crown=pose.ease((z-.029)/.71)
    front=pose.ease((neck+.414+.38*crown)/.828)
    contact=chin*front
    # Diffuse along welded edges. Never cross a small air gap at the
    # mouth, the spectacle rim or a tucked pair of feet.
    tri=indices[m['f']]
    edges=tri.ravel(),np.roll(tri,1,axis=1).ravel()
    p,q=edges
    ww=np.minimum(1.,.07*r/np.maximum(.001,np.linalg.norm(verts[p]-verts[q],axis=1)))
    links=coo_matrix((ww,edges),shape=(len(x),len(x))).tocsr()
    links=links+links.T
    degree=np.asarray(links.sum(1)).ravel()
    ramp=contact
    for _ in range(6):
        ramp=.35*contact+.65*((links@ramp+contact)/(degree+1.))
    total=np.zeros((len(verts),len(a.names)))
    np.add.at(total,(np.arange(len(verts))[:,None],j[anchor]),w[anchor])
    trunk=total[:,0]+total[:,head]
    old=total[:,head].copy()
    total[:,head]=trunk*ramp
    total[:,0]=trunk*(1.-ramp)
    group=np.argsort(-total,axis=1)[:,:4]
    share=np.take_along_axis(total,group,axis=1)
    share/=share.sum(1)[:,None]
    # Every sampled lip of the eyelid must still sit on rigid skull.
    support=cKDTree(verts).query(np.concatenate([eyes['pts'+s].reshape(-1,3)+a.at('head')
                                                  for s in ('0','1')]))[1]
    new=np.sum(share*(group==head),axis=1)
    if np.mean(new[support])<min(.948,np.mean(old[support])-.014) or (new>.5).sum()<32:return
    j[:]=group[indices]
    w[:]=share[indices]
    return dict(centre=c.round(4).tolist(),radius=round(float(r),4),
                mean_eye_support=round(float(new[support].mean()),5),
                reclassified=int(((new>=.5)!=(old>=.5)).sum()))

def apply(folder,face,dest=None):
    a=pose.Actor(folder)
    if not a.spec.get('winged') or not (face/'sockets.npz').is_file():return
    with np.load(face/'sockets.npz',allow_pickle=False) as eyes:
        report=trim(a,eyes)
    if not report:return
    dest=dest or folder
    dest.mkdir(parents=True,exist_ok=True)
    if dest!=folder:
        for name in ['rig.json','undercoat.json','trim.npy']:
            if (folder/name).exists():shutil.copyfile(folder/name,dest/name)
    elif (folder/'anchors.npz').exists():raise ValueError('Run before contact fitting')
    tmp=dest/'next.npz'
    np.savez(tmp,**a.surface())
    tmp.replace(dest/'surface.npz')
    (dest/'neck.json').write_text(json.dumps(report,indent=2))
    print(a.key,report)

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('folder',type=Path)
    p.add_argument('face',type=Path)
    p.add_argument('dest',type=Path,nargs='?')
    apply(**vars(p.parse_args()))
