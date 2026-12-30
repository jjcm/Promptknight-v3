"""Check whether the two ends of a folded bike stay attached in the cooked game model.

This tool expects the exact bind directory that went into the trusted PNS.
It reads only local inputs and emits no account, actor or request identifiers.
"""
import argparse
import json
from pathlib import Path
import sys

import numpy as np

TOOLS=Path(__file__).resolve().parents[1]
sys.path[:0]=[str(TOOLS/'Art'),str(TOOLS/'Forge')]
from beats import unpack
from night_bundle import bundle
from production_quality import TRACKS


def measure(mesh,bones,tracks,pairs,height):
    """Check two pairs of vertices in all frames, after rotation and weight packing."""
    if set(tracks)!=TRACKS:raise ValueError('Need all 51 actions')
    if not np.isfinite(height) or height<=0:raise ValueError('Invalid height')
    ids=np.asarray(pairs)
    if (ids.shape!=(2,2) or ids.dtype.kind not in 'iu' or not len(bones)
            or ids.min()<0 or ids.max()>=len(mesh['points']) or (ids[:,0]==ids[:,1]).any()
            or np.array_equal(np.sort(ids[0]),np.sort(ids[1]))):
        raise ValueError('Need two mount points with distinct endpoints')
    corners=ids.ravel()
    xyz=mesh['points'][corners]
    j=mesh['joints'][corners]
    w=mesh['weights'][corners]
    if (j.shape!=(4,4) or j.min()<0 or j.max()>=len(bones) or not np.isfinite(xyz).all()
            or w.shape!=j.shape or w.min()<0 or not np.allclose(w.sum(axis=1),1.)):
        raise ValueError('Invalid skinned mount')
    local=xyz[:,None]-np.asarray([bone[2] for bone in bones])[j]
    total=0
    peaks=np.zeros(2)
    per={}
    passed=0
    for name,track in sorted(tracks.items()):
        n=len(track[3])
        if n<12 or not np.isfinite(track[0]) or track[0]<=0:raise ValueError('Invalid duration')
        p,r,_=unpack(bones,track)
        projected=p[:n,j]+np.einsum('fvbij,vbj->fvbi',r[:n,j],local)
        ends=np.einsum('vb,fvbi->fvi',w,projected).reshape(n,2,2,3)
        gap=np.linalg.norm(ends[:,:,0]-ends[:,:,1],axis=-1)
        if not np.isfinite(gap).all():raise ValueError('Bad distance')
        peaks=np.maximum(peaks,gap.max(axis=0))
        passed+=int(gap.max()<.008*height)
        per[name]=round(float(gap.max()),5)
        total+=n
    return dict(accepted=bool(peaks.max()<.008*height),tracks=len(per),frames=total,
                passes=passed,
                limit_cm=round(float(.008*height),5),peak_cm=np.round(peaks,6).tolist(),
                swap_cm=per['swap'],worst=max(per,key=per.get))


def check(pns,bind):
    if not __debug__:raise ValueError('Require packet decoding checks')
    mesh={}
    key,_,bones,tracks,*_=bundle(pns,mesh=mesh)
    rig=json.loads((bind/'rig.json').read_bytes())
    # The exported skin can append hand bones or trim triangles elsewhere.
    # The original skeleton must still be the prefix and these particular
    # tie points must still be in their original positions.
    chain=bones[:len(rig['names'])]
    if (rig['spec']['rig']!='biped' or key!=rig['spec']['id']
            or rig['names']!=[row[0] for row in chain]
            or rig['parent']!=[row[1] for row in chain]
            or not np.array_equal(np.float32(rig['rest']),np.float32([row[2] for row in chain]))):
        raise ValueError('Wrong binding')
    pairs=rig['aux']['rear_mount']['pairs']
    idx=np.asarray(pairs)
    with np.load(bind/'surface.npz',allow_pickle=False) as surface:
        if not np.array_equal(surface['v'][idx].astype('<f4'),mesh['points'][idx]):
            raise ValueError('Attachments changed before packing')
    return measure(mesh,bones,tracks,pairs,rig['size'][2])


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('pns',type=Path)
    ap.add_argument('bind',type=Path)
    args=ap.parse_args()
    result=check(args.pns,args.bind)
    print(json.dumps(result,sort_keys=True,allow_nan=False))
    if not result['accepted']:raise SystemExit(1)
