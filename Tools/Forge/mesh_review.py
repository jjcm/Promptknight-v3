"""Inspect the output of TRELLIS cleanup before binding or recording motion.

A compact sculpt can be fine. A large drop in triangle count *together* with
a large number of edges supporting three or more sheets has left holes in
human faces and a second surface across the costume. Count geometric edges,
not UV seams. This is a rejection test, never a request to loosen the rig.
"""
from pathlib import Path
import json
import numpy as np


def measure(vertices, triangles, budget):
    points=np.asarray(vertices)
    faces=np.asarray(triangles)
    if (points.ndim!=2 or points.shape[1]!=3 or not np.isfinite(points).all() or
        faces.ndim!=2 or faces.shape[1]!=3 or not len(faces) or not np.issubdtype(faces.dtype,np.integer) or
        np.min(faces)<0 or np.max(faces)>=len(points) or budget<=0):
        raise ValueError('Invalid input to mesh review')
    # Only weld identical bind positions. Splitting one point across texture
    # charts must have no effect, nor should the scale of the character.
    xyz,remap=np.unique(points,axis=0,return_inverse=True)
    f=remap.reshape(-1)[faces]
    a,b,c=f.T
    valid=(a!=b)&(a!=c)&(b!=c)
    if not valid.any():raise ValueError('Empty cleanup surface')
    links=f[valid]
    other=np.roll(links,-1,axis=1)
    code=np.minimum(links,other).astype(np.int64)*len(xyz)+np.maximum(links,other)
    _,counts=np.unique(code,return_counts=True)
    return dict(triangles=int(valid.sum()),budget=int(budget),edges=int(len(counts)),
                boundary=int((counts==1).sum()),shared=int((counts>2).sum()))


def damaged(stats):
    # Keep deliberately simple sculpts and open garments. Only invoke a
    # second candidate when cleanup both missed the budget and left many
    # overlapping sheets. A separate pass still validates facial landmarks.
    return (stats['triangles']<.65*stats['budget'] and stats['edges']>0 and
            stats['shared']>=max(96,.035*stats['edges']))


def screen(mesh,source,report):
    record=json.loads(Path(source).with_suffix('.json').read_text())
    stats=measure(mesh['v'],mesh['f'],record['options']['triangles'])
    stats['rejected']=damaged(stats)
    report=Path(report)
    report.parent.mkdir(parents=True,exist_ok=True)
    report.write_text(json.dumps(stats,indent=2)+'\n')
    print('Mesh cleanup review',stats,flush=True)
    if stats['rejected']:
        raise ValueError('Cleanup lost surface detail and produced overlapping sheets')
