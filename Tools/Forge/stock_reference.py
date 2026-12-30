"""Recover a single forward stock calibration shared by all five cameras.

The stored pose may belong to a different (perfectly valid) ordinary hold.
Never infer a shared origin from one action or from a world-space distance.
"""
from pathlib import Path
from zipfile import BadZipFile
import numpy as np
import pose


def measured(a,path,index):
    """Verify the reference rig and return a point in its local chest frame."""
    if path.is_symlink() or not path.is_file() or path.stat().st_size>8<<20:
        return
    n=len(a.parent)
    with np.load(path,allow_pickle=False) as source:
        g=source['gun']
        if g.shape or g.item()!=index:return
        p,r,prop,size=(source[name] for name in ('positions','rotations','prop','scale'))
    if (p.shape!=(1,n,3) or r.shape!=(1,n,3,3) or prop.shape!=(1,3) or size.shape!=(1,)
        or any(t.dtype.kind!='f' or not np.isfinite(t).all() for t in (p,r,prop,size))):
        return
    p,r=p[0],r[0]
    if (not np.allclose(r@r.swapaxes(-1,-2),np.eye(3),atol=1e-5)
        or not np.allclose(np.linalg.det(r),1.,atol=1e-5)):return
    parent=a.parent[1:]
    local=np.einsum('kji,kj->ki',r[parent],p[1:]-p[parent])
    if not np.allclose(local,a.rel[1:],rtol=0.,atol=.003):return
    i=a.index['chest']
    return (prop[0]-p[i])@r[i],float(size[0])


def recover(a,folder):
    """Restore only the in-memory actor for this cut. Bind and footage stay immutable."""
    if a.kind!='biped':return
    shape=a.aux.get('torso',{})
    if not isinstance(shape,dict) or not shape or 'chest' not in a.index or not a.h>0:return
    keys=[k for k in ('case','wing_mount','close_hold') if k in shape]
    if len(keys)>1:return
    if keys:
        key=keys[0]
        value=shape[key]
        if type(value) not in (int,float) or not np.isfinite(value) or value<=0:return
    elif 'breast' in shape:key='wing_mount'
    else:return
    if key=='wing_mount' and not {'shoulderR','shoulderL'}<=set(a.index):return
    folder=Path(folder)
    if not folder.is_dir():return
    point=None
    for g,gun in enumerate(pose.WEAPONS):
        try:sample=measured(a,folder/(gun+'.npz'),g)
        except (OSError,TypeError,ValueError,EOFError,KeyError,IndexError,BadZipFile):return
        if sample is None:return
        seen,scale=sample
        if point is None:
            point=seen
            depth=float(seen[0])
            if shape.get(key) and abs(depth-shape[key])<.01:return
            # camera.py records a neutral prop at .73 aim. Recreate the
            # transverse offsets and scale independently from the fitted rig.
            # Bounds mirror the actual torso, compact and short wing fits.
            if key=='case' and not .344<depth/a.h<.395:return
            if key=='close_hold' and not .337<depth/a.h<.411:return
            if key=='wing_mount':
                if 'breast' not in shape or not .227<depth/a.h<.27:return
                if any(abs(a.p[a.index['shoulder'+k],0]-.305*depth)>.015 for k in 'RL'):return
            if not np.allclose(seen[1:],np.array([.008,.034-.061*.27])*a.h,atol=.005,rtol=0.):return
            length=sum(a.length(k+'R') for k in ('elbow','wrist','palm'))
            expected=float(np.clip(.83*length/71.,.44,.68))
        if abs(scale-expected)>.0001 or not np.allclose(seen,point,rtol=0.,atol=.005):return
    a.aux=dict(a.aux,torso=dict(shape,**{key:depth}))
    a.meta=dict(a.meta,aux=a.aux)
    return key


def actor(folder,ref):
    a=pose.Actor(folder)
    a.restored_mount=recover(a,ref)
    return a
