"""Per-skin fault history, bounded local fixes, then an Azure tool loop.

Only a complete production may publish ready. The worker never treats an
exception, a disconnect or a timeout talking to the planner as its verdict.
"""
from pathlib import Path
import json
import math
import os
import subprocess
import time
import traceback

import astra_repair as model
import production_checkpoint as checkpoint
import repair_tools as tools
import studio_frame

JOURNAL=Path('interventions.json')
MAX_ASTRA_REPAIRS=4
MAX_REPAIRS=5  # Local and model-directed combined. The final review runs no tool.
ENV_KEYS=('NIGHT_RECUT_PROFILE','NIGHT_RECUT_TRACKS','NIGHT_RECUT_PLAN','NIGHT_REPACK','NIGHT_FIT_VIEW','NIGHT_CAST_REVIEW')


class Pending(InterruptedError):
    """The planner could not run. The lease can safely move to another job."""


def optional(path):
    try:
        data=json.loads(path.read_bytes())
        if isinstance(data,dict):return data
    except (OSError,ValueError,RecursionError):pass
    return {}


def diagnosis(job,exc,after,*,problem):
    summary=job.summary
    step=summary.get('stage','setup')
    code=exc.code if isinstance(exc,problem) and exc.code else 'tool'
    script=summary.get('failed_tool')
    if isinstance(exc,subprocess.CalledProcessError) and isinstance(exc.cmd,(list,tuple)):
        for part in exc.cmd[1:4]:
            if isinstance(part,(str,Path)) and Path(part).stem in model.SCRIPTS:
                script=Path(part).stem
                break
    if script=='hammer_review' and summary.get('swing_checks'):code='swing'
    checks=[]
    if step=='concept' and not Path('choices.json').exists() and not Path('declined.json').exists():
        folder=Path('Repair')/after if after in studio_frame.PROFILES else Path('.')
        if script=='artist' and not (folder/'spec.json').exists():
            attempts=optional(folder/'Plates/casting.json').get('attempts',[])
            if isinstance(attempts,list) and len(attempts)>=2:
                checks=['casting_format']
        rejected=optional(folder/'Plates/rejected.json')
        reasons=rejected.get('reasons',[])
        if isinstance(reasons,list) and 1<=len(reasons)<=5 and all(x in studio_frame.REASONS for x in reasons):
            code='concept'
            checks=reasons
            summary['rig']=model.fixed(rejected.get('rig'),model.KINDS)
    if code in ('swing','swing_arc'):checks=summary.get('swing_checks',[])
    elif code in ('rig','eyes'):
        for item in summary.get('fit_diagnostics',[]):
            if isinstance(item,dict):checks.extend(item.get('remaining') or item.get('issues',[]))
    item=dict(after=after,stage=model.fixed(step,model.STAGES),category=model.fixed(code,model.CODES),
              rig=model.fixed(summary.get('rig'),model.KINDS),tool=model.fixed(script,model.SCRIPTS),
              checks=[model.fixed(c,model.CHECKS) for c in checks[:48]],
              scripts=[model.fixed(c,model.SCRIPTS) for c in summary.get('fit_checks',[])[:16]])
    if code=='motion':
        report=optional(Path('Export')/(job.key+'.quality.json'))
        rows=report.get('blockers',[])
        if isinstance(rows,list):
            item['blockers']=[dict(metric=row['metric'],track=model.fixed(row.get('track'),model.TRACKS),
                             value=model.number(row.get('value')),limit=model.number(row.get('limit')))
                for row in rows[:1200] if isinstance(row,dict) and row.get('metric') in model.METRICS]
    rig=optional(job.bind/'rig.json')
    try:
        pos=dict(zip(rig['names'],rig['rest']))
        dims={'height_cm':rig['size'][2], 'stock_offset_cm':rig['aux'].get('torso',{}).get('close_hold')}
        for key,a,b in [('upper_arm_cm','shoulderR','elbowR'),('forearm_cm','elbowR','wristR'),
                        ('shoulder_width_cm','shoulderR','shoulderL')]:
            if a in pos and b in pos:dims[key]=math.dist(pos[a],pos[b])
        item.update({k:model.number(v) for k,v in dims.items() if model.number(v) is not None})
    except (KeyError,IndexError,TypeError,ValueError,AttributeError,OverflowError):pass
    return item


def groups(item):
    # The three active cuts for a weapon must share a hinge. Its full
    # action study, carry and reload are evaluated separately.
    result={}
    for row in item.get('blockers',[]):
        name=row['track']
        if name not in model.TRACKS:continue
        if name in model.GUNS or name in ('swap','reload') or name.startswith(('carry_','reload_')):
            family=(name,)
        elif name.startswith(('ready_','aim_','fire_')):
            family=tuple(prefix+'_'+name.split('_')[-1] for prefix in ('ready','aim','fire'))
        else:continue
        result.setdefault(family,set()).add(row['metric'])
    return result


def tracks(item):
    return sorted(name for group in groups(item) for name in group)


def local_holds(item):
    # An offset that seats a rifle stock can leave a hand floating on
    # the much shorter swap gesture. Let each independent shot describe
    # its own problem, including on the very first recovery pass.
    plan={}
    upper=item.get('upper_arm_cm') or 0
    lower=item.get('forearm_cm') or 0
    # A very uneven trigger arm can hit its fold limit on the return
    # portion of each independent gesture. Moving the stock lower opens
    # the elbow. A large bend reserve alone makes the target less reachable.
    limited=min(upper,lower)>0 and abs(upper-lower)>.29*(upper+lower)
    grouped=groups(item)
    # On a broad, short reach the stock can sit right at full extension.
    # If the trigger hand lets go *as the elbow flips*, reaching farther
    # only makes it worse. Lower that gun across its affected holds. Leave
    # actual face or body collisions on the clearance path.
    width=item.get('shoulder_width_cm') or 0
    sag=set()
    if min(upper,lower)>0 and width>2.*(upper+lower):
        for group,metrics in grouped.items():
            if (len(group)==3 and {'palm_gap_cm','rear_grip_cm'}<=metrics
                    and metrics&{'joint_step_deg','joint_speed_deg_s'}
                    and not metrics&{'skin_clearance_cm','gun_face_cm'}):
                sag.add(group[0].split('_')[-1])
    for group,metrics in grouped.items():
        gesture=group[0] in ('swap','reload') or group[0].startswith(('reload_','carry_'))
        if group[0].split('_')[-1] in sag and not metrics&{'gun_face_cm','skin_clearance_cm'}:
            op='low_hold'
        elif limited and gesture and 'rear_grip_cm' in metrics:op='low_hold'
        elif metrics&{'skin_clearance_cm','gun_face_cm'}:op='forward_hold'
        elif metrics&{'front_grip_cm','palm_gap_cm','palm_depth_cm'}:
            op='low_hold' if group==('swap',) else 'forward_hold'
        elif 'rear_grip_cm' in metrics:op='fold_margin'
        elif metrics&{'joint_step_deg','joint_speed_deg_s','gun_accel_cm_per_60hz_step2','loop_join_deg'}:
            op='low_hold'
        else:continue
        plan.update(dict.fromkeys(group,op))
    return plan


def assignment(item,actor,op,tried):
    if actor=='local':return local_holds(item)
    return {t:op for t in tracks(item) if op not in tried.get(t,())}


def hold_history(book):
    """Replay the exact bounded edits, keeping the most recent hold per group."""
    plan={}
    tried={}
    for call,item in zip(book['calls'],book['reports']):
        op=call['operation']
        if op not in tools.HOLDS:continue
        changes=call.get('holds')
        if not changes or changes!=assignment(item,call['actor'],op,tried):
            raise ValueError('Invalid weapon intervention')
        for name,value in changes.items():
            tried.setdefault(name,set()).add(value)
            # Reserving elbow travel is independent of the stock placement.
            # Keep the fitted mount if a trigger error survives the first cut.
            if value=='fold_margin' and plan.get(name) in ('forward_hold','low_hold'):
                value=plan[name]+'+fold_margin'
            plan[name]=value
    return plan,tried


def local_action(item):
    category=item['category']
    if category in ('swing','swing_arc'):
        # A consistent measurement already tells us which of the existing
        # two correction shots to try first. Mixed evidence goes to Astra.
        # Both use the normal ledger, without increasing the video budget.
        checks=item.get('checks') or []
        if len(checks)>=2:
            if set(checks)<={'shaft_clearance','head_clearance','torso'}:return 'swing_side'
            if set(checks)<={'arc','impact','travel'}:return 'swing_arc'
    if category=='motion' and item['rig']=='biped':
        applied=local_holds(item).values()
        return next((op for op in tools.HOLDS if op in applied),None)
    if category=='rig' and item['scripts'].count('fitcheck')>=3:
        if set(item['checks'])&{'endpoint','stretch','seams','socket'}:return 'open_pose'
    if category=='concept' and item.get('checks'):return studio_frame.placement(item['checks'])
    if category=='eyes':return 'clear_face'
    if category=='size':return 'texture_budget'
    if category=='tool' and item['stage'] not in ('concept','rig'):return 'retry_saved'


def first_remedy(reports):
    # A cleanly resolved fit does not make a later hammer or gun failure
    # ambiguous. Limit automatic repairs to one per independent step, even
    # across restarts or an intervening Astra operation. Treat alternate
    # diagnoses at the same step as one problem for escalation.
    def step(record):
        kind=record['category']
        if kind in ('rig','eyes'):return 'fit'
        if kind in ('swing','swing_arc'):return 'swing'
        if kind in ('unknown','tool'):return 'tool'
        return kind
    current=step(reports[-1])
    if all(step(r)!=current for r in reports[:-1]):
        return local_action(reports[-1])


def choices(job,book):
    if Path('declined.json').exists():return []
    item=book['reports'][-1]
    used={r['operation'] for r in book['calls']}
    if len(book['calls'])>=MAX_REPAIRS or sum(c['actor']=='astra' for c in book['calls'])>=MAX_ASTRA_REPAIRS:return []
    category=item['category']
    menu=[]
    if (category=='concept' and item['stage']=='concept' and item['checks'] and tools.not_filmed(job)
        and not Path('choices.json').exists() and Path('spec.json').is_file() and Path('Plates/rejected.json').is_file()):
        return [op for op in studio_frame.PROFILES if op not in used]
    if tools.not_filmed(job) and Path('choices.json').is_file():
        if category in ('rig','eyes') or item['stage'] in ('rig','mesh','concept'):
            menu.extend(['new_sculpt','open_pose'])
            if category=='eyes' or 'head' in item['checks']:menu.append('clear_face')
    if category in ('swing','swing_arc') and Path('tracking.json').exists():
        menu.extend(tools.SWINGS)
    if category=='motion' and item['rig']=='biped' and tracks(item) and Path('motion-complete.json').is_file():
        # A stance used on one gun can still be the right choice for a
        # different gun. Never repeat it on the group that already tried it.
        _,tried=hold_history(book)
        possible=[op for op in tools.HOLDS if assignment(item,'astra',op,tried)]
        preferred=local_holds(item)
        return sorted(possible,key=lambda op:-sum(v==op and op not in tried.get(t,()) for t,v in preferred.items()))
    if category=='size':menu.append('texture_budget')
    # No reconstruction with guessed values. One resume can resolve a
    # service/tool interruption via the real, signature-checked checkpoint.
    if category in ('unknown','tool') or not menu:menu.append('retry_saved')
    return [action for action in menu if action not in used]


def public(book):
    done=[x for x in book['calls'] if x['actor']=='astra']
    local=[]
    for call in book['calls']:
        if call['actor']=='local':
            local.append(call['operation'])
            local.extend(op for op in tools.HOLDS if op!=call['operation'] and op in call.get('holds',{}).values())
    return dict(version=1,phase=book['phase'],local=local,
                model=model.MODEL if done else '',operations=[x['operation'] for x in done],
                tokens=sum(x['tokens'] for x in done),initial=book['reports'][0]['category'])


def store(book):
    checkpoint.write(JOURNAL,book)


def new_book(job):
    return dict(version=1,revision=job.summary['revision'],id=job.key,started=int(time.time()),
                phase='initial',calls=[],reports=[],outages=0)


def read_book(job):
    if not JOURNAL.exists():return new_book(job)
    book=json.loads(JOURNAL.read_bytes())
    if (book['version']!=1 or book['id']!=job.key or book['revision']!=job.summary['revision']
        or book['phase'] not in ('assess','running','exhausted','recovered')
        or not 1<=len(book['reports'])<=MAX_REPAIRS+1 or len(book['calls'])>MAX_REPAIRS+1
        or any(c['operation'] not in model.TOOLS or c['actor'] not in ('astra','local') for c in book['calls'])):
        raise ValueError('Invalid intervention history')
    return book


def decide(job,book,agent):
    menu=choices(job,book)
    first=first_remedy(book['reports']) if menu else None
    if first and first in menu:
        call=dict(actor='local',operation=first,tokens=0)
    else:
        job.update('repair','Reviewing the character for repairs',intervention=public(book))
        options=menu or ['cannot_repair']
        try:
            if book.get('retry_at',0)>int(time.time()):raise Pending()
            result=agent(book['reports'],options)
            if result['operation'] not in options:raise model.Unavailable('No valid operation')
        except model.Unavailable:
            book['outages']+=1
            book['retry_at']=int(time.time())+min(600,15*2**min(book['outages'],6))
            store(book)
            raise Pending() from None
        book.pop('retry_at',None)
        call=dict(actor='astra',**result)
    op=call['operation']
    if op in tools.HOLDS:
        _,tried=hold_history(book)
        call['holds']=assignment(book['reports'][-1],call['actor'],op,tried)
    book['calls'].append(dict(call,at=int(time.time())))
    book['phase']='exhausted' if call['operation']=='cannot_repair' else 'running'
    store(book) # durable instruction before any work, including paid-lane resumes


def configure(job,book,env):
    for key in ENV_KEYS:env.pop(key,None)
    if not book['calls']:return 'initial'
    action=book['calls'][-1]['operation']
    job.summary['intervention']=public(book)
    job.intervention=action
    if (action=='retry_saved' and book['calls'][-1]['actor']=='astra'
            and 'casting_format' in book['reports'][-1].get('checks',[])):
        env['NIGHT_CAST_REVIEW']='1'
    # A later interrupted export must not undo an already accepted repair.
    # Reapply the exact previously selected edits on checkpoint replay.
    plan,_=hold_history(book)
    if any(c['operation']=='texture_budget' for c in book['calls']):env['NIGHT_REPACK']='1'
    if len(set(plan.values()))==1:
        env.update(NIGHT_RECUT_PROFILE=next(iter(plan.values())),NIGHT_RECUT_TRACKS=','.join(sorted(plan)))
    elif plan:
        env['NIGHT_RECUT_PLAN']=json.dumps(plan,sort_keys=True,separators=(',',':'))
    return action


def can_review(job,book):
    """A private trial is a final grading pass, never an alternative to a repair."""
    if (book['phase']!='exhausted' or not book['calls'] or
            book['calls'][-1].get('actor')!='astra' or
            book['calls'][-1].get('operation')!='cannot_repair' or
            Path('declined.json').exists() or not Path('choices.json').is_file() or
            not Path('tracking.json').is_file() or not Path('session.list').is_file() or
            not (job.runfolder/'hammer.json').is_file()):
        return False
    item=book['reports'][-1]
    if item['category']=='motion':
        import production_quality as quality
        report=optional(Path('Export')/(job.key+'.quality.json'))
        return bool(report.get('blockers') and quality.grade(report,exhausted=True)
                    and Path('motion-complete.json').is_file())
    return item['category'] in ('swing','swing_arc')


def last_review(job,book,env):
    # The ready snapshot is durable before the journal transitions. A restart
    # in that window must not fail the skin, spend tokens or run a second grade.
    if optional(job.state).get('stage')!='ready':
        if not can_review(job,book):return terminal(job,book)
        configure(job,book,env)
        job.intervention=''
        job.grade_review=True
        job.update('repair','Checking whether the remaining motion is playable',intervention=public(book))
        try:
            job.run()
        except (InterruptedError,KeyboardInterrupt):raise
        except Exception:
            traceback.print_exc()
            if optional(job.state).get('stage')!='ready':
                return terminal(job,book)
        if optional(job.state).get('stage')!='ready':raise Pending()
    book.update(phase='recovered',completed=int(time.time()))
    store(book)
    return 0


def terminal(job,book):
    if (not book['calls'] or book['calls'][-1].get('actor')!='astra' or
        book['calls'][-1].get('operation')!='cannot_repair'):raise Pending()
    item=book['reports'][-1]
    category=item['category']
    if category in ('tool','unknown'):category=book['reports'][0]['category']
    job.update('failed','Automatic repairs could not complete this skin.',failed_step=item['stage'],
               failed_tool=item['tool'],failure=category,intervention=public(book),
               policy_declined=Path('declined.json').is_file())
    return 1


def run(factory,*,problem,env,agent=model.decide):
    job=factory()
    book=read_book(job)
    while True:
        try:
            if book['phase']=='assess':decide(job,book,agent)
            if book['phase']=='exhausted':return last_review(job,book,env)
            if book['phase']=='recovered':
                # The authoritative ready file is written first.
                if optional(job.state).get('stage')!='ready':raise Pending()
                return 0
            action=configure(job,book,env)
            if action!='initial':
                job.update('repair','Checking the adjusted character',intervention=public(book))
            try:
                job.run()
            except (InterruptedError,KeyboardInterrupt):raise
            except Exception as exc:
                traceback.print_exc()
                # A ready publication wins a race with any teardown error.
                if optional(job.state).get('stage')=='ready':return 0
                record=diagnosis(job,exc,action,problem=problem)
                if record['category']=='motion' and book['calls']:
                    plan,_=hold_history(book)
                    record['holds']={t:plan[t] for t in tracks(record) if t in plan}
                book['reports'].append(record)
                book['phase']='assess'
                store(book)
                job=factory()
                continue
            if job.summary.get('stage')!='ready':raise Pending()
            if book['calls']:
                book.update(phase='recovered',completed=int(time.time()))
                store(book)
            return 0
        except Pending:
            job.update('repair','Waiting for the repair service',retry_at=book.get('retry_at',int(time.time())+60),
                       intervention=public(book))
            return 75
        except (InterruptedError,KeyboardInterrupt):
            job.update('queue','Resuming from the last saved step')
            return 75
