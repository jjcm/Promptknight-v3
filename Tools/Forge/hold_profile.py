"""Per-recut biped stances. The original filmed bind remains immutable."""
from contextlib import contextmanager
import json
import os

import numpy as np


def offset(a,mode):
    # Measure the front of the bust. Wings, sleeves and raised hands outside
    # the center band do not get to set the distance to the trigger.
    v=a.surface()['v']
    chest=a.p[a.index['chest']]
    h=a.h
    cross=v[(abs(v[:,1]-chest[1])<.095*h)&(v[:,2]>chest[2]-.15*h)&(v[:,2]<chest[2]+.17*h)]
    if len(cross)<40:return
    reach=min(sum(a.length(k+s) for k in ('elbow','wrist','palm')) for s in 'RL')
    if reach<.12*h:return
    ledge=np.quantile(cross[:,0],.97)-chest[0]
    cap=min(.46*h,.78*reach+.87*min(a.length('shoulder'+s) for s in 'RL'))
    if not np.isfinite([ledge,cap]).all() or cap<.22*h:return
    forward=mode=='forward_hold'
    pad=.105 if forward else .073
    goal=max(ledge+pad*h,(.37 if forward else .325)*h)
    return float(min(cap,goal)),(0. if forward else -.052*h)


@contextmanager
def stance(a,track):
    plan=os.environ.get('NIGHT_RECUT_PLAN')
    if plan:
        profile=json.loads(plan).get(track)
    elif track in os.environ.get('NIGHT_RECUT_TRACKS','').split(','):
        profile=os.environ.get('NIGHT_RECUT_PROFILE','')
    else:profile=None
    folded=profile in ('forward_hold+fold_margin','low_hold+fold_margin')
    if folded:profile=profile.split('+')[0]
    if profile not in ('forward_hold','low_hold','fold_margin') or a.kind!='biped':
        yield None
        return
    reserve=None
    if profile=='fold_margin' or folded:
        reserve=min(.06*a.h,.49*a.length('elbowR'),.49*a.length('wristR'),10.8)
    if profile=='fold_margin':
        yield reserve
        return
    mount=offset(a,profile)
    if mount is None:
        yield reserve
        return
    if hasattr(a,'_stock_repair'):raise ValueError('Nested stock repair')
    a._stock_repair=mount
    try:yield reserve
    finally:del a._stock_repair
