"""A bounded, tool-using Azure repair agent. No files, prompts or free text on the wire.

The caller supplies a fresh, private measurement report. Build the outbound
payload again here from fixed vocabulary and clipped, finite measurements.
The model can pick a local operation. It cannot set arguments, edit a gate,
choose a destination, authorize a purchase or declare the result successful.
"""
from collections import Counter
import http.client
import json
import math
import os
from pathlib import Path
import re
import stat
from urllib.parse import urlsplit

from direct import ACTIONS,GUNS

MODEL='gpt-6.3-astra'
DEPLOYMENT='promptknight-skin-repair'
CONFIG=Path.home()/'.config/promptknight/azure-repair.json'
MAX_BYTES=128*1024
FUNCTION='choose_repair'
TOOLS={
    'wider_view':'An otherwise complete subject reaches the picture frame. Draw a smaller full-length figure on a larger white field, using different seeds.',
    'spaced_view':'Recover missing, fused or fragmented body parts. Draw the same single connected figure in a wider pose with room between limbs, using fresh seeds.',
    'retry_saved':'Resume the existing verified checkpoint. For casting_format, ask separately for anatomy and visual details. Never discard a completed take.',
    'new_sculpt':'Rebuild up to two meshes with different deterministic seeds, using the approved local drawings. For individual mesh or eye defects.',
    'open_pose':'Draw fresh views of the same design locally, with clear space between limbs, props and torso. Refit from those views. For repeated fused tips, bad sockets, high stretch or seams.',
    'clear_face':'Re-illustrate the same design locally with a clear front view of its face, then refit. For missing or occluded facial landmarks.',
    'forward_hold':'Recalibrate the shoulder hinge and move the stock forward for face or torso clearance. Preserve the captured action.',
    'low_hold':'Lower and steady the stock, preserving support and recoil. For large faces, rapid changes of elbow direction or unstable pitch.',
    'fold_margin':'Solve the trigger chain with a measured reserve at both ends of its reach. For rear grip errors, folded or extended arms.',
    'swing_side':'Capture one new hammer take on this job’s assigned camera off the body line, using a free off hand on bipeds. For shaft, head, hand or torso conflicts.',
    'swing_arc':'Capture one new hammer take on this job’s assigned camera with an explicit lift, pause and strike, then re-track it. For a missed impact or unclear arc.',
    'texture_budget':'Re-encode the same verified surface for the multiplayer size limit. Never discard tracks or pieces of the mesh.',
    'cannot_repair':'No safe operations remain. Confirm that the bounded recovery has been exhausted. This never approves an asset.',
}
KINDS='biped radial ray quadruped crawler hover serpent'.split()
STAGES='queue setup concept mesh rig reader samples film video track finish export camera face repair review'.split()
CODES='rig eyes swing swing_arc motion concept size tool'.split()
SCRIPTS=('artist anatomy fitcheck facemarks undercoat stitch tufts camera stream_solve hammer_review '
         'mallet stuntfit stretch inspect_motion envelope test_touch portraits export actionface blinkjudge '
         'liveface membrane sucker visor sculpt mesh_cleanup').split()
CHECKS=('surface finite skeleton weights head seams length stretch floor endpoint socket pose flight_axis other slip '
        'frame_cut feet_fused split_subject no_subject casting_format '
        'head_clearance shaft_clearance wraps samples arc measurement impact travel step loop elbow '
        'upper_arm free_hand grip clearance torso hand shoulder tracking path contact').split()
METRICS=('fk_error_cm compressed_edge_p01 stretched_edge_p99 joint_step_deg joint_speed_deg_s loop_join_deg '
         'lowest_cm foot_slide_cm foot_step_cm foot_gap_cm gun_face_cm gun_floor_cm gun_accel_cm_per_60hz_step2 '
         'rear_grip_cm front_grip_cm skin_clearance_cm gaze_offset_deg palm_gap_cm palm_depth_cm eye_coverage').split()
# Only fixed action names, including each full weapon take and its separate
# reload, may cross this boundary. Unknown labels are still stripped.
TRACKS=set(ACTIONS)|{x+'_'+g for g in GUNS for x in ('aim','ready','fire')}
DIMS='height_cm upper_arm_cm forearm_cm shoulder_width_cm stock_offset_cm'.split()


class Unavailable(Exception):
    """A service or protocol failure is not a verdict on the skin."""


def fixed(value,names):
    return value if type(value) is str and value in names else 'unknown'


def number(value):
    if type(value) in (int,float) and -100000<=value<=100000 and math.isfinite(value):
        return round(value,2)


def evidence(record):
    result={key:fixed(record.get(key),vocab) for key,vocab in (
        ('stage',STAGES),('rig',KINDS),('category',CODES),('tool',SCRIPTS))}
    for key in ('checks','scripts'):
        vals=record.get(key)
        if isinstance(vals,list):
            counts=Counter(fixed(x,CHECKS if key=='checks' else SCRIPTS) for x in vals[:64])
            if counts:result[key]=dict(counts)
    for key in DIMS:
        val=number(record.get(key))
        if val is not None:result[key]=val
    by_metric={}
    for row in (record.get('blockers') or [])[:1200]:
        if not isinstance(row,dict):continue
        name=fixed(row.get('metric'),METRICS)
        val,limit=number(row.get('value')),number(row.get('limit'))
        if name=='unknown' or None in (val,limit):continue
        entry=by_metric.setdefault(name,dict(count=0))
        entry['count']+=1
        if 'value' not in entry or abs(val-limit)>abs(entry['value']-entry['limit']):
            entry.update(value=val,limit=limit,track=fixed(row.get('track'),TRACKS))
    if by_metric:result['worst']=by_metric
    # Per-gun placements can differ after one local recut. Include only
    # known motion labels and fixed stance names, never free-form text.
    if isinstance(record.get('holds'),dict):
        known=('forward_hold','low_hold','fold_margin','forward_hold+fold_margin','low_hold+fold_margin')
        prior={t:v for t,v in record['holds'].items() if t in TRACKS and type(v) is str and v in known}
        if prior:result['holds']=prior
    return result


def payload(records,options):
    if (not options or any(type(k) is not str or k not in TOOLS for k in options)
        or ('cannot_repair' in options and len(options)!=1)):
        raise ValueError('Invalid repair menu')
    context=[]
    for rec in records[-6:]:
        entry=evidence(rec)
        entry['after']=fixed(rec.get('after'),['initial',*TOOLS])
        context.append(entry)
    facts=dict(measurements=context,available={k:TOOLS[k] for k in options})
    params=dict(type='object',properties={'operation':dict(type='string',enum=list(options))},
                required=['operation'],additionalProperties=False)
    tool=dict(type='function',name=FUNCTION,strict=True,parameters=params,
              description='Run exactly one listed local operation. The next review contains measured results.')
    return dict(model=DEPLOYMENT,store=False,reasoning={'effort':'low'},max_output_tokens=1000,
        instructions=('You diagnose failures in a rigged character pipeline. Select the best remaining tool for '
          'the latest measured fault. Avoid repeating unsuccessful interventions. Preserve the original design, '
          'existing films and their timing. Prefer the most targeted fix to the largest safety violation. '
          'Use a different stance for repeated mesh failures and favor extra face clearance for wide heads. '
          'All new work is checked by the same physical and visual tests. Only conclude cannot_repair '
          'when no safe action is left. Use the required tool exactly once.'),
        input=json.dumps(facts,separators=(',',':'),allow_nan=False),tools=[tool],
        parallel_tool_calls=False,tool_choice='required')


def parse(body,options):
    if (not isinstance(body,dict) or body.get('status')!='completed' or
        body.get('model') not in (DEPLOYMENT,MODEL) or not isinstance(body.get('output'),list)):
        raise Unavailable('Incomplete response')
    calls=[x for x in body['output'] if isinstance(x,dict) and x.get('type')=='function_call']
    if (len(calls)!=1 or calls[0].get('name')!=FUNCTION or
        calls[0].get('status','completed')!='completed'):
        raise Unavailable('No unique tool call')
    try:args=json.loads(calls[0]['arguments'])
    except (KeyError,TypeError,ValueError):raise Unavailable('Malformed tool call') from None
    if (type(args) is not dict or set(args)!={'operation'} or type(args['operation']) is not str
        or args['operation'] not in options or args['operation'] not in TOOLS):
        raise Unavailable('Operation outside menu')
    usage=body.get('usage')
    tokens=usage.get('total_tokens') if isinstance(usage,dict) else None
    return {'operation':args['operation'],'tokens':tokens if type(tokens) is int and 0<tokens<100000 else 0}


def credentials(p):
    fd=os.open(p,os.O_RDONLY|os.O_NOFOLLOW|os.O_NONBLOCK)
    with os.fdopen(fd,'rb') as f:
        st=os.fstat(f.fileno())
        if (not stat.S_ISREG(st.st_mode) or st.st_uid!=os.geteuid() or st.st_mode&0o077 or st.st_size>8192):
            raise Unavailable('Invalid private credentials')
        data=json.load(f)
    address=urlsplit(data['endpoint'])
    if (address.scheme!='https' or address.path not in ('','/') or address.query or address.fragment
        or not re.fullmatch(r'[a-z0-9-]{2,64}\.(?:services\.ai|openai)\.azure\.com',address.netloc)
        or not re.fullmatch('[A-Za-z0-9.+/_=-]{20,512}',data['key'])):
        raise Unavailable('Invalid endpoint')
    return address.netloc,data['key']


def decide(records,options,*,path=CONFIG):
    data=json.dumps(payload(records,options),allow_nan=False).encode()
    try:
        host,key=credentials(path)
        conn=http.client.HTTPSConnection(host,timeout=40)
        try:
            conn.request('POST','/openai/v1/responses',body=data,
                         headers={'Content-Type':'application/json','api-key':key})
            response=conn.getresponse()
            if response.status!=200:raise Unavailable('Azure status '+str(int(response.status)))
            result=response.read(MAX_BYTES+1)
            if len(result)>MAX_BYTES:raise Unavailable('Response too large')
        finally:conn.close()
        return parse(json.loads(result),options)
    except (ValueError,TypeError,KeyError,RecursionError,http.client.HTTPException,OSError):
        # Never print a raw response, key, header, or remote exception.
        raise Unavailable('Repair service pending') from None
