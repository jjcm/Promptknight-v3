"""Collect the finite 37-shot, swing-enabled in-house tests on Sabin.

The stopwatches are ascending wall times. Reader fits are intervals *inside*
the camera window. Do not add a second solve pass to a streaming run.
"""
import argparse
import hashlib
import json
import re
import subprocess
from pathlib import Path
from statistics import median


def read(p):return json.loads(p.read_bytes())


def ensure(ok,msg):
    if not ok:raise ValueError(msg)


def solve_clock(job,body=37):
    ensure(body in (37,40),'Unknown recording set')
    key=job.name
    events=read(job/'timeline.json')
    end=events[-1]
    ensure(end['stage']=='ready' and end['generator']=='TRELLIS.2' and end['revision']>=44,'Not a completed test')
    start=events[0]['at']
    log=(job/'film.log').read_bytes()
    pattern=rb'^Finished runs/((?:eyes_)?'+key.encode()+rb')/films/(\w+)\.mp4 .* in ([0-9.]+) s\. Peak ([0-9.]+) GiB'
    shots=[dict(take=k.decode(),face=role.startswith(b'eyes_'),seconds=float(t),peakGiB=float(m))
           for role,k,t,m in re.findall(pattern,log,re.M)]
    n=end['films']
    ensure(n>=body and len(shots)>=n and sum(not s['face'] for s in shots[:n])==body,'Partial camera log')
    solve=read(job/'solve.json')
    ensure(solve['takes']==body and not solve['reused'],'Interrupted or reused motion')
    train=read(job/'tracking.json')
    family=train['family']
    def lesson(p):
        if not p.is_file():return None
        raw=read(p)
        chosen=raw['after'][raw['selected']]
        return dict(plan=raw['schedule']['name'],epochs=len(raw['after']),selected=raw['selected']+1,
                    sec=raw['after'][-1]['elapsed'],p95=chosen['p95'],goal=raw['goal_met'])
    reports=[lesson(job/'Readers'/(family+s)) for s in ('.short.json','.json')]
    elapsed=lambda p:p.stat().st_mtime-start
    zero=round(elapsed(job/'solve.json')-solve['elapsed'],3)
    recuts=sorted(job.glob('retakes-*.json'))
    # Rev 44 could overwrite a gun retake log when the hammer also had a
    # retry. Recover film identity from its original fit, never infer timings.
    cuts=[dict(elapsed=d['elapsed'],rows=d['rows']) for d in map(read,recuts)]
    indexed={row['take']:row['film'] for c in cuts for row in c['rows']}
    for s in shots[n:]:
        if s['face']:continue
        take=s['take']
        ensure(re.fullmatch('[a-z_0-9]+',take),'Invalid take')
        fit=read(job/'runs'/key/'clips'/take/'fit.json')
        film=hashlib.sha256((job/'runs'/key/'films'/(take+'.mp4')).read_bytes()).hexdigest()
        ensure(fit['role']==key and fit['reader']==solve['reader'] and fit['take']==take
                and fit['film']==film==indexed.get(take,film),'Unverified retake')
        if take not in indexed:
            cuts.append(dict(elapsed=None,fromFit=True,rows=[dict(take=take,film=film)]))
            indexed[take]=film
    provenance=read(job/'binding.json')
    plates=sorted((job/'Plates').glob('[1-6].json'))
    ink=job/'Restoration/colors.json'
    return dict(key=key,revision=end['revision'],bundle=end['result'],title=end['title'],rig=end['rig'],
              initial=n,shots=shots,filmLog=hashlib.sha256(log).hexdigest(),
              streamStart=zero,solver={k:solve[k] for k in ['reader','elapsed','workers','rows']},
              polish=read(job/'polish.json')['elapsed'],
              cuts=cuts,
              family=family,lessons=[r for r in reports if r],
              designs=[round(elapsed(p),3) for p in plates],sketched=round(elapsed(job/'spec.json'),3),
              choice=provenance['attempt']+1,portrait=provenance.get('portrait_repair',{}).get('atlas'),
              volume=read(ink)['origin'] if ink.is_file() else None)


def remote(queue):
    root=Path.home()/'demoBuild/prompts-night/jobs'
    result={}
    for name,key in queue.items():
        ensure(re.fullmatch(r'p[0-9a-f]{32}',key),'Invalid test identifier')
        result[name]=solve_clock(root/key)
    return result


# LOCAL CLIENT
PROOF=Path(__file__).resolve().parents[2]/'Proof/Validation'
REPORTS=PROOF/'Timing/Field'


def details(original,record,body=37):
    clock=original[0]['at']
    def first(stage):return next(e['at']-clock for e in original if e['stage']==stage)
    marks=[0]+[first(k) for k in ['concept','mesh','samples','reader','video','track','finish','export','ready']]
    ensure(all(a<=b for a,b in zip(marks,marks[1:])),'Timeline moved backwards')
    raw=dict(zip(('waiting','design','sculpt','labels','training','filming','review','polish','export'),
                 [round(b-a,3) for a,b in zip(marks,marks[1:])]))
    holds=[b['at']-a['at'] for a,b in zip(original,original[1:]) if
           a['stage']=='failed' and b['stage']=='track' and b.get('repair')=='grip']
    if holds:
        raw['hold']=round(sum(holds),3)
        raw['review']=round(raw['review']-raw['hold'],3)
        ensure(min(holds)>=0 and raw['review']>0,'Invalid operator interval')
    last=original[-1]
    solver=record['solver']
    rows=solver['rows']
    ensure(len(rows)==body and len(set(r['take'] for r in rows))==body,'Lost a motion track')
    ensure(not set(r['take'] for r in rows).symmetric_difference(s['take'] for s in record['shots'][:last['films']] if not s['face']),'Camera and solver disagree')
    ensure(all(0<=r['observed']<=r['complete']<=solver['elapsed']+.05 for r in rows),'Invalid solve clock')
    at=record['streamStart']
    finish=[at+r['complete'] for r in rows]
    ensure(at>marks[5]-3 and at<marks[6] and max(finish)<marks[7],'Reader clock outside filming or fitting window')
    overlap=sum(x<=marks[6] for x in finish)
    # The total of in-flight durations is work, not elapsed time. Merge
    # intervals so even a burst of simultaneous actions is counted once.
    active=0.
    cursor=marks[5]
    for a,b in sorted((at+r['observed'],at+r['complete']) for r in rows):
        active+=max(0.,min(marks[6],b)-max(cursor,a))
        cursor=max(cursor,b)
    films=record['shots'][:record['initial']]
    initial=sum(s['seconds'] for s in films)
    extra=sum(s['seconds'] for s in record['shots'][record['initial']:])
    casts=[e['at']-clock for e in original if e['stage']=='mesh']+[marks[3]]
    mesh=[round(original[i+1]['at']-e['at'],3) for i,e in enumerate(original) if e['stage']=='mesh']
    retries=[round(b-a,3) for a,b in zip(casts,casts[1:])]
    # The portable plate can eliminate replay. Its bake, camera comparison
    # and deformation checks remain on the real critical path.
    colors=0
    for i,e in enumerate(original):
        if e['message'].startswith('Sampling the original'):
            colors+=original[i+1]['at']-e['at']
    ensure(initial<=raw['filming']+1. and extra<=raw['review']+1.,'Video duration outside stage')
    return dict(total=round(marks[-1],3),stages=raw,firstRender=round(initial,2),
                otherVideo=round(extra,2),sculpts=retries,models=mesh,colors=round(colors,3),
                concurrent=overlap,overlapSeconds=round(active,3),streamTail=round(max(0,max(finish)-marks[6]),3),
                lead=round(marks[6]-max(finish),3),lastMotion=round(max(finish),3),
                maxFit=round(max(r['complete']-r['observed'] for r in rows),3),
                medianFit=round(median(r['complete']-r['observed'] for r in rows),3),
                peak=max(s['peakGiB'] for s in record['shots']))


def validate(folder,record):
    ev=read(folder/'timeline.json')
    last=ev[-1]
    key=record['key']
    ensure(read(folder/'binding.json')['id']==key,'Unexpected actor')
    manifest=read(folder/'bundle.json')
    motion=read(folder/'sources.json')
    hammer=read(folder/'mallet.json')
    ensure(record['bundle']==last['result']==motion['bundle_sha256']==manifest['sha256'],'Different export')
    ensure(record['revision']==last['revision'] and record['initial']==last['films'],'Different timeline')
    ensure(not manifest['fallback'] and len(manifest['tracks'])==51,'Incomplete library')
    ensure(hammer['selected']['role']==key and len(hammer['selected']['strikes'])==2,'Missing hammer')
    verdicts=read(folder/'decision.json')
    base={row['action']:row['original']['film'] for row in verdicts}
    base['swing']=next(r['film'] for r in record['solver']['rows'] if r['take']=='swing')
    observed={r['take']:r['film'] for r in record['solver']['rows']}
    ensure(base==observed,'First-pass solver input mismatch')
    filmed={**observed,**{r['take']:r['film'] for c in record['cuts'] for r in c['rows']}}
    ensure(set(filmed)=={s['take'] for s in record['shots'] if not s['face']},'Unmatched camera take')
    ensure(hammer['selected']['film']==filmed.get(hammer['selected']['take']),'Hammer source missing')
    for d in verdicts:
        source=motion['films'][d['action']]
        ensure(d['selected']['film']==source['film'] and source['film']==filmed.get(d['selected']['take']) and
               source['reader']==record['solver']['reader'],'Selection is not tied to its camera')
    times=details(ev,record)
    ensure(abs(sum(times['stages'].values())-times['total'])<.01,'Unaccounted work')
    return dict(times,**{k:record[k] for k in ('title','revision','initial','rig','family','choice','portrait',
           'volume','lessons','designs','sketched')},retakes=len(record['shots'])-record['initial'],
           changed=[d['action'] for d in verdicts if d['changed']],workers=record['solver']['workers'])


def collect(names,host):
    ensure(all(re.fullmatch('[a-z]+[0-9]*',n) for n in names),'Invalid test labels')
    queue={n:read(PROOF/'Live'/n/'binding.json')['id'] for n in names}
    program=Path(__file__).read_text().split('# LOCAL'+' CLIENT')[0]
    program+='\nprint(json.dumps(remote('+repr(queue)+')))\n'
    results=json.loads(subprocess.check_output(['ssh','-o','BatchMode=yes',host,'python3','-B','-'],input=program.encode()))
    REPORTS.mkdir(exist_ok=True,parents=True)
    for name,record in results.items():
        summary=validate(PROOF/'Live'/name,record)
        (REPORTS/(name+'.json')).write_text(json.dumps(dict(summary=summary,record=record),indent=2)+'\n')


def replay_details(out):
    # These checks use preserved inputs and fresh Sabin runs. They alter
    # only the what-if model, never the wall clock for the original run.
    for tag,file in [('lagoon','CoralPearl'),('cider','SquidPost')]:
        a=read(PROOF/'Readers'/(file+'.json'))
        meta=read(PROOF/'Live'/tag/'bundle.json')
        trial=a['validation']['continuation'][0]
        ensure(a['actor']==meta['id'] and trial['goal_met'],'Wrong replay actor or unqualified tracker')
        for k in ('original','alternative'):
            item=a[k]
            ensure(item['grip_frames']>=3200 and len(item['clips'])==51 and item['loose_grips']==0,
                   'Incomplete grip replay '+tag)
        if tag=='lagoon':
            r=out[tag]
            ensure(a['films']==37 and a['strike']['strikes']==2,'Incomplete hammer replay')
            ensure([e['sec'] for e in r['lessons']]==[e['end_s'] for e in a['validation']['previous']],
                   'Wrong training comparison')
            saved=round(sum(e['sec'] for e in r['lessons'])-trial['end_s'],3)
            ensure(0<saved<r['stages']['training'],'Training replay')
            r['replay']=dict(kind='tracking',saved=saved,
                    before=a['camera_original']['cameras_px']['p95'],after=a['camera_alternative']['cameras_px']['p95'],
                    grip=item['grip_frames'],url='Readers/'+file+'.json')
    fit=read(PROOF/'Rigs/Sunspot.json')
    meta=read(PROOF/'Live/biscuit/bundle.json')
    ensure(fit['actor']==meta['id'] and len(fit['rows'])==2,'Wrong meshes')
    for i,row in enumerate(fit['rows'],1):
        r=row['replay']
        ensure(r['key']==fit['actor'] and not row['original']['accepted'] and r['accepted'] and
               len(r['checks'])>=20 and all(r['checks'].values()) and r['elapsed_s']>0 and
               (PROOF/'Rigs'/f'Sunspot.{i}.jpg').is_file(),'Incomplete rig replay')
    ensure(len(set(r['source_sha256'] for r in fit['rows']))==2,'Repeated mesh')
    out['biscuit']['replay']=dict(kind='feet',duration=[r['replay']['elapsed_s'] for r in fit['rows']],
                                   checks=len(r['checks']),url='Rigs/Sunspot.json')

def receipts(tag,signature):
    # A performer can ship a new rig after the timed production run.
    # Match stopwatch evidence by the full bundle digest, never by label.
    ensure(re.fullmatch('[a-z]+[0-9]*',tag) and re.fullmatch('[0-9a-f]{64}',signature),'Bad timing reference')
    old=PROOF/'Timing/Receipts'/tag/signature
    folder=old if old.is_dir() else PROOF/'Live'/tag
    ensure(read(folder/'bundle.json')['sha256']==signature,'Missing historical source '+tag)
    return folder


def preserve(tag):
    import shutil
    ensure(re.fullmatch('[a-z]+[0-9]*',tag),'Bad timing label')
    job=read(REPORTS/(tag+'.json'))
    record=job['record']
    root=receipts(tag,record['bundle'])
    ensure(validate(root,record)==job['summary'],'Invalid timed run')
    if root.parent.name=='Live':
        folder=PROOF/'Timing/Receipts'/tag/record['bundle']
        pending=folder.with_suffix('.partial')
        pending.mkdir(parents=True,exist_ok=True)
        for item in ('binding','bundle','sources','decision','mallet','timeline'):
            shutil.copyfile(root/(item+'.json'),pending/(item+'.json'))
        ensure(validate(pending,record)==job['summary'],'Invalid timing copy')
        pending.rename(folder)
    return receipts(tag,record['bundle'])


def payload():
    out={}
    for path in sorted(REPORTS.glob('*.json')):
        data=read(path)
        summary=validate(receipts(path.stem,data['record']['bundle']),data['record'])
        ensure(data['summary']==summary,'Stored accounting differs from the event log')
        out[path.stem]=summary
    for tag,details in out.items():
        audits=[]
        for f in sorted((PROOF/'Timing/GPU'/tag).glob('*.json')):
            r=read(f)
            folder=receipts(tag,r['bundle'])
            ids=read(folder/'bundle.json')
            ensure(r['bundle']==ids['sha256'] and r['key']==ids['id'],'GPU replay source')
            ensure(r['takes']==len(r['rows'])==37 and not r['reused'] and
                   sum(x['tracks'] for x in r['rows'])==51,'GPU replay counts')
            ensure(len(r['lanes'])==r['streams'] and sorted(t for g in r['lanes'] for t in g)==sorted(
                   x['take'] for x in r['rows']),'GPU lanes')
            for k,n in [('observations',37),('poses',37),('animation',51)]:
                ensure(r['tests'][k]['exact'] and r['tests'][k]['count']==n,'Unverified '+k)
            hammer=read(folder/'mallet.json')['selected']
            ensure(r['tests']['swing']['exact'] and r['tests']['swing']['performance']==hammer['performance'],
                   'Unmatched double swing')
            audits.append(dict(time=r['elapsed'],workers=r['workers'],readers=r['streams'],
                               overlay=r['overlay'],tool=r['tests']['swing']['seconds'],report=f.name))
        details['benchmarks']=audits
    replay_details(out)
    return out


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--collect',nargs='+')
    p.add_argument('--preserve',nargs='+')
    p.add_argument('--host',default='sabin')
    args=p.parse_args()
    if args.preserve:
        for tag in args.preserve:print(preserve(tag))
    if args.collect:collect(args.collect,args.host)
    for slug,r in payload().items():
        print(slug,r['total'],r['concurrent'],'done during camera',r['lead'],'seconds before wrap')
        print(r['stages'],r['sculpts'],r['lessons'])
