"""Private acceptance report for the actual movement library, before publication.

Input is the measured render, never the prompt or its estimated body type.
Keep borderline readings for artists to inspect. Reject missing evidence or
gross failures, with the track, attachment and units needed to reproduce it.
"""
import math
from pathlib import Path

from courier import read
from direct import ACTIONS, GUNS
from production_checkpoint import write

GAITS={'walk','run','sprint','left','right','reverse','crouch_walk'}|{'carry_'+g for g in GUNS}
TRACKS=set(ACTIONS)|{phase+'_'+g for g in GUNS for phase in ('ready','aim','fire')}
ARMED={n for n in TRACKS if n.split('_')[-1] in GUNS or n in ('swap','reload')}
HANDS={'biped','radial'}
FLOOR=(-1.5,-5.)
EDGE_MIN=(.45,.27)
EDGE_MAX=(2.35,3.25)


def finite(data):
    if isinstance(data,dict):
        return all(finite(v) for v in data.values())
    if isinstance(data,list):
        return all(finite(v) for v in data)
    return not isinstance(data,float) or math.isfinite(data)


def assess(kind,motion,bounds,*,grips=None,socket=None,feet=None,forearms=False):
    """Compare cm, degrees and dimensionless stretch measured in inspect_motion."""
    if not finite([motion,bounds,grips,socket]):
        raise ValueError('Non-finite quality measurement')
    if set(motion)!=TRACKS or set(bounds)!=TRACKS:
        raise ValueError('Missing or unexpected motion measurements')
    if kind in HANDS and (not grips or set(grips)!=ARMED):
        raise ValueError('Incomplete grip measurements')
    if kind=='crawler' and feet not in (6,8,10) and not (feet==4 and forearms):
        raise ValueError('Unknown number of walking pads')
    count={'biped':2,'quadruped':4,'crawler':feet}.get(kind,0)
    report=dict(version=1,rig=kind,tracks=len(motion),frames=0,armed=len(ARMED),
                contacts=0,peaks={},warnings=[],blockers=[])
    peaks=report['peaks']

    def check(metric,value,warn,fail,point=None,*,minimum=False):
        if type(value) not in (float,int) or not math.isfinite(value):
            raise ValueError('Invalid measurement '+metric)
        def outside(limit):
            return value<limit if minimum else value>limit
        marker=dict(track=name,value=round(value,5))
        if point is not None:marker['point']=point
        if metric not in peaks or outside(peaks[metric]['value']):peaks[metric]=marker
        if outside(warn):
            severity='blockers' if fail is not None and outside(fail) else 'warnings'
            report[severity].append(dict(marker,metric=metric,review=warn,limit=fail))

    for name,row in sorted(motion.items()):
        env=bounds[name]
        if (type(row['frames']) is not int or row['frames']<12 or row['duration_seconds']<=0
                or env['low']>=env['high'] or env['radius']<=0):
            raise ValueError('Invalid clip measurements for '+name)
        report['frames']+=row['frames']
        check('fk_error_cm',row['max_fk_error_cm'],.0005,.001)
        check('compressed_edge_p01',row['edge_length_ratio']['p01'],*EDGE_MIN,minimum=True)
        check('stretched_edge_p99',row['edge_length_ratio']['p99'],*EDGE_MAX)
        joint=row['worst_joint']
        if 'worst_frame' in row:joint+='@'+str(row['worst_frame'])
        check('joint_step_deg',row['angular_step_degrees']['max'],28.,45.,joint)
        check('joint_speed_deg_s',row['angular_speed_degrees']['max'],1750.,3000.,joint)
        if 'angular_accel_deg_per_60hz_step2' in row:
            # Diagnostic only. A fast, intentional change at touchdown can
            # be acceptable. Early archives recorded speed alone.
            spike=row['accel_joint']+'@'+str(row['accel_frame'])
            check('joint_accel_deg_per_60hz_step2',row['angular_accel_deg_per_60hz_step2']['max'],24.,None,spike)
        if row['loop']:
            check('loop_join_deg',row['seam_degrees']['max'],19.,33.)
        if name in GAITS|{'idle'}:
            check('lowest_cm',env['low'],*FLOOR,env['bone'],minimum=True)
        if name in GAITS:
            if not row['loop'] or len(row['footing'])!=count:
                raise ValueError('Missing gait evidence for '+name)
            for leg,touch in row['footing'].items():
                report['contacts']+=1
                if not 1<touch['frames']<=row['frames']:
                    raise ValueError('Missing planted interval for '+name+' '+leg)
                check('foot_slide_cm',touch['integrated_slide_cm'],.5,2.,leg)
                check('foot_step_cm',touch['grounded_step_cm']['max'],.25,1.,leg)
                check('foot_gap_cm',touch['gap_cm']['max'],.5,2.,leg)
        if name not in ARMED:continue
        check('gun_face_cm',row['face_gap_cm'],-1.,-3.,minimum=True)
        check('gun_floor_cm',row['gear_floor_cm'],2.,-1.,minimum=True)
        check('gun_accel_cm_per_60hz_step2',row['prop_accel_cm_per_60hz_step2']['max'],4.,9.)
        if kind not in HANDS:continue
        check('rear_grip_cm',row['rear_grip_error_cm']['max'],.15,1.)
        if name.startswith(('aim_','fire_')):
            check('front_grip_cm',row['fore_grip_distance_cm']['max'],.5,2.)
            if kind=='biped':
                check('skin_clearance_cm',row['skin_clearance_cm'],-1.,-3.,minimum=True)
                check('gaze_offset_deg',row['heading_offset_degrees']['max'],24.,49.)
        # Also measure the deformed palm, since correct joint targets can
        # still leave a small hand visibly hovering above the actual gun.
        pair=grips[name]
        if pair['frames']!=row['frames']:raise ValueError('Stale grip measurements for '+name)
        for side in ('primary','support'):
            grip=pair[side]
            if grip['release']:
                if side!='support' or not name.startswith('reload'):
                    raise ValueError('Unexpected hand release on '+name)
                continue
            if grip['samples']<1:raise ValueError('Empty palm on '+name)
            raw=grip['min_distance_cm']
            packed=grip.get('packed_distance_cm',raw)
            if any(type(row[k]) not in (int,float) for row in (raw,packed) for k in ('min','max')):
                raise ValueError('Invalid contact distance')
            check('palm_gap_cm',max(raw['max'],packed['max']),.45,1.5,side)
            check('palm_depth_cm',min(raw['min'],packed['min']),-2.1,-4.,side,minimum=True)
    name='portrait'
    report['eye_controls']=bool(socket and socket.get('enabled'))
    if report['eye_controls']:
        if len(socket['eyes'])!=2:raise ValueError('Missing eye control')
        for side,eye in enumerate(socket['eyes']):
            check('eye_coverage',eye['coverage'],.92,.78,side,minimum=True)
            check('eye_contrast',eye['contrast'],.55,None,side,minimum=True)
            check('eye_repaired',eye['repaired'],.20,None,side)
    report['passed']=not report['blockers']
    return report


MOTION=('fk_error_cm','compressed_edge_p01','stretched_edge_p99','joint_step_deg','joint_speed_deg_s',
        'loop_join_deg','lowest_cm','foot_slide_cm','foot_step_cm','foot_gap_cm','gun_face_cm',
        'gun_floor_cm','gun_accel_cm_per_60hz_step2','rear_grip_cm','front_grip_cm',
        'skin_clearance_cm','gaze_offset_deg','palm_gap_cm','palm_depth_cm','eye_coverage')
WEAPON_EDITS=('fire_pistol','fire_smg','fire_rifle','fire_shotgun','fire_sniper','swap')


# Keep the ordinary, strict acceptance thresholds above. After local and
# remote repairs are spent, a complete library with at most two localized
# animation faults is still playable as a private trial. Missing evidence,
# broken geometry, FK, face and unknown faults have no exception.
# A finite outer bound distinguishes a visible hitch from a flipped limb,
# or a misplaced hand from a detached weapon. Units match assess().
PLAYABLE_LIMITS={
    'joint_step_deg':(0.,90.),'joint_speed_deg_s':(0.,5400.),'loop_join_deg':(0.,70.),
    'lowest_cm':(-12.,None),'foot_slide_cm':(0.,10.),'foot_step_cm':(0.,6.),
    'foot_gap_cm':(0.,10.),'gun_face_cm':(-9.,None),'gun_floor_cm':(-10.,None),
    'gun_accel_cm_per_60hz_step2':(0.,24.),'rear_grip_cm':(0.,8.),'front_grip_cm':(0.,12.),
    'skin_clearance_cm':(-10.,None),'gaze_offset_deg':(0.,85.),
    'palm_gap_cm':(0.,9.),'palm_depth_cm':(-9.,None)}


def affected(blockers,*,hammer=False):
    """Return distinct exported tracks, or None for an unplayable review."""
    if not isinstance(blockers,list) or type(hammer) is not bool:return None
    names={'swing'} if hammer else set()
    for issue in blockers:
        if not isinstance(issue,dict):return None
        track,metric,value=map(issue.get,('track','metric','value'))
        if (not isinstance(track,str) or track not in TRACKS or
            not isinstance(metric,str) or metric not in PLAYABLE_LIMITS or
            type(value) not in (float,int) or not math.isfinite(value)):return None
        lo,hi=PLAYABLE_LIMITS[metric]
        if value<lo or (hi is not None and value>hi):return None
        names.add(track)
        if len(names)>2:return None
    return sorted(names)


def grade(report,*,exhausted=False,hammer=False):
    # Do not erase the strict result or any of its evidence on a concession.
    # Warnings are artist diagnostics, not failed mappings.
    if (report.get('tracks')!=len(TRACKS) or report.get('frames',0)<12*len(TRACKS)
            or report.get('passed') is not (not report.get('blockers'))):
        return None
    names=affected(report.get('blockers'),hammer=hammer)
    if names is None or (names and exhausted is not True):return None
    return dict(grade='imperfect' if names else 'normal',affected_animations=names)


def record(job,report):
    """Retain selected adjustments and failure classes without user content."""
    if not hasattr(job,'summary'):return
    adjusted=[]
    if job.kind=='biped':
        for name in WEAPON_EDITS:
            path=job.runfolder/'cut'/(name+'.json')
            if not path.is_file():continue
            info=read(path).get('shoulder_refit')
            if isinstance(info,dict) and info.get('style')==name.split('_')[0] and info.get('pass_number') in (1,2):
                adjusted.append(name)
    job.summary['weapon_refits']=adjusted
    job.summary['motion_checks']=sorted({r['metric'] for r in report['blockers'] if r['metric'] in MOTION})


def verify(job):
    """Fail closed and leave diagnostics on the worker, outside the game package."""
    target=Path('Export')/(job.key+'.quality.json')
    try:
        rig=read(job.bind/'rig.json')
        socket=Path('Expressions')/job.key/'socket.json'
        report=assess(job.kind,read(job.runfolder/'cut_audit.json'),
                      read(Path('Export')/(job.key+'.bounds.json')),
                      grips=read(job.runfolder/'cut_grips.json') if job.kind in HANDS else None,
                      socket=read(socket) if socket.exists() else None,
                      feet=len(rig['aux'].get('feet',[])),
                      forearms='claws' in rig['aux'] and rig['aux'].get('pairs')==2)
    except (OSError,ValueError,KeyError,IndexError,TypeError,AttributeError) as exc:
        write(target,dict(version=1,passed=False,error=str(exc)))
        raise ValueError('Missing or invalid skin review') from exc
    decision=grade(report,exhausted=getattr(job,'grade_review',False),
                   hammer=getattr(job,'imperfect_swing',False))
    if decision:report.update(decision)
    write(target,report)
    record(job,report)
    if not decision:
        if not report['blockers']:raise ValueError('Unapproved hammer or incomplete measurements')
        first=report['blockers'][0]
        raise ValueError(first['track']+' failed '+first['metric'])
    return report
