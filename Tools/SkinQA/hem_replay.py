"""Compare a preserved bind under the same movement before and after a repair.

Pass a pre-camera bind folder containing rig.json and surface.npz. This
tool never modifies that folder. Its output can be shared without sharing
an account, prompt, model identifier, or reference image.
"""
import argparse
from contextlib import redirect_stdout
import io
import json
import math
from pathlib import Path
import shutil
import sys
import tempfile
import numpy as np

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'Forge'))
import fitcheck
import hem_fit
from pose import Actor,sample


def exercise():
    # This sequence is independent of the poses used by the fit gate.
    for i in range(9):
        at=(i+.33)/9
        yield at,dict(speed=1.9,direction=.82*math.sin(2*math.pi*at))
        yield at,dict(g=4,aim=.86,pitch=.36*math.cos(2*math.pi*at))
        yield at,dict(g=i%5,crouch=1.,speed=.48,reload=.7 if i%2 else 0.)
        yield at,dict(air=.96,speed=.39,pitch=-.19)


def metrics(actor,sequence=None):
    surface=actor.surface()
    v=surface['v']
    f=surface['f']
    left=f.ravel()
    right=np.roll(f,-1,axis=1).ravel()
    initial=np.linalg.norm(v[left]-v[right],axis=1)
    keep=initial>max(.2,actor.size.max()*.00165)
    u,q,base=left[keep],right[keep],initial[keep]
    _,anchor,group=np.unique(np.round(v*500.),axis=0,return_index=True,return_inverse=True)
    tie=anchor[group.ravel()]
    readings=[]
    for at,settings in (exercise() if sequence is None else sequence):
        moving=actor.deform(sample(actor,at,**settings))['v']
        if not np.all(np.isfinite(moving)):raise ValueError('Nonfinite motion')
        strain=np.linalg.norm(moving[u]-moving[q],axis=1)/base
        seam=np.linalg.norm(moving-moving[tie],axis=1)
        readings.append([*np.quantile(strain,[.01,.99,.999]),strain.max(),seam.max()])
    frame=np.array(readings)
    spans=np.r_[frame[:,0].min(),frame[:,1:].max(axis=0)]
    return dict(zip(('p01_min','p99_max','p999_max','peak','split_cm'),spans.round(4).tolist()))


def replay(folder):
    with tempfile.TemporaryDirectory() as tmp,redirect_stdout(io.StringIO()):
        work=Path(tmp)
        for name in ('surface.npz','rig.json'):shutil.copyfile(folder/name,work/name)
        first=Actor(work)
        info=dict(eligible=hem_fit.eligible(first),frames=len(list(exercise())))
        if not info['eligible']:return info
        before=metrics(first)
        if fitcheck.probe('demo',work):return dict(info,outcome='already accepted')
        accepted=fitcheck.initial('demo',work)
        report=json.loads((work/'fitcheck.json').read_bytes())
        methods=report['recovery']['methods']
        if not accepted or methods[-1:]!=['hem']:return dict(info,outcome='unchanged or other fix')
        final=Actor(work)
        for k,value in first.surface().items():
            if k not in ('weights','joints') and not np.array_equal(value,final.surface()[k]):
                raise ValueError('Surface geometry or attributes changed')
        if not np.array_equal(first.p,final.p) or first.names!=final.names:raise ValueError('Skeleton changed')
        actual=final.surface()
        if not np.allclose(actual['weights'].sum(axis=1),1.,atol=1.e-6):raise ValueError('Weight sum changed')
        return dict(info,outcome='repaired',before=before,after=metrics(final))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binds',nargs='+',type=Path)
    options=parser.parse_args()
    for folder in options.binds:
        print(json.dumps(replay(folder),allow_nan=False),flush=True)
