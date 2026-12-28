"""Measure an explicit list of completed, in-house TRELLIS.2 tests on Sabin.

Run from the game repository with --collect. All requests and media stay
on the workstation. Only aggregate timings, shot labels and scores return.
"""
import argparse
from pathlib import Path
import hashlib
import json
import re
import subprocess
import sys


def read(f):
    return json.loads(f.read_bytes())


def clock(job):
    key=job.name
    events=read(job/'timeline.json')
    last=events[-1]
    if last['stage']!='ready' or last['generator']!='TRELLIS.2':
        raise ValueError('Require a completed local test')
    log=(job/'film.log').read_bytes()
    fmt=rb'^Finished runs/((?:eyes_)?'+key.encode()+rb')/films/(\w+)\.mp4 .* in ([0-9.]+) s\. Peak ([0-9.]+) GiB'
    takes=[dict(shot=k.decode(),face=role.startswith(b'eyes_'),seconds=float(t),peakGiB=float(m))
           for role,k,t,m in re.findall(fmt,log,re.M)]
    first=last['films']
    if len(takes)<first or sum(not t['face'] for t in takes[:first])!=36:
        raise ValueError('Incomplete camera log '+job.name)
    if len({(t['face'],t['shot']) for t in takes})!=len(takes):
        raise ValueError('Repeated take in camera log')
    origin=events[0]['at']
    def moment(stage,prefix=''):
        return next(e['at'] for e in events if e['stage']==stage and e['message'].startswith(prefix))
    t0=moment('concept')
    t1=moment('mesh')
    t2=moment('samples')
    t3=moment('reader')
    t4=moment('video')
    t5=moment('track')
    t6=moment('finish')
    t7=moment('export')
    end=last['at']
    def after(path):return round(path.stat().st_mtime-origin,3)
    plan=[]
    attempts=[]
    for i,e in enumerate(events):
        if e['stage']!='mesh':continue
        sculpt=read(job/f'build-{len(plan)}.json')
        profile=job.parents[2]/'sabin-assets'/sculpt['id']/'result'/'Bake'/(key+'.json')
        duration=events[i+1]['at']-e['at']
        jobs=profile.parents[2]
        bake=re.findall(rb'^Baked [a-z0-9]+ ([0-9.]+) seconds', (jobs/'job.log').read_bytes(),re.M)
        attempts.append(i)
        plan.append(dict(seconds=round(duration,2),inferenceAndBake=read(profile)['seconds'] if profile.exists() else None,
                         lighting=float(bake[-1]) if bake else None))
    for k,i in enumerate(attempts):
        until=events[attempts[k+1]]['at'] if k+1<len(attempts) else t2
        plan[k]['fit']=round(until-events[i+1]['at'],3)
    choices=read(job/'choices.json')['order']
    concept=sorted((job/'Plates').glob('[1-5].json'))
    plates=[after(p) for p in concept]
    start=after(job/'spec.json')
    details=[round(b-a,3) for a,b in zip([start]+plates,plates)]
    train=read(job/'tracking.json')
    meta=job/'Readers'/(train['family']+'.json')
    scores=read(meta) if meta.exists() else None
    if scores:
        scores=dict(baseline=scores['initial_p95'],means=scores['baseline'],
                    p95=[x['p95'] for x in scores['after']],held=scores['validation'])
    initial=moment('track','Fitting motion')
    review=moment('track','Comparing')
    a=job/'runs'/key
    original=read(a/'decision.json')
    if type(original)==list:retry=[x['action'] for x in original if x['changed']]
    else:retry=[]
    def dist(ps):return [round(b-a,3) for a,b in zip(ps,ps[1:])]
    d=dist([origin,t0,t1,t2,t4,t5,t6,end])
    if min(d)<0 or min(details)<0 or abs(sum(d)-(end-origin))>.01:
        raise ValueError('Unexpected timeline')
    return dict(name=last['title'],rig=last['rig'],revision=last['revision'],total=round(end-origin,3),
         waiting=d[0],design=d[1],build=d[2],teach=d[3],capture=d[4],solve=d[5],finish=d[6],
         stages=dict(samples=round(t3-t2,3),training=round(t4-t3,3),export=round(end-t7,3),
                     solve=round(review-initial,3),retryStart=round(review-origin,3),
                     edit=round(moment("finish","Reviewing")-moment("finish","Balancing"),3)),
         preflight=round(start+origin-t0,2),plates=details,drawings=len(choices),
         attempts=plan,chosen=read(job/'binding.json')['attempt'],tracking=train['family'],
         training='adapt' if train['initial'] else 'fresh',scores=scores,first=first,takes=takes,
         replaced=retry,overhead=round(t5-t4-sum(x['seconds'] for x in takes[:first]),2),
         filmLog=hashlib.sha256(log).hexdigest(),bundle=last['result'])


def collect(proof,host):
    queue={}
    for f in sorted((proof/'Validation/Live').glob('*/timeline.json')):
        last=read(f)[-1]
        # Fixed baseline from the sequential renderer. Streaming jobs have
        # overlapping intervals and must not enter the serial breakdown.
        if last['revision'] not in (28,33) or last['stage']!='ready':continue
        queue[f.parent.name]=read(f.parent/'binding.json')['id']
    # Only allow the immutable IDs in reviewed test receipts.
    command=[ 'ssh','-o','BatchMode=yes',host,'python3','-B','-']
    worker=Path(__file__).read_text().split('# LOCAL'+' ENTRY')[0]
    worker+='\nprint(json.dumps(sample('+repr(queue)+')))\n'
    payload=json.loads(subprocess.check_output(command,input=worker.encode()))
    for key,v in payload.items():
        if v['bundle']!=read(proof/'Validation/Live'/key/'timeline.json')[-1]['result']:
            raise ValueError('A different job completed on the remote')
    return payload


def sample(allowed):
    jobs=Path.home()/'demoBuild/prompts-night/jobs'
    out={}
    for tag,key in allowed.items():
        if not re.fullmatch(r'p[0-9a-f]{32}',key):raise ValueError('Unknown job ID')
        out[tag]=clock(jobs/key)
    return out


# LOCAL ENTRY
if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('--collect',action='store_true')
    ap.add_argument('--host',default='sabin')
    args=ap.parse_args()
    proof=Path(__file__).resolve().parents[2]/'Proof'
    path=proof/'Validation/Timing/bench.json'
    if args.collect:
        payload=collect(proof,args.host)
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_text(json.dumps(payload,indent=2)+'\n')
    for key,entry in read(path).items():
        print(key,*[round(entry[a]) for a in ['total','waiting','design','build','teach','capture','solve','finish']],
              len(entry['takes']),entry['training'],round(entry['scores']['baseline'],1) if entry['scores'] else '-')
