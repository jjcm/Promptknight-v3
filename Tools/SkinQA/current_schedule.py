"""Estimate a matched synthetic schedule from receipts and isolated loader comparisons."""
from argparse import ArgumentParser
import hashlib
import json
import math
from pathlib import Path
import sys

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import report
from report import read,study
import reader_retry
from production_budget import WAVE,LIMIT
from production_checkpoint import digest


def verified(root,name,slot):
    item=study.cases()[name]
    if not slot.startswith(name) or study.slot(item,slot[len(name):])!=slot:
        raise ValueError('Unknown subject')
    folder=root/'cases'/slot
    req=report.courier.spec(study.request(item))
    if (folder.resolve(strict=True)!=folder or read(folder/'request.json')!=req or
            (folder/'reference.jpg').exists()):
        raise ValueError('Use an unmodified synthetic study')
    return folder


def identity(path):
    files=['request.json','spec.json','choices.json','build-0.json']
    return hashlib.sha256(''.join(digest(path/name) for name in files).encode()).hexdigest()


def capture(root,logs):
    """Pair cold drawings with the pinned artist in the synthetic fit log."""
    result={}
    labels=[(name,name) for name in study.cases()]
    labels.extend((name,name+suffix) for name,suffix in report.history())
    labels.append(('bulldog','bulldogstopwatch'))
    for name,label in labels:
        # Some early synthetic camera tests lived beside their own logs
        # before the larger private volume was mounted.
        parent=root if (root/'cases'/label/'build-0.json').is_file() else logs
        folder=parent/'cases'/label
        if not (folder/'build-0.json').exists():continue
        verified(parent,name,label)
        if not any(r['stage']=='concept' for r in read(folder/'timeline.json',[])):continue
        pins=set()
        for group in ('fit','bench'):
            for path in logs.glob(label+'.'+group+'*.log'):
                if path.is_symlink():raise ValueError('Expected a private log')
                with path.open(errors='replace') as stream:
                    for line in stream:
                        if not line.startswith('run '):continue
                        for token in line.split():
                            if '/Tools/Forge/' not in token or not token.endswith('.py'):continue
                            cmd=Path(token)
                            if not cmd.is_absolute() or len(cmd.parents)<4:continue
                            pin=cmd.parents[2]
                            if (pin.name.startswith('forge-') and pin.parent==logs.parent.parent and
                                    cmd.parent==pin/'Tools/Forge' and not pin.is_symlink()):
                                pins.add(pin/'Tools/Forge/artist.py')
        if len(pins)!=1:continue
        pin=next(iter(pins))
        if not pin.is_file() or pin.is_symlink():continue
        direct='artist_loader.load(' in pin.read_text()
        clock=read(folder/'Plates/clock.json')
        if direct!=bool(clock):raise ValueError('Clock and drawing version disagree')
        result[label]=dict(identity=identity(folder),direct=direct)
    return result


def active(p,clock):
    """Count separate sculpt attempts up to and including the selected one."""
    count=read(p/'binding.json')['attempt']+1
    stages=[]
    for path in dict.fromkeys((clock,p)):
        rows=read(path/'timeline.json')
        for r,s in zip(rows,rows[1:]):
            if r['stage']!='mesh':continue
            index=r['attempt']-1
            if index>=count:continue
            record=read(path/f'build-{index}.json')
            if not record or read(p/f'build-{index}.json')!=record:
                raise ValueError('Sculpt provenance mismatch')
            if index!=len(stages):raise ValueError('Sculpt count mismatch')
            choice=record['concept']['choice']
            plate=path/'Concepts'/f'{choice}.png'
            manifest=record['inputs']
            if (record['action']!='prop' or record['name']!=read(p/'request.json')['id']
                    or digest(plate)!=manifest['source.png']
                    or ('direct_sculpt.py' in manifest)!=('sculpt_loader.py' in manifest)):
                raise ValueError('Changed sculpt receipt')
            elapsed=s['at']-r['at']
            if not math.isfinite(elapsed) or elapsed<=0:raise ValueError('Invalid sculpt time')
            stages.append((elapsed,'direct_sculpt.py' in manifest,record))
    if len(stages)!=count:raise ValueError('Incomplete selected sculpt attempts')
    return stages


def comparison(root,assets):
    ref=read(assets/'Sketch071.json')
    artists=ref['startup_s']
    if (len(ref['drawings'])!=3 or any(v['changed_pixels'] for v in ref['drawings'].values())
            or not artists['standard']>artists['direct']>0):
        raise ValueError('Need matching text-only plates')
    sculpt=read(assets/'SculptLoad072.json')
    tests=sculpt['cpu']
    gpu=sculpt['gpu']
    if (len(tests)!=2 or any(t['compared_tensors']!=3201 for t in tests)
            or any(v['changed'] for v in gpu['arrays'].values()) or gpu['flows']!=5):
        raise ValueError('Need verified flow and dense master comparisons')
    times=[r['standard_s']-r['direct_s'] for r in tests]
    if not 0<min(times)<=max(times):raise ValueError('Invalid flow estimate')
    source=verified(root,'giraffe','giraffehooves')
    job=read(source/'build-0.json')
    if job['seed']!=gpu['seed']:raise ValueError('Wrong sculpt replay')
    return dict(artist_s=round(artists['standard']-artists['direct'],3),
                flow_low_s=round(min(times),4),flow_high_s=round(max(times),4),
                min_sculpt_s=gpu['wall_s']),job


def estimate(run,standard,stages,short,probe):
    if (type(standard)!=bool or not stages or type(short) not in (float,int)
            or any(type(t) not in (float,int) or not math.isfinite(t) or t<=0 or type(fast)!=bool
                   for t,fast in stages)):
        raise ValueError('Invalid stage interval')
    if (any(type(probe[k]) not in (float,int) or not math.isfinite(probe[k]) or probe[k]<=0
            for k in ('artist_s','flow_low_s','flow_high_s','min_sculpt_s'))
            or probe['flow_low_s']>probe['flow_high_s']):
        raise ValueError('Invalid loader evidence')
    record=run.get('replay_estimate') or run.get('recut') or run['clock']
    phases={**record.get('prior_phases',{}),**run['clock']['seconds']}
    if 'replay_estimate' in run:
        phases['concept']=record['original_concept_s']
        phases['mesh']=record['original_mesh_s']+phases.get('mesh',0.)
    if abs(sum(t for t,fast in stages)-phases['mesh'])>.04:
        raise ValueError('Sculpt intervals disagree')
    start=record['paired_camera20_s']
    art=probe['artist_s'] if standard else 0.
    if art>=phases['concept'] or not 0<=short<phases['reader']:raise ValueError('Implausible saving')
    train=phases['samples']+phases['reader']
    saved=max(WAVE,train)-max(WAVE,train-short)
    base=start-art-saved
    def flows(change):
        # These CPU comparisons are a sensitivity case. The observed GPU
        # direct run is a floor on the estimate, not a benchmark for all bodies.
        return sum(min(change,max(0.,elapsed-probe['min_sculpt_s']))
                   for elapsed,fast in stages if not fast)
    return dict(mixed_s=start,artist_s=round(art,3),reader_s=round(saved,3),
                sculpts=len(stages),old_flows=sum(not fast for _,fast in stages),
                without_flow_credit_s=round(base,2),
                lower_credit_s=round(base-flows(probe['flow_low_s']),2),
                higher_credit_s=round(base-flows(probe['flow_high_s']),2))

def current(root,receipts,assets,partial=False):
    probe,job=comparison(root,assets)
    versions=('installed_worker','sculpt_source','tokens','triangles','size')
    latest=dict(report.history())
    costs={}
    def standard(path):
        record=receipts[path.name]
        if identity(path)!=record['identity'] or type(record['direct'])!=bool:
            raise ValueError('Drawing witness mismatch')
        return not record['direct']
    for label,item in study.cases().items():
        suffix=latest.get(label,'')
        run=report.measure(root,item,suffix,include_travel=False)
        if run.get('status')!='ready' or not run.get('budget'):
            if partial:continue
            raise ValueError('Missing measured actor')
        fitted=verified(root,label,run.get('recut',{}).get('source',run['run']))
        original=read(fitted/'replay.json',{}).get('source')
        if not original:original=label if 'replay_estimate' in run else fitted.name
        cold=verified(root,label,original)
        stages=active(fitted,cold)
        if any(any(row[k]!=job[k] for k in versions) for _,_,row in stages):
            raise ValueError('Incompatible sculpt loader')
        reader=read(fitted/'Readers/people.short.json')
        removed=0.
        if reader:
            q=reader_retry.decision(reader)
            if q['goal_met']:raise ValueError('Unexpected short schedule success')
            removed=q['remaining_at_retry_s']
        costs[label]=estimate(run,standard(cold),[(t,f) for t,f,r in stages],removed,probe)
    stats={}
    for k in ('mixed_s','without_flow_credit_s','lower_credit_s','higher_credit_s'):
        times=[row[k] for row in costs.values()]
        stats[k]=dict(**report.distribution(times),under_600_s=sum(t<LIMIT for t in times))
    # Same written request, different drawing and resulting surface. Keep
    # this cold check out of matched geometry and all scenario timings.
    earlier=verified(root,'bulldog','bulldog')
    recent=verified(root,'bulldog','bulldogstopwatch')
    if not standard(earlier) or standard(recent):raise ValueError('Wrong comparison builds')
    observed={}
    for key,folder in (('earlier',earlier),('later',recent)):
        intent=read(folder/'fitted.json')
        if not intent['binding']['verified']:raise ValueError('Missing fit')
        cutoff=intent['at']
        rows=[r for r in read(folder/'timeline.json') if r['at']<=cutoff]
        sample=report.clock(rows,cutoff,cutoff)
        observed[key]={name+'_s':sample['seconds'][name] for name in ('concept','mesh','rig')}
        observed[key]['active_s']=sample['active_s']
    first,last=[read(x/'binding.json') for x in (earlier,recent)]
    observed.update(same_request=True,same_mesh=first['mesh_sha256']==last['mesh_sha256'],
                    same_binding=first['bind_sha256']==last['bind_sha256'])
    return dict(wave_s=WAVE,actors=len(costs),measurements=probe,summary=stats,
                same_request_bulldog=observed,cases=costs)


if __name__=='__main__':
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('root',type=Path)
    stage=parser.add_mutually_exclusive_group(required=True)
    stage.add_argument('--capture',type=Path,help='Pinned synthetic logs on Sabin')
    stage.add_argument('--receipts',type=Path,help='Private drawing build receipt from --capture')
    parser.add_argument('--partial',action='store_true',help='Allow pending actors in a working copy')
    args=parser.parse_args()
    root=args.root.resolve(strict=True)
    if args.capture:
        result=capture(root,args.capture.resolve(strict=True))
    else:
        result=current(root,read(args.receipts),HERE.parents[1]/'Proof/Validation/Timing/GPU',args.partial)
    print(json.dumps(result,indent=2,allow_nan=False))
