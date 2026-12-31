"""Keep bounded diagnoses after the worker retires the source mesh.

Shared between the lightweight job controller and the geometry process.
Never put the actor name, exception text or arbitrary bone labels in state.
"""
import json

TIPS=('palmR','palmL','toeR','toeL')
PAWS=tuple(k+side for k in ('front','back') for side in 'RL')
PADS=tuple('pad'+str(k)+side for k in range(5) for side in 'RL')
METHODS=('seam','tip','pad','tension','islands','compact','hem','damped','sleeves','case_sleeves','surface_paths','footprints','wing_frame')
OUTCOMES=('ineligible','unchanged','guard','rejected','holdout','accepted','error')
KINDS=('surface','finite','skeleton','weights','head','seams','length','stretch',
       'floor','endpoint','socket','pose','flight_axis','other')


def category(check):
    if check in ('surface','finite','skeleton','weights','head','seams'):return check
    if check=='bone lengths':return 'length'
    if check in ('no widespread stretching','peak stretch'):return 'stretch'
    if check=='rear mount contact':return 'socket'
    if check.startswith('rest floor '):return 'floor'
    if check.startswith('weighted '):return 'endpoint'
    if check.startswith('pose '):return 'pose'
    if check.startswith(('free ','stalk ')) or check in ('paired upper grip sockets','balanced stalks','independent claws'):
        return 'socket'
    return 'other'


def problems(checks):
    return sorted({category(name) for name,ok in checks.items() if ok is False})


def rejected(file,key,code):
    """Retake only a completed negative verdict for the current actor."""
    if code!=1:return False
    try:
        raw=json.loads(file.read_bytes())
        if not isinstance(raw,dict) or raw.get('key')!=key or raw.get('accepted') is not False:
            return False
        checks=raw.get('checks')
        return isinstance(checks,dict) and any(ok is False for ok in checks.values())
    except (ValueError,OSError):
        return False


def entry(file):
    """Only failures and successful repairs need an entry."""
    try:
        raw=json.loads(file.read_bytes())
        if not isinstance(raw,dict):return
        if (raw.get('alignment')=='wing_frame' and raw.get('kind')=='ray'
                and raw.get('accepted') is True and not raw.get('recovery')):
            return dict(issues=['flight_axis'],methods=['wing_frame'],result='accepted')
        fix=raw.get('recovery')
        if not isinstance(fix,dict):fix={}
        checks=fix.get('original',raw.get('checks'))
        if not isinstance(checks,dict) or not (failed:=problems(checks)):return
        data=dict(issues=failed)
        methods=fix.get('methods')
        if isinstance(methods,list):data['methods']=[m for m in METHODS if m in methods]
        result=fix.get('result')
        if result in OUTCOMES:
            if result=='accepted' and raw.get('accepted') is not True:result='error'
            data['result']=result
        if isinstance(fix.get('remaining'),list):
            data['remaining']=[k for k in KINDS if k in fix['remaining']]
        return data
    except (ValueError,OSError):
        return
