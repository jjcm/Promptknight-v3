"""Replay the displacement-limited weight repair on synthetic pre-film binds."""
import argparse
from collections import Counter
from contextlib import redirect_stdout
import io
import json
from pathlib import Path
import shutil
import sys
import tempfile

import numpy as np

sys.path.insert(0,str(Path(__file__).resolve().parent))
import reference_contacts
import hem_replay
import fitcheck,fit_recovery,influences,pose


def challenges():
    """Unseen running, airborne, aiming, firing and crouch combinations."""
    rng=np.random.default_rng(68102)
    for i in range(192):
        t=rng.random()
        g=int(rng.integers(-1,5))
        mode=i%6
        speed=rng.uniform(.1,.8) if mode<3 else rng.uniform(.9,1.85)
        yield t,dict(air=float(mode==0),direction=rng.uniform(-1.,1.),speed=speed,g=g,
                     crouch=float(mode==1),aim=rng.random(),kick=rng.uniform(.35,.85) if mode==3 else 0.,
                     reload=rng.random() if mode==2 else 0.,pitch=rng.uniform(-.39,.39))


def verify(original,folder):
    revised=pose.Actor(folder)
    if original.meta!=revised.meta:raise ValueError('Skeleton changed')
    for key,arr in original.surface().items():
        if key not in ('joints','weights') and not np.array_equal(revised.surface()[key],arr):
            raise ValueError('Changed mesh data')
    delta=fit_recovery.dense(revised)-fit_recovery.dense(original)
    idx=np.flatnonzero(np.any(delta!=0.,axis=1))
    if not len(idx):raise ValueError('No weight changes')
    bound=fit_recovery.sweep_bound(revised,idx,delta[idx])
    if not np.all(bound<.055*original.h):raise ValueError('Displacement limit')
    validation=list(hem_replay.exercise())+list(challenges())
    moves=[pose.sample(revised,t,**kw) for t,kw in validation]
    observed=fit_recovery.displacement(revised,idx,delta[idx],moves)
    if not np.all(observed<=bound+1.e-4):raise ValueError('Unexpected movement')
    # The final game publishes four bytes per vertex for skinning weights.
    packed=pose.Actor(folder)
    packed.surface()['weights'][:]=influences.quantize(packed)/255.
    a,b,c=(hem_replay.metrics(model,validation) for model in (original,revised,packed))
    for checked in (b,c):
        if (checked['p99_max']>=3.25 or checked['p999_max']>=7.4 or checked['split_cm']>=1.
                or checked['peak']>=min(a['peak'],12.)):
            raise ValueError('Independent stress test failed')
    return dict(poses=len(moves),max_fraction_of_height=round(float(bound.max()/original.h),6),
                observed_fraction_of_height=round(float(observed.max()/original.h),6),
                before=a,after=b,packed=c)


def replay(roots):
    counts=Counter()
    changes=[]
    for family,original in reference_contacts.variants(roots):
        with tempfile.TemporaryDirectory() as tmp,redirect_stdout(io.StringIO()):
            work=Path(tmp)
            for name in ('rig.json','surface.npz'):shutil.copyfile(original.folder/name,work/name)
            ok=fitcheck.initial('study',work)
            state=json.loads((work/'fitcheck.json').read_bytes())
            fix=state.get('recovery',{})
            methods=fix.get('methods',[])
            route=('rejected' if not ok else methods[-1] if methods else 'unchanged')
            counts[route]+=1
            if route=='damped':
                changes.append(dict(family=family,**verify(original,work)))
            if route in ('unchanged','rejected'):
                for name in ('surface.npz','rig.json'):
                    if (work/name).read_bytes()!=(original.folder/name).read_bytes():
                        raise ValueError('Unexpected write')
    if not counts:raise ValueError('No synthetic pre-film fixtures')
    return dict(version=1,
                scope='Distinct biped rest skeletons in synthetic studies. Includes early rejected rigs.',
                comparison='Controls, ordinary fixes and rejections counted once. Extra poses only for the reduced step.',
                variants=sum(counts.values()),outcomes=dict(sorted(counts.items())),
                recovered=sorted(changes,key=lambda r:(r['family'],r['before']['p99_max'])))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('roots',type=Path,nargs='+')
    print(json.dumps(replay(parser.parse_args().roots),allow_nan=False,indent=2))
