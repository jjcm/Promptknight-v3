"""Audit private, synthetic study folders. Never read the live player queue."""
import argparse
from collections import Counter,defaultdict
import json
from pathlib import Path
import os
import statistics
import sys

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import study
import packed
sys.path.insert(0,str(HERE.parent/'Forge'))
import courier
import production_checkpoint as checkpoint
import production_quality as quality
import recovery

from production_budget import WAVE,LIMIT,PHASES,budget
FINAL=('ready','failed','held','wrong_fit','damaged_eyes','visual_miss')


def read(path,fallback=None):
    return json.loads(path.read_bytes()) if path.is_file() else fallback


def eye_camera(folder,key,start,stop):
    """Match one synthetic wide take to both Sabin clock readings and the stage window."""
    from datetime import datetime
    from zoneinfo import ZoneInfo,ZoneInfoNotFoundError
    import re
    path=folder/'film.log'
    if (not path.is_file() or path.is_symlink() or path.stat().st_size>8<<20
            or not re.fullmatch(r'p[0-9a-f]{32}',key)):return
    stem='runs/eyes_'+key+'/films/watch.mp4'
    marks=[r for r in path.read_text(errors='replace').splitlines()
           if '/films/watch.mp4' in r and r.startswith(('Filming ','Finished '))]
    if len(marks)!=2:return
    first,last=marks
    name=re.escape(stem)
    begin=re.fullmatch(r'Filming '+name+r' (\d+) (\d+) (.+)',first)
    end=re.fullmatch(r'Finished '+name+r' \(3, \d+, (\d+), (\d+)\) in (\d+\.\d) s\. Peak \d+\.\d+ GiB (.+)',last)
    if not begin or not end or begin.groups()[:2]!=end.groups()[1::-1]:return
    try:
        # This private bench writes Pacific local times to the whole second.
        # Retain the unsplit conservative timing on a different host or clock.
        zone=ZoneInfo('America/Los_Angeles')
        def stamp(raw):
            return datetime.strptime(raw,'%a %b %d %H:%M:%S %Y').replace(tzinfo=zone).timestamp()
        a=stamp(begin[3])
        b=stamp(end[4])
        seconds=float(end[3])
    except (ValueError,OverflowError,ZoneInfoNotFoundError):return
    if (0<seconds<=stop-start and start-1<=a<b<=stop and abs(b-a-seconds)<=1.05):
        return seconds


def paired_retakes(rows,retakes,stops,camera=None):
    """Measure only uninterrupted local camera work between consecutive ticks.

    Track also includes camera validation, pose fitting, face alignment and
    repeated metadata after a solve. A wide portrait shares a single tick
    with optical fitting. Split that tick only if the camera logged both
    timestamps and an independent rendering duration.
    """
    wide=[i for i,r in enumerate(rows) if r.get('message')=='Retaking the eyes with a wider lens']
    eyes=0.
    if wide:
        if not camera or len(wide)!=1 or wide[0]+1>=len(rows):return
        first,last=rows[wide[0]:wide[0]+2]
        if (first['stage']!='track' or last['stage']!='track' or
                type(first.get('films')) is not int or last.get('films')!=first['films']+1 or
                'retakes' in first or any(first['at']<=t<last['at'] for t in stops)):return
        eyes=eye_camera(*camera,first['at'],last['at'])
        if not eyes:return
    spans={}
    rounds=defaultdict(set)
    for (tool,attempt),n in retakes.items():
        if (type(tool)!=bool or type(attempt)!=int or not 1<=attempt<=(2 if tool else 3)
                or type(n)!=int or not 1<=n<=20):return
        rounds[tool].add(attempt)
    if any(ids!=set(range(1,max(ids)+1)) for ids in rounds.values()):return
    if any(r.get('retakes')==0 and (r.get('tool_pass',False),r.get('pass_number')) not in retakes for r in rows):
        return
    for first,last in zip(rows,rows[1:]):
        if first['stage']!='track' or last['stage']!='track' or 'retakes' not in first:continue
        k=first.get('tool_pass',False),first.get('pass_number')
        if k not in retakes or k!=(last.get('tool_pass',False),last.get('pass_number')):continue
        tick=first['retakes']
        if tick==last.get('retakes'):continue
        if type(tick)!=int or type(last.get('retakes'))!=int:return
        key=(*k,tick)
        if (last.get('retakes')!=tick+1 or key in spans or tick<0 or tick>=retakes[k]
                or first['at']>=last['at'] or any(first['at']<=t<last['at'] for t in stops)):
            return
        spans[key]=last['at']-first['at']
    if len(spans)!=sum(retakes.values()):return
    result=dict(retry_camera_s=round(sum(spans.values())+eyes,2),
                retry_waves=max((len(ids) for ids in rounds.values()),default=0)+len(wide))
    if eyes:result['eye_retry_camera_s']=eyes
    return result


def paired_projection(seconds,timing):
    """Count one 20-second camera wave per dependent correction round."""
    if 'retry_camera_s' not in timing or 'retry_waves' not in timing:return {}
    return dict(paired_camera20_s=round(seconds-timing['retry_camera_s']+WAVE*timing['retry_waves'],2))


def clock(rows,fitted,end=None,*,attempts=(),camera=None):
    """Count active stage intervals. Exclude queues and operator gaps after a fit."""
    times=defaultdict(float)
    first=None
    first_retry=None
    retakes={}
    last_count=0
    paused=0.
    stops=[r['end'] for r in attempts if r.get('status')=='failed' and 'end' in r]
    for i,row in enumerate(rows):
        at=row['at']
        stop=rows[i+1]['at'] if i+1<len(rows) else (end or at)
        if stop<at:raise ValueError('Invalid study chronology')
        stage=row['stage']
        if stage in ('ready','failed'):break
        for interrupted in stops:
            if at<=interrupted<stop:
                paused+=stop-interrupted
                stop=interrupted
        if stage not in PHASES+['queue']:raise ValueError('Unknown production stage')
        if fitted and fitted>=at and (i+1==len(rows) or rows[i+1]['stage']=='queue'):
            stop=min(stop,fitted) if stop>at else fitted
        times[stage]+=stop-at
        if stage=='video' and row['films']>=1 and not last_count:
            first=sum(v for k,v in times.items() if k=='video')-(stop-at)
        if stage=='video':last_count=max(last_count,row['films'])
        if stage=='track' and first_retry is None and row.get('retakes')==0:
            # Only the first uninterrupted retry is comparable with loading
            # the camera again. Later retries already share the same model.
            first_retry=False
            if i+1<len(rows):
                after=rows[i+1]
                if (after['stage']=='track' and after.get('retakes')==1
                        and after.get('pass_number')==row.get('pass_number')
                        and after.get('tool_pass')==row.get('tool_pass')
                        and stop==after['at']):
                    first_retry=stop-at
        if row.get('retakes'):
            key=(row.get('tool_pass',False),row['pass_number'])
            retakes[key]=max(retakes.get(key,0),row['retakes'])
    active=sum(times.get(k,0.) for k in PHASES)
    result=dict(seconds={k:round(t,2) for k,t in times.items()},active_s=round(active,2),
                initial_films=last_count,body_retakes=sum(retakes.values()))
    if rows and rows[-1]['stage']=='ready' and times.get('video'):
        result.update(paired_retakes(rows,retakes,stops,camera) or {})
    if paused:result['repair_pause_s']=round(paused,2)
    if first_retry:result['first_retry_s']=round(first_retry,2)
    if first is not None:
        result['first_film_s']=round(first,2)
        if last_count>1:result['later_film_mean_s']=round((times['video']-first)/(last_count-1),2)
    if rows and rows[-1]['stage']=='ready' and all(times.get(k,0)>0 for k in PHASES):
        # A what-if for local hardware. Preserve the actual local solver and
        # any later retakes. No B300, fal throughput or upload assumptions.
        projection=active-times['video']+max(0,WAVE-times['samples']-times['reader'])
        result['camera20_s']=round(projection,2)
        result.update(paired_projection(projection,result))
    return result


def distribution(values):
    if not values:return None
    p90=statistics.quantiles(values,n=10,method='inclusive')[8] if len(values)>1 else values[0]
    return dict(n=len(values),min=min(values),median=round(statistics.median(values),2),
                p90=round(p90,2),max=max(values))


def recut_source(item,folder,receipt):
    """A recut and its original must refer to exactly the same recorded material."""
    label=receipt['source']
    if not label.startswith(item['name']) or study.slot(item,label[len(item['name']):])!=label:
        raise ValueError('Unexpected recut source')
    base=folder.parent/label
    key=study.request(item)['id']
    if (base==folder or base.is_symlink() or (base/'recut.json').exists()
            or (base/'reference.jpg').exists() or (base/'visual-hold.json').exists()):
        raise ValueError('Expected an original study run')
    source=read(base/'state.json')
    if (source['stage']!='ready' or source['result']!=receipt['result'] or
            source['result']!=checkpoint.digest(base/'Export'/(key+'.pns'))):
        raise ValueError('Stale recut source')
    for file in ('request.json','binding.json','spec.json','tracking.json','fitted.json','motion-complete.json'):
        if not read(base/file) or read(base/file)!=read(folder/file):
            raise ValueError('Changed source during offline recut')
    return base


def recut_history(item,folder,receipt,schedule):
    """Join only an identical camera slate. Always keep the first export time separate."""
    base=recut_source(item,folder,receipt)
    label=base.name
    key=study.request(item)['id']
    if set(schedule['seconds'])!={'finish','export'}:
        raise ValueError('Unexpected camera work during recut')
    prior=clock(read(base/'timeline.json'),read(base/'fitted.json')['at'],
                attempts=read(base/'study.json',[]),camera=(base,key))
    original={}
    if (base/'replay.json').is_file():
        # A camera slate can itself come from a re-rigged sculpture.
        # Recover only the cold concept and sculpt intervals whose seed,
        # receipt, prompt and plate still match that first complete fit.
        prior_label=read(base/'replay.json').get('source')
        if (not isinstance(prior_label,str) or not prior_label.startswith(item['name']) or
                study.slot(item,prior_label[len(item['name']):])!=prior_label or
                prior_label in (label,folder.name) or (base.parent/prior_label).is_symlink()):
            raise ValueError('Unexpected replay source during recut')
        source=base.parent/prior_label
        joined=replay_estimate(source,base,read(base/'binding.json'),prior)
        if joined:
            original=dict(original_concept_s=joined['original_concept_s'],
                          original_mesh_s=joined['original_mesh_s'])
            prior['active_s']=joined['combined_active_s']
            prior['seconds']['concept']=original['original_concept_s']
            prior['seconds']['mesh']=original['original_mesh_s']+prior['seconds'].get('mesh',0.)
            prior['camera20_s']=joined['camera20_s']
    previous=prior['seconds']['finish']+prior['seconds']['export']
    active=round(prior['active_s']-previous+schedule['active_s'],2)
    record=dict(source=label,source_active_s=prior['active_s'],previous_finish_s=round(previous,2),
                prior_phases={k:v for k,v in prior['seconds'].items() if k in PHASES[:-2]},
                replacement_finish_s=schedule['active_s'],combined_active_s=active,
                body_retakes=prior['body_retakes'],new_films=0,**original)
    if 'camera20_s' in prior:
        record['camera20_s']=round(prior['camera20_s']-previous+schedule['active_s'],2)
        if 'retry_waves' in prior:
            record.update(retry_camera_s=prior['retry_camera_s'],retry_waves=prior['retry_waves'])
            if 'eye_retry_camera_s' in prior:record['eye_retry_camera_s']=prior['eye_retry_camera_s']
            record.update(paired_projection(record['camera20_s'],prior))
    return record


def replay_estimate(source,replay,binding,timing):
    """Join original drawing and sculpt times to a measured refit.

    Account for every retry. A replay can exhaust the original receipts
    and draw a fresh sculpt from an unused plate. Count that measured
    mesh interval once, independent of the original sculpting clock.
    """
    phases=timing['seconds']
    attempt=binding['attempt']
    if (type(attempt) is not int or attempt not in range(6) or phases.get('concept') or
            any(not phases.get(k) for k in PHASES[2:])):return
    builds=[f'build-{j}.json' for j in range(attempt+1)]
    shared=len(builds)
    recorded=read(replay/'timeline.json',[])
    def order(seq,phase):
        return list(dict.fromkeys(r.get('attempt') for r in seq if r['stage']==phase))
    if phases.get('mesh'):
        origin=read(replay/'replay.json',{})
        shared=origin.get('sculpts')
        if (type(shared) is not int or not 0<shared<len(builds) or origin.get('source')!=source.name
                or order(recorded,'mesh')!=list(range(shared+1,len(builds)+1))):
            return
        # Fresh receipts must belong to this actor and to the next unused
        # concepts in the recorded drawing order, with their original seeds.
        choices=read(replay/'choices.json',{})
        indices=choices.get('order',[])
        who=read(replay/'request.json',{}).get('id')
        if not indices or not who:return
        for index in range(shared,len(builds)):
            if (source/builds[index]).exists():return
            fresh=read(replay/builds[index],{})
            plate=indices[index%len(indices)]
            seed=choices.get('plates',{}).get(str(plate),{}).get('seed')
            if (fresh.get('name')!=who or fresh.get('concept',{}).get('choice')!=plate or
                    type(seed) is not int or fresh.get('seed')!=seed+7963*(index//len(indices))):
                return
    elif order(recorded,'mesh'):return
    for name in ['request.json','choices.json','spec.json',*builds[:shared]]:
        expected=read(source/name)
        if not expected or expected!=read(replay/name):return
    job=read(replay/builds[-1])
    if (not job or binding['job']!=job['id'] or binding['index']!=job['concept']['choice']
            or binding['seed']!=job['seed'] or not binding['verified']):return
    rows=read(source/'timeline.json',[])
    end=next((i for i,r in enumerate(rows) if r['stage']=='rig' and r.get('attempt')==shared),0)
    if not end:return
    if attempt:
        if (order(rows[:end],'mesh')!=list(range(1,shared+1)) or
                order(recorded,'rig')!=list(range(1,attempt+2))):return
    pre=clock(rows[:end+1],None)
    concept,mesh=(pre['seconds'].get(k) for k in ('concept','mesh'))
    if not concept or not mesh:return
    total=timing['active_s']+concept+mesh
    projection=total-phases['video']+max(0.,WAVE-phases['samples']-phases['reader'])
    return dict(original_concept_s=concept,original_mesh_s=mesh,sculpts=len(builds),reused_sculpts=shared,
                combined_active_s=round(total,2),camera20_s=round(projection,2),
                **paired_projection(projection,timing))


def travel(path,key,state):
    if not path.is_file():return None
    d=read(path)
    if (d['actors']!=1 or list(d['performers'])!=[key] or d['performers'][key]['sha256']!=state['result']
            or d['hz']!=[24,30,45,60,90,120] or d['frames']<=0 or d['surface_samples']<=0):
        raise ValueError('Unreal evidence belongs to a different package or sample schedule')
    return dict(frames=d['frames'],surface_samples=d['surface_samples'],
                contact=d['contact'],failures=len(d['failures']))


def gameplay(root,name,mode,state):
    path=root/(name+'.'+mode+'.json')
    if not path.is_file():return
    row=read(path)
    if (row['run']!=name or row['mode']!=mode or row['sha256']!=state['result']
            or not quality.finite(row['data'])):
        raise ValueError('Stale or invalid Unreal gameplay report')
    d=row['data']
    if mode=='drive':
        if d['combinations']!=240 or d['hz']!=[24,30,45,60,90,120] or d['frames']!=177120:
            raise ValueError('Incomplete drive check')
    elif mode=='hammer':
        if (d['contacts']['swings']!=72 or d['surface']['frames']!=4326 or
                d['surface']['vertices']<100*4326 or
                d['impact']['frames']<72 or d['impact']['frames']>4326 or
                d['surface']['core']>0 and not d['failures']):
            raise ValueError('Incomplete melee check')
    else:raise ValueError('Unknown gameplay check')
    return d


def lining_check(entry,package,tracks):
    """Require evidence on the final topology and a complete set of frames."""
    ints=('vertices','triangles','final_vertices','final_triangles','edges','frames','front_views',
          'holes_before','holes_after','through_before','through_after','rear_support')
    if (any(type(entry.get(k)) is not int or entry[k]<0 for k in ints)
            or entry['final_vertices']!=package['vertices'] or entry['final_triangles']!=package['triangles']
            or not 80<entry['vertices']<min(2400,entry['final_vertices'])
            or not 0<entry['triangles']<entry['final_triangles']
            or not 0<entry['edges']<=3*entry['triangles']
            or set(tracks)!=quality.TRACKS or entry['frames']!=sum(t['frames'] for t in tracks.values())
            or entry['front_views']!=5 or entry['rear_support']<4800
            or not .009*entry['rear_support']<=entry['through_before']<=entry['holes_before']<=.155*entry['rear_support']
            or entry['through_after']>.2*entry['through_before'] or entry['holes_after']>.2*entry['holes_before']
            or any(type(entry.get(k)) not in (int,float) for k in ('edge_min','edge_max'))
            or not .2<=entry['edge_min']<=1<=entry['edge_max']<=3.2):
        raise ValueError('Unmatched or unsafe interior repair')
    return {k:entry[k] for k in ints+('edge_min','edge_max')}


def shell_check(case,package,tracks):
    """Match packed surface measurements independently of the pre-pack check."""
    report=case['package']
    tests=report['tracks']
    if (set(tests)!=quality.TRACKS or set(tests)!=set(tracks) or
            case['final_vertices']!=package['vertices'] or type(report['edges']) is not int or
            not 0<report['edges']<=11000 or report['samples']!=sum(min(21,t['frames']) for t in tracks.values())):
        raise ValueError('Unmatched packed geometry')
    warnings=[]
    for name,t in tests.items():
        low,high=t.get('p01'),t.get('p99')
        if (any(type(v) not in (int,float) for v in (low,high)) or
                not quality.EDGE_MIN[1]<=low<=high<=quality.EDGE_MAX[1]):
            raise ValueError('Unsafe packed surface')
        if low<quality.EDGE_MIN[0] or high>quality.EDGE_MAX[0]:warnings.append(name)
    if sorted(warnings)!=sorted(report['warnings']) or report['blockers']:
        raise ValueError('Unmatched packed surface warnings')
    return dict(tracks=len(tests),samples=report['samples'],edges=report['edges'],
                p01_min=min(t['p01'] for t in tests.values()),p99_max=max(t['p99'] for t in tests.values()),
                warnings=len(warnings))


def crease_check(entry,package,tracks):
    """Both packed weightings must cover all authored actions."""
    import drape
    shell_check(dict(entry,package=entry['original']),package,tracks)
    after=shell_check(entry,package,tracks)
    first,later=entry['original'],entry['package']
    if (type(entry.get('hem')) is not int or not 200<=entry['hem']<=package['vertices']
            or not drape.improved(first,later)):
        raise ValueError('Unexpected motion change in robe')
    return dict(after,hem=entry['hem'],before=first['tracks']['crouch']['p01'],
                after=later['tracks']['crouch']['p01'])


def review(p,key,rig,state,preview=None):
    out=p/'Export'
    manifest=read(out/(key+'.json'))
    pns=out/(key+'.pns')
    if (manifest['id']!=key or manifest['fallback'] or set(manifest['tracks'])!=quality.TRACKS or
            pns.stat().st_size!=manifest['bytes'] or pns.stat().st_size>courier.LIMITS['result'] or
            checkpoint.digest(pns)!=manifest['sha256'] or manifest['sha256']!=state['result'] or
            checkpoint.digest(p/'Portraits'/(key+'.png'))!=state['portrait']):
        raise ValueError('Missing original tracks or mismatched package and preview')
    def data(field):return read(out/(key+'.'+field+'.json'))
    kind=rig['spec']['rig']
    motion=data('motion')
    audit=quality.assess(kind,motion,data('bounds'),grips=data('grips'),socket=data('socket'),
            feet=len(rig['aux'].get('feet',[])),
            forearms='claws' in rig['aux'] and rig['aux'].get('pairs')==2)
    saved=data('quality')
    if (saved and audit!=saved) or (not saved and state['revision']>=76):
        raise ValueError('Stored quality report differs from the fresh measurements')
    package=packed.inspect(pns,key,manifest,motion,audit,aux=rig['aux'],preview=preview)
    patch=data('lining')
    if patch:package['lining']=lining_check(patch,package,manifest['tracks'])
    fold=data('drape')
    if fold:package['drape']=crease_check(fold,package,manifest['tracks'])
    case=data('case')
    if case and 'package' in case:package['shell']=shell_check(case,package,manifest['tracks'])
    selected=data('selected')
    if (len(selected)!=36 or len({x['action'] for x in selected})!=36 or
            not quality.finite(selected)):raise ValueError('Incomplete selected camera evidence')
    camera=dict(error_px=distribution([r['weighted'] for r in selected]),
                suspect=[r['action'] for r in selected if r['suspect']],
                changed=sum(d['changed'] for d in data('decision')))
    return dict(package=package,camera=camera,audit=audit)


def measure(root,item,suffix='',*,previews=None,include_travel=True):
    name=study.slot(item,suffix)
    p=root/'cases'/name
    req=courier.spec(study.request(item))
    key=req['id']
    record=dict(case=item['name'],run=name,expected=item['expected'],status='pending')
    if not p.exists():return record
    if read(p/'request.json')!=req or (p/'reference.jpg').exists():
        raise ValueError('Expected a synthetic study, refusing other inputs')
    fit=read(p/'fitted.json',{})
    timeline=read(p/'timeline.json',[])
    state=read(p/'state.json',{})
    rows=read(p/'study.json',[])
    run=rows[-1] if rows else {}
    failure=run.get('status')=='failed' or state.get('stage')=='failed'
    record.update(status='running',clock=clock(timeline,fit.get('at'),run.get('end'),attempts=rows,camera=(p,key)),
                  sculpts=len(list(p.glob('build-*.json'))))
    prior=[r.get('stage','unknown') for r in rows[:-1] if r.get('status')=='failed']
    if prior:record['resumed_from']=prior
    issue=study.visual_hold(p,item)
    if issue:record['visual_issue']=issue
    rig=read(p/'Binds/Local'/key/'rig.json')
    if fit:
        if (not rig or rig['spec']['rig']!=fit['rig'] or not fit['binding']['verified'] or
                fit['binding']!=read(p/'binding.json')):
            raise ValueError('Missing validated rig')
        info=dict(rig=fit['rig'],match=study.matches(item,rig['spec'],rig['aux']),
                  candidate=fit['binding']['attempt']+1,planned=fit['shots'])
        if 'pairs' in rig['aux']:info.update(walking_pairs=rig['aux']['pairs'],claws=bool(rig['aux'].get('claws')))
        record.update(fit=info,status='fitted' if info['match'] else 'wrong_fit')
        if any(r['stage']=='concept' for r in timeline):
            start=[r for r in timeline if r['at']<=fit['at']]
            info['active_s']=clock(start,fit['at'],fit['at'])['active_s']
        face=p/'Expressions'/key
        if recovery.torn_eyes(read(p/'Binds/Local'/key/'undercoat.json',{}),rig,
                              read(face/'boxes.json',{}),read(face/'socket.json',{})):
            record.update(status='damaged_eyes')
            return record
    if record['status']=='wrong_fit':return record
    if issue and state.get('stage')!='ready':
        record['status']='visual_miss'
        return record
    if failure:
        record.update(status='failed',stage=run.get('stage',state.get('stage')))
        audit=read(p/'Export'/(key+'.quality.json'))
        if audit and audit.get('blockers'):record.update(status='held',blockers=audit['blockers'])
        return record
    if state.get('stage')!='ready':return record
    if not fit:raise ValueError('Missing fitting receipt')
    path=previews/(name+'.png') if previews is not None else None
    record.update(review(p,key,rig,state,path))
    record.update(revision=state['revision'],films=state['films']+record['clock']['body_retakes'],
                  status='ready' if record['audit']['passed'] else 'held')
    if any(record['package']['eyes'].get(k) for k in ('hidden','detached')):record.update(status='held')
    claws=record['package'].get('forearms')
    if claws and (claws['under_floor'] or claws['crossed']):
        record.update(status='held',motion_issue='clipping')
    if record['package']['detached']:
        record.update(status='held',visual_issue='detached_body')
    if issue:record['status']='held'
    if (p/'recut.json').is_file():
        record['recut']=recut_history(item,p,read(p/'recut.json'),record['clock'])
        record['films']+=record['recut']['body_retakes']
    elif suffix:
        source=read(p/'replay.json',{}).get('source',item['name'])
        if (not source.startswith(item['name']) or
                study.slot(item,source[len(item['name']):])!=source or
                source==name or (root/'cases'/source).is_symlink()):
            raise ValueError('Unrecognized study source')
        estimate=replay_estimate(root/'cases'/source,p,fit['binding'],record['clock'])
        if estimate:record['replay_estimate']=estimate
    probe=travel(root/(name+'.travel.json'),key,state) if include_travel else None
    if probe:
        record['unreal']=probe
        if probe['failures']:record['status']='held'
    if include_travel:
        for mode in ('drive','hammer'):
            data=gameplay(root,name,mode,state)
            if data:
                record[mode]=data
                if data['failures']:record['status']='held'
    training=read(p/'tracking.json')
    prof=read(p/'Readers'/(training['family']+'.json'))
    if prof:
        selected=prof['after'][prof['selected']]
        record['tracking']=dict(steps=len(prof['after']),early_stop_goal=prof['goal_met'],
            p95_px=round(selected['p95'],3),held_out=prof['validation'])
    plan=budget(record)
    if plan:record['budget']=plan
    return record


def selected_budget(rows):
    """One projection per latest valid case. Keep replay and recut counts explicit."""
    cases=[r for r in rows if r['status']=='ready' and r.get('budget')]
    if not cases:return {}
    types=Counter('recut' if 'recut' in r else 'refit' if 'replay_estimate' in r else 'fresh' for r in cases)
    totals=[(r.get('replay_estimate') or r.get('recut') or r['clock'])['paired_camera20_s'] for r in cases]
    result=dict(fresh=types['fresh'],refit=types['refit'],recut=types['recut'],
                under_600_s=sum(t<LIMIT for t in totals),seconds=distribution(totals))
    for key in ('reader_only_x','concept_mesh_reader_x','all_nonfilm_x'):
        values=[r['budget'][key] for r in cases]
        feasible=[v for v in values if v is not None]
        result[key]=dict(unreachable=len(cases)-len(feasible),
                         required_for_all=max(feasible) if len(feasible)==len(cases) else None)
    return result


def summarize(subjects):
    originals=[trials[0] for trials in subjects]
    last=[trials[-1] for trials in subjects]
    attempts=[a for trials in subjects for a in trials]
    done=[r for r in last if r['status']=='ready']
    fresh=[r['clock'] for r in done if 'camera20_s' in r['clock']]
    joined=[r['replay_estimate'] for r in done if r.get('replay_estimate')]
    recuts=[r['recut']['camera20_s'] for r in done if 'camera20_s' in r.get('recut',{})]
    # Record the cost of a full run even if its game checks later held it.
    # Never pass off a recut or a reused sculpt as a fresh observation.
    finished=[r['clock'] for r in attempts if 'camera20_s' in r.get('clock',{})]
    native=Counter()
    tally=Counter()
    for r in done:
        for k in ('tracks','frames','armed','contacts'):tally[k]+=r['audit'][k]
        tally['animated_eyes']+=2*int(r['audit']['eye_controls'])
        tally['warnings']+=len(r['audit']['warnings'])
        tally['films']+=r['films']
        tally['retakes']+=r['films']-r['fit']['planned']
    # Count failed gameplay checks as well as passing ones. A native hold
    # should not erase its own evidence from the summary.
    for r in last:
        if r.get('unreal'):
            native['packages']+=1
            for name in ('frames','surface_samples','failures'):native[name]+=r['unreal'][name]
        if r.get('drive'):
            native['drive_packages']+=1
            for k in ('combinations','frames','failures'):native['drive_'+k]+=r['drive'][k]
        if r.get('hammer'):
            native['hammer_packages']+=1
            native['hammer_swings']+=r['hammer']['contacts']['swings']
            native['hammer_failures']+=r['hammer']['failures']
            for k in ('core','edge','vertices','frames'):native['hammer_'+k]+=r['hammer']['surface'][k]
            for k in ('core','edge','vertices','frames'):native['impact_'+k]+=r['hammer']['impact'][k]
    def count(runs):return dict(Counter(x['status'] for x in runs))
    def rates(runs):
        closed=[a for a in runs if a['status'] in FINAL or a.get('fit')]
        failures=sum(x['status'] in ('damaged_eyes','visual_miss') or bool(x.get('visual_issue')) or
                     not x.get('fit',{}).get('match',False)
                     for x in closed)
        filmed=[x for x in closed if x['status'] in ('ready','held') or
                (x.get('fit',{}).get('match') and x['status']=='failed')]
        blocked=sum(x['status']!='ready' for x in filmed)
        return dict(fit_checked=len(closed),fit_misses=failures,
            fit_miss_pct=round(100*failures/len(closed),2) if closed else None,
            full_attempts=len(filmed),full_failures=blocked,
            full_miss_pct=round(100*blocked/len(filmed),2) if filmed else None,
            resumed_after_failure=sum(bool(x.get('resumed_from')) for x in closed))
    def durations(clocks):
        values={k:distribution([x['seconds'][k] for x in clocks]) for k in PHASES}
        for k in ('active_s','camera20_s','paired_camera20_s','first_film_s','later_film_mean_s','first_retry_s'):
            values[k]=distribution([x[k] for x in clocks if k in x])
        return values
    return dict(study=study.STUDY,planned=len(subjects),first=count(originals),latest=count(last),
        first_quality=rates(originals),latest_quality=rates(last),completed=dict(tally),
        initial_fit_s=distribution([r['fit']['active_s'] for r in originals if 'active_s' in r.get('fit',{})]),
        fresh_timing=durations(fresh),all_timing=durations(finished),selected_budget=selected_budget(last),
        projected_under_10_min=sum(x['camera20_s']<LIMIT for x in fresh),
        recut_camera20_s=distribution(recuts),
        paired_replay_camera20_s=distribution([r['paired_camera20_s'] for r in joined if 'paired_camera20_s' in r]),
        paired_recut_camera20_s=distribution([r['recut']['paired_camera20_s'] for r in done
            if 'paired_camera20_s' in r.get('recut',{})]),
        replay_camera20_s=distribution([r['camera20_s'] for r in joined]),unreal=dict(native),
        trials=attempts)


def history(path=HERE/'history.json'):
    """Explicit order of the private trial folders. Never infer by mtime."""
    items=study.cases()
    rows=read(path)
    if not isinstance(rows,dict) or set(rows)!=set(items):raise ValueError('Expected all study cases')
    seen=set(items)
    variants=[]
    for name in items:
        if type(rows[name]) is not list:raise ValueError('Expected a list of repeat suffixes')
        for suffix in rows[name]:
            if type(suffix) is not str:raise ValueError('Expected a repeat suffix')
            key=study.slot(items[name],suffix)
            if key in seen:raise ValueError('Duplicate study slot')
            seen.add(key)
            variants.append((name,suffix))
    return variants


def collect(root,repeats,*,previews=None):
    items=study.cases()
    variants={name:[''] for name in items}
    for name,suffix in repeats:
        if name not in items or suffix in variants[name]:raise ValueError('Invalid repeated case')
        variants[name].append(suffix)
    report=summarize([[measure(root,items[name],suffix,previews=previews) for suffix in choices]
                      for name,choices in variants.items()])
    if not quality.finite(report):raise ValueError('Invalid study measurement')
    return report


def main():
    os.umask(0o077)
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root',type=Path)
    parser.add_argument('--history',action='store_true',help='Replay the recorded ShapeStudy01 suffix order')
    parser.add_argument('--repeat',nargs=2,action='append',default=[],metavar=('CASE','SUFFIX'))
    parser.add_argument('--strict',action='store_true',help='Fail unless every final case shipped locally')
    parser.add_argument('--board',action='store_true',help='Create a private local HTML contact sheet')
    parser.add_argument('--numbers',action='store_true',help='Export aliases and numeric measurements only')
    parser.add_argument('--require-travel',action='store_true',help='Require a passing Unreal sweep for each case')
    parser.add_argument('--require-gameplay',action='store_true',help='Require passing drive and hammer sweeps')
    args=parser.parse_args()
    root=study.private(args.root.resolve(strict=True))
    previews=study.private(root/'eyes') if args.board else None
    repeats=(history() if args.history else [])+args.repeat
    report=collect(root,repeats,previews=previews)
    checkpoint.write(root/'review.json',report)
    if args.numbers:
        import numeric_report
        checkpoint.write(root/'numbers.json',numeric_report.summary(report,study,sys.modules[__name__]))
    if args.board:
        import board
        board.render(root,report)
    print(json.dumps({k:v for k,v in report.items() if k!='trials'},indent=2))
    if args.strict and report['latest'].get('ready')!=report['planned']:sys.exit(1)
    native=report['unreal']
    if args.require_travel and (native.get('packages')!=report['planned'] or native['failures']):sys.exit(1)
    if args.require_gameplay and any(native.get(mode+'_packages')!=report['planned'] or
                                     native[mode+'_failures'] for mode in ('drive','hammer')):sys.exit(1)


if __name__=='__main__':main()
