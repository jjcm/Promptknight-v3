"""Challenge the final stock correction with paired synthetic aim and recoil.

No GPU or films. Only use the local study fixtures. Include rejected rest
skeletons as extra numerical stress cases, then report healthy controls
separately. A rig can fail for other reasons even when both grips are good.
"""
import argparse
from collections import Counter
from contextlib import redirect_stdout
import io
import json
from pathlib import Path
import sys
from types import SimpleNamespace

import numpy as np

HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE),str(HERE.parent/'Forge')]
import cheek_room,grip,palmfit,pose,reference_contacts,steady
from timing import Motion


def take(a,g,action):
    out=[]
    for t in np.arange(16)/16.:
        kick=np.sin(t*np.pi)**4*.65 if action=='fire' else 0.
        a.shape_grip=False
        q=pose.sample(a,t,g=g,aim=1.,pitch=.055*np.cos(t*2*np.pi),kick=kick)
        a.shape_grip=True
        grip.human(q,g,q.weapon,q.weaponR,q.weaponS,aiming=True)
        out.append(q)
    meta={'grips_cm':[palmfit.glove(a,g,k,q.weaponS)[0].tolist() for k in [0,1]]}
    name=action+'_'+['pistol','smg','rifle','shotgun','sniper'][g]
    return Motion(a,name,out,1. if action=='aim' else .46,action=='aim',meta,gun=g)


def verify(a,g):
    batch=[take(a,g,j) for j in ('aim','fire')]
    low=lambda clips:float(min(steady.profile(c).min() for c in clips))
    before=low(batch)
    out=cheek_room.finish(batch)
    after=low(out)
    if not np.isfinite([before,after]).all() or after<before:
        raise ValueError('Lost head clearance')
    changed=batch[0] is not out[0]
    if changed!=(batch[1] is not out[1]):raise ValueError('Partial re-fit')
    if changed:
        if not before<-.45 or after<.23:raise ValueError('Out-of-band adjustment')
        if out[0].meta['cheek_room']['rail_cm']!=out[1].meta['cheek_room']['rail_cm']:
            raise ValueError('Mismatched hand stations')
        for c,trial in zip(batch,out):
            if len(c.poses)!=len(trial.poses) or c.duration!=trial.duration:
                raise ValueError('Changed timing')
            for p,q in zip(c.poses,trial.poses):
                np.testing.assert_array_equal(p.weaponR,q.weaponR)
                if q.weaponS!=p.weaponS:raise ValueError('Rescaled prop')
    return before,after,changed


def report(rows):
    if not rows:return dict(pairs=0)
    return dict(pairs=len(rows),frames=len(rows)*32,changed=sum(int(r[2]) for r in rows),
                worst_before_cm=round(min(r[0] for r in rows),4),worst_after_cm=round(min(r[1] for r in rows),4))


def replay(roots):
    all_rows=[]
    controls=[]
    families=Counter()
    total=0
    for family,a in reference_contacts.variants(roots):
        total+=1
        probe=SimpleNamespace(actor=a,gun=1,poses=[SimpleNamespace(weaponS=pose.reach_scale(a))]*16,
                              meta={'grips_cm':[[0.,1.,0.],[27.,-1.,0.]]})
        if not cheek_room.eligible(probe):continue
        families[family]+=1
        rows=[verify(a,g) for g in range(5)]
        all_rows.extend(rows)
        if reference_contacts.passes_preflight(a.folder):controls.extend(rows)
    if not all_rows:raise ValueError('No eligible synthetic fixtures')
    return dict(version=1,scope='Paired synthetic aim and recoil. Variants share surfaces and are not unique players.',
                screened=total,eligible=sum(families.values()),families=dict(sorted(families.items())),
                all_eligible=report(all_rows),passing_both_preflight_phases=report(controls))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('roots',type=Path,nargs='+')
    with redirect_stdout(io.StringIO()):result=replay(parser.parse_args().roots)
    print(json.dumps(result,indent=2))
