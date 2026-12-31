"""Exercise the Forge smoothing input against the game's packed four-slot blends.

Run from the project root with .venv/bin/python -B Tools/SkinQA/bind_slots.py.
Only the bundled cast is read. No work directories, prompts or service access.
"""
from collections import Counter
from pathlib import Path
import json
import sys

import numpy as np

ROOT=Path(__file__).resolve().parents[2]
sys.path[:0]=[str(ROOT/'Tools'/folder) for folder in ('Art','Forge')]
import night_bundle
from stretch import prior_weights


def compare(j,w,count,transforms,expected):
    dense=prior_weights(j,w,count)
    predicted=dense@transforms
    error=float(np.max(np.abs(predicted-expected)))
    if error>1e-10:
        raise ValueError('Deformation changed while expanding the bind')
    return error


def inspect(path,seed=127):
    mesh={}
    _,n,bones,*_=night_bundle.bundle(path,mesh=mesh)
    rng=np.random.default_rng(seed)
    transforms=rng.normal(size=(len(bones),12))
    j=mesh['joints']
    w=mesh['weights']
    if not n or n!=len(j):
        raise ValueError('Missing skin vertices')
    count=Counter(skins=1,vertices=n)
    errors=[]
    for first in range(0,n,8192):
        a=j[first:first+8192].copy()
        b=w[first:first+8192].copy()
        # Match four independent contributions, including repeated influences.
        expected=(transforms[a]*b[:,:,None]).sum(1)
        errors.append(compare(a,b,len(bones),transforms,expected))
        # Recreate the fitter's padding explicitly, even for already clean binds.
        mask=b==0
        rows=np.arange(len(a))
        primary=a[rows,b.argmax(1)]
        a[mask]=np.broadcast_to(primary[:,None],a.shape)[mask]
        count['padded']+=int(mask.any(axis=1).sum())
        errors.append(compare(a,b,len(bones),transforms,expected))
        # A split across two slots must be indistinguishable at every vertex.
        src=b.argmax(1)
        dst=b.argmin(1)
        r=rows[b[rows,dst]==0]
        b[r,src[r]]*=.5
        b[r,dst[r]]=b[r,src[r]]
        order=rng.permutation(4)
        errors.append(compare(a[:,order],b[:,order],len(bones),transforms,expected))
    return count,max(errors)


if __name__=='__main__':
    total=Counter()
    worst=0.
    for path in sorted((ROOT/'Content/Wardrobe').glob('*.pns')):
        row,error=inspect(path)
        total+=row
        worst=max(worst,error)
    if not total['padded']:
        raise ValueError('The sample needs real zero slots')
    print(json.dumps(dict(total,max_abs_error=worst),sort_keys=True))
