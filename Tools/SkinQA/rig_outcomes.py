"""Read settled Sabin job summaries and emit counts, never prompts or IDs.

Run on the worker with Python's standard library. A skin counts once, after
the server has acknowledged its terminal state. Requeued designs retain their
first result. The latest operator retry counts separately.
Canceled requests and moderation decisions do not count as rig failures.
"""
import argparse
from collections import Counter,defaultdict
import json
import os
from pathlib import Path
import re
import stat


RIGS=('biped','quadruped','crawler','hover','ray','serpent','radial')
FITS=('surface','finite','skeleton','weights','head','seams','length','stretch',
      'floor','endpoint','socket','pose','other')
STEPS=('sculpt','anatomy','mesh_cleanup','fitcheck','portraits','stitch','membrane',
       'tufts','sucker','camera','undercoat','visor')
GRIPS=('two','right','wide','snug')
ZONES=('head','neck','chest','waist','pelvis','shoulderR','shoulderL','elbowR',
       'elbowL','wristR','wristL','palmR','palmL','other')
SOURCES=('profile','front','front_independent','two_wrists','partial')
SWING=('samples','wraps','finite','head_clearance','shaft_clearance','floor','slip',
       'step','loop','travel','impact','arc','measurement')
PHASES=('setup','queue','concept','mesh','rig','samples','reader','video','track','finish','export')
SCRIPTS=('artist','anatomy','fitcheck','facemarks','undercoat','stitch','tufts','camera',
         'stream_solve','hammer_review','mallet','stuntfit','stretch','inspect_motion',
         'envelope','test_touch','portraits','export','actionface','blinkjudge','liveface')
FAILURES=('rig','eyes','swing','swing_arc','motion','size')
METHODS=('seam','tip','pad','tension','islands','compact','hem','damped','sleeves','case_sleeves','surface_paths','footprints','wing_frame')
MOTION=('fk_error_cm','compressed_edge_p01','stretched_edge_p99','joint_step_deg','joint_speed_deg_s',
        'loop_join_deg','lowest_cm','foot_slide_cm','foot_step_cm','foot_gap_cm','gun_face_cm',
        'gun_floor_cm','gun_accel_cm_per_60hz_step2','rear_grip_cm','front_grip_cm',
        'skin_clearance_cm','gaze_offset_deg','palm_gap_cm','palm_depth_cm','eye_coverage')
WEAPON_EDITS=('fire_pistol','fire_smg','fire_rifle','fire_shotgun','fire_sniper','swap')


def bounded(value,choices):
    return value if isinstance(value,str) and value in choices else 'unknown'


def read(path):
    before=path.lstat()
    if not stat.S_ISREG(before.st_mode) or before.st_size>1024*1024:raise ValueError('Invalid record')
    with open(path,'rb',opener=lambda name,flags:os.open(name,flags|os.O_NOFOLLOW)) as stream:
        if not os.path.samestat(os.fstat(stream.fileno()),before):raise ValueError('Changed record')
        data=json.loads(stream.read(1024*1024+1))
    if not isinstance(data,dict):raise ValueError('Expected object')
    return data


def legacy(row):
    # Pre-76 builds only kept the operator message. Match complete,
    # fixed strings to avoid classifying or printing arbitrary text.
    if row['stage']!='failed' or row['revision']>=76:return
    label=row.get('message')
    if label=='Please describe an original, fully clothed character.':row['failure']='concept'
    elif label=='No clear hammer swing. Try a less crowded silhouette.':row['failure']='swing'
    elif label=='This shape did not fit the rig. Try clearer, separated limbs or another body type.':
        row['failure']='rig'
    elif label=='Sabin stopped during concept. Job saved for inspection.':row['failed_step']='concept'


def history(folder):
    """A later operator retry cannot improve the original delivery cohort."""
    keep=folder/'.first-outcome.json'
    if not os.path.lexists(keep):
        if os.path.lexists(folder/'.retry-prepared.json'):
            raise ValueError('Missing first result')
        return None
    saved=read(keep)
    row=saved.get('outcome')
    if (saved.get('version')!=1 or saved.get('key')!=folder.name
            or not isinstance(row,dict) or row.get('stage')!='failed'
            or type(row.get('revision'))!=int or not 0<row['revision']<100000):
        raise ValueError('Invalid first result')
    return row


def settled(folder):
    receipt=read(folder/'.settled.json')
    src=folder/'state.json'
    row=read(src)
    if (receipt.get('key')!=folder.name or receipt.get('generated_ns')!=src.stat().st_mtime_ns
        or row.get('stage')!=receipt.get('stage') or row.get('stage') not in ('ready','failed','canceled')):
        raise ValueError('Unsettled')
    if row['stage']=='ready' and any(receipt.get(k)!=row.get(k) or
            not re.fullmatch('[0-9a-f]{64}',str(row.get(k))) for k in ('result','portrait')):
        raise ValueError('Stale delivery')
    return row


def refused(row,folder=None):
    # Before version 89 all concept failures were refusals. A later
    # technical framing failure is a real failure unless explicitly declined.
    if row.get('failure') in ('policy','safety','moderation') or row.get('policy_declined') is True:
        return True
    return row.get('failure')=='concept' and (row['revision']<89 or
        (folder is not None and (folder/'declined.json').is_file()))


def rows(root,ignored,retries=None,minimum=1,reruns=None):
    for folder in root.iterdir():
        if not (re.fullmatch('p[0-9a-f]{32}',folder.name) and stat.S_ISDIR(folder.lstat().st_mode)):
            continue
        try:
            first=history(folder)
            extra=None
            latest='pending'
            if first is None:
                if not os.path.lexists(folder/'.settled.json'):
                    ignored['unsettled']+=1
                    continue
                row=settled(folder)
            else:
                row=first
                # Report only the most recent retry per original request.
                # Include pending attempts in neither numerator nor denominator.
                if os.path.lexists(folder/'.settled.json'):
                    try:
                        extra=settled(folder)
                        latest=extra['stage']
                        if type(extra.get('revision'))!=int or not first['revision']<extra['revision']<100000:
                            latest='invalid'
                    except (OSError,ValueError):
                        latest='invalid'
            if type(row.get('revision'))!=int or not 0<row['revision']<100000:
                ignored['unversioned']+=1
                continue
            legacy(row)
            # A retry's refusal marker cannot change an older technical
            # failure. The preserved first outcome has its own policy flag.
            if row['stage']=='canceled' or refused(row,folder if first is None else None):
                ignored['canceled_or_policy']+=1
                continue
            if first is not None:
                # Count re-queued originals by original revision. Measure
                # recovery performance by the retry's revision.
                if retries is not None and first['revision']>=minimum:retries[latest]+=1
                if (reruns is not None and latest in ('ready','failed') and
                        extra['revision']>=minimum and not refused(extra,folder)):
                    reruns.add(extra)
            yield row
        except (OSError,ValueError):
            ignored['invalid']+=1


def sequence(row,key):
    data=row.get(key,[])
    return data[:12] if isinstance(data,list) else []


def account(data,row):
    # Use a delivered skin as the unit for success. Count diagnostics per
    # affected skin too, even if the fitter tried the same change four times.
    counts=data['counts']
    status=row['stage']
    counts[status]+=1
    if status=='failed':
        cause=bounded(row.get('failure'),FAILURES)
        if cause=='unknown':cause=bounded(row.get('failed_step'),PHASES)
        data['failures'][cause]+=1
        if 'failed_tool' in row:data['failed_tools'][bounded(row['failed_tool'],SCRIPTS)]+=1
    if row.get('surface_repair') in ('restored','declined','opaque'):
        counts['surface_'+row['surface_repair']+'_'+status]+=1
    if 'fit_checks' in row:
        counts['fit_history']+=1
        steps=sequence(row,'fit_checks')
        for name in {bounded(name,STEPS) for name in steps}:data['fit_stages'][name]+=1
        if steps:counts['after_rejected_sculpt_'+status]+=1
    issues,methods,attempted=set(),set(),set()
    for fix in sequence(row,'fit_diagnostics'):
        if not isinstance(fix,dict):continue
        issues.update(bounded(k,FITS) for k in sequence(fix,'issues'))
        tried={bounded(k,METHODS) for k in sequence(fix,'methods')}
        attempted.update(tried)
        if fix.get('result')=='accepted':
            # A candidate can pass fit but later be rejected during face
            # review. Only count the one used by the delivered skin.
            if fix.get('attempt')==row.get('attempt') and fix.get('graft')==row.get('repair'):
                # Rebinds restart from the original on disk. An earlier
                # tension proposal is absent from the installed assignment.
                # Receipts use fit_receipt.METHODS order, even after a restart.
                installed=next((m for m in ('footprints','surface_paths','case_sleeves','sleeves','damped','hem','compact','islands') if m in tried),None)
                methods.update({installed} if installed else tried)
        elif fix.get('result') in ('holdout','guard','rejected','ineligible','unchanged','error'):
            data['rejected_attempts'][fix['result']]+=1
    if issues:data['fit_issues'].update(issues)
    if attempted:data['refit_tried'].update(attempted)
    if methods:
        counts['with_refit_'+status]+=1
        data['refit_'+status].update(methods)
    edits=sequence(row,'weapon_refits')
    if edits:data['weapon_refits_'+status].update({bounded(k,WEAPON_EDITS) for k in edits})
    motion=sequence(row,'motion_checks')
    if motion:data['motion_obstacles'].update({bounded(k,MOTION) for k in motion})
    checks=sequence(row,'swing_checks')
    if checks:
        data['swing_obstacles'].update({bounded(k,SWING) for k in checks})
    source=bounded(row.get('swing_source'),SOURCES)
    if source!='unknown':
        data['swing_'+status][source]+=1
        n=row.get('swing_attempts')
        if type(n)==int and n in (1,2,3):data['hammer_takes'][n]+=1
    reach=row.get('swing_reach')
    adjusted=row.get('rig')=='biped' and type(reach)==int and reach in (1,2)
    if adjusted:data['shoulder_reach_'+status][reach]+=1
    conflicts=sequence(row,'swing_conflicts')
    if row.get('rig')=='biped':
        grip=bounded(row.get('swing_hold'),GRIPS)
        if grip!='unknown':
            data['grip_'+status][grip]+=1
            strategy=bounded(row.get('swing_strategy'),('filmed','retargeted'))
            if grip!='two' and strategy!='unknown':data['single_'+status][strategy]+=1
        zones={bounded(d.get('zone'),ZONES) for d in conflicts if isinstance(d,dict) and 'zone' in d}
        if zones:data['contact_'+status].update(zones)
        if any(isinstance(d,dict) and d.get('quantized') is True for d in conflicts):
            counts['quantized_contact_'+status]+=1
    if status=='ready' and (checks or adjusted or conflicts):counts['resolved_swing_obstacle']+=1


def delivered_grade(row):
    # Older workers could publish only a strict pass. Grade by the final
    # receipt, including a trial later discarded by its owner.
    if row.get('stage')!='ready':return None
    if row['revision']<123:return 'normal'
    affected=row.get('affected_animations')
    if row.get('grade')=='normal' and affected==[]:return 'normal'
    if (row.get('grade')=='imperfect' and isinstance(affected,list)
            and 1<=len(affected)<=2 and all(type(x) is str and x for x in affected)
            and len(set(affected))==len(affected)):return 'imperfect'
    return 'missing'


def recovery(row):
    """Count one outcome per accepted request, independent of the number of corrective takes."""
    if row['revision']<89:return 'legacy'
    stopped=row['stage']=='failed'
    result=row.get('intervention')
    if result is None:return 'missing' if stopped else 'direct'
    if not isinstance(result,dict):return 'missing'
    operations=result.get('operations')
    local=result.get('local')
    if (result.get('version')!=1 or not isinstance(operations,list) or not isinstance(local,list)
        or len(operations)>5 or any(not isinstance(op,str) for op in operations+local)):return 'missing'
    if operations and result.get('model')!='gpt-6.3-astra':return 'missing'
    if stopped:
        if operations and operations[-1]=='cannot_repair' and result.get('phase')=='exhausted':return 'unresolved'
        return 'missing'
    if result.get('phase')!='recovered':return 'missing'
    if 'cannot_repair' in operations:
        if (operations[-1]!='cannot_repair' or row['revision']<123 or
                delivered_grade(row) not in ('normal','imperfect')):return 'missing'
    if operations:return 'assisted'
    return 'local' if local else 'missing'


def rates(outcomes):
    sample=sum(outcomes.values())
    terminal=sample-outcomes['missing']-outcomes['legacy']
    assisted=outcomes['assisted']+outcomes['unresolved']
    def fraction(n,d):
        return dict(count=n,total=d,rate=round(n/d,6) if d else None)
    return dict(outcomes=outcomes,local_saved=outcomes['local'],eligible=terminal,
                sent_to_astra=fraction(assisted,terminal),
                failed_after_astra=fraction(outcomes['unresolved'],assisted),
                failed_overall=fraction(outcomes['unresolved'],terminal))


class Cohort:
    """Technical outcomes, coverage and escalation cross-tab for one kind of run."""
    def __init__(self):
        self.tally=Counter()
        self.grades=Counter()
        self.outcomes=Counter()
        self.by_revision=defaultdict(Counter)
        self.obstacles=defaultdict(Counter)
        self.groups=defaultdict(lambda:defaultdict(Counter))

    def add(self,row):
        outcome=recovery(row)
        self.tally[row['stage']]+=1
        grade=delivered_grade(row)
        if grade:self.grades[grade]+=1
        self.outcomes[outcome]+=1
        self.by_revision[row['revision']][outcome]+=1
        account(self.groups[(row['revision'],bounded(row.get('rig'),RIGS))],row)
        # The final failure can be entirely different from the first fault.
        note=row.get('intervention')
        if isinstance(note,dict) and outcome in ('local','assisted','unresolved'):
            initial=bounded(note.get('initial'),FAILURES+('concept','tool'))
            self.obstacles[initial][outcome]+=1

    def summary(self):
        total=self.tally['ready']+self.tally['failed']
        failed=self.tally['failed']
        return dict(delivered=dict(self.grades),technical_failures=dict(count=failed,total=total,
                        rate=round(failed/total,6) if total else None),
                    repairs=rates(self.outcomes),
                    by_first_obstacle=dict(sorted(self.obstacles.items())),
                    revisions=[dict(revision=rev,**rates(values)) for rev,values in sorted(self.by_revision.items())],
                    groups=[dict(revision=r,rig=kind,**data)
                            for (r,kind),data in sorted(self.groups.items())])


def report(root,minimum=1):
    ignored=Counter()
    originals=Cohort()
    reruns=Cohort()
    retries=Counter()
    for row in rows(root,ignored,retries,minimum,reruns):
        if row['revision']>=minimum:originals.add(row)
    return dict(ignored=ignored,replays=retries,latest_replays=reruns.summary(),**originals.summary())


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('jobs',type=Path)
    parser.add_argument('--since',type=int,default=1,help='Lowest Forge revision to include')
    args=parser.parse_args()
    print(json.dumps(report(args.jobs,args.since),indent=2,sort_keys=True))
