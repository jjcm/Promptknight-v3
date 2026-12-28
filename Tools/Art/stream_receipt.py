"""Archive a timed streaming run and cross-check immutable shot and game receipts."""
from pathlib import Path
import argparse
import collections
import hashlib
import json
import math
import re
import statistics

ROOT=Path(__file__).resolve().parents[2]
DATA=ROOT/'Proof/Validation/Timing'


def read(path):
    return json.loads(path.read_bytes())


def clock(events,client=None):
    start=events[0]['at']
    def first(stage):
        return round(next(e['at'] for e in events if e['stage']==stage)-start,3)
    timeline=dict(request=0.,concept=first('concept'),mesh=first('mesh'),calibrate=first('samples'),
                  train=first('reader'),video=first('video'),review=first('track'),
                  finish=first('finish'),export=first('export'),ready=first('ready'))
    if client is not None:timeline['client']=client
    return timeline


def archive(tag,source):
    if not re.fullmatch('[a-z]+[0-9]*',tag):raise ValueError('Invalid test name')
    src=Path(source)
    events=read(src/'timeline.json')
    meta=read(src/'binding.json')
    key=meta['id']
    if not re.fullmatch(r'p[0-9a-f]{32}',key):raise ValueError('Invalid character receipt')
    local=ROOT/'Saved/ForgeRequests'/key
    data=read(src/'stream.json')
    end=events[-1]
    manifest=read(src/(key+'.json'))
    if end['result']!=manifest['sha256'] or end['result']!=hashlib.sha256((local/'result.pns').read_bytes()).hexdigest():
        raise ValueError('Wrong client or missing delivery')
    timeline=clock(events,round((local/'status.json').stat().st_mtime-(local/'request.json').stat().st_mtime,3))
    name=read(src/(key+'.sources.json'))['films']['idle']['model']
    lesson=read(src/(name+'.json'))
    log=(src/'film.log').read_text(errors='replace')
    times={n:float(t) for n,t in re.findall(r'^Finished runs/(?:eyes_)?'+key+r'/films/(\w+)\.mp4 .* in ([0-9.]+) s',log,re.M)}
    for row in data['rows']:row['render']=times[row['take']]
    data.update(timing=timeline,lastBody=round(data['start']+max(r['complete'] for r in data['rows']),3),
                face={k:times[k] for k in ('blink','glance','watch') if k in times},
                eyeEvents=read(src/(key+'.performance.json'))['events'],
                initialPx=lesson['initial_p95'],finalPx=lesson['after'][-1]['p95'],
                recutSeconds=read(src/'polish.json')['elapsed'],bundle=end['result'])
    root=DATA/'Captures'/tag
    files={root/'timeline.json':events,root/'decision.json':read(src/(key+'.decision.json')),
           root/'bundle.json':manifest,root/'sources.json':read(src/(key+'.sources.json')),
           DATA/'Streams'/(tag+'.json'):data}
    verify(data,events,files[root/'decision.json'],manifest,files[root/'sources.json'])
    for path,obj in files.items():
        if path.exists() and read(path)!=obj:raise ValueError(f'Conflicting receipt {path}')
    for path,obj in files.items():
        if not path.exists():
            path.parent.mkdir(parents=True,exist_ok=True)
            path.write_text(json.dumps(obj,indent=2)+'\n')
    return data


def verify(data,events,decision,bundle,sources):
    rows=data['rows']
    end=events[-1]
    def check(test,message):
        if not test:raise ValueError(message)
    check(end['stage']=='ready' and end['generator']=='TRELLIS.2' and end['tracked']==36 and
          (end['title'],end['revision'],end['rig'])==(data['skin'],data['revision'],data['rig']),
          'Identity mismatch')
    check(end['result']==data['bundle']==bundle['sha256']==sources['bundle_sha256'] and
          len(bundle['tracks'])==sources['tracks']==51 and not bundle['fallback'],'Incomplete bundle')
    original={v['action']:v['original'] for v in decision}
    counts=collections.Counter(v['take'] for v in bundle['tracks'].values())
    check(len(decision)==len(original)==len(rows)==len(set(x['film'] for x in rows))==36 and
          counts=={x['take']:x['tracks'] for x in rows},'Missing or repeated films')
    selected={v['action']:v['selected'] for v in decision}
    for row in rows:
        take=row['take']
        src=sources['films'][take]
        check((row['film'],data['reader'])==(original[take]['film'],original[take]['reader']),
              'Observation from another film or reader')
        check(src['reader']==data['reader'] and src['film']==selected[take]['film'],'Wrong selected take')
        check(0<row['delivery']<row['observed']<row['complete']<=data['elapsed'] and
              all(math.isfinite(row[k]) and row[k]>0 for k in ('render','read','fit','cut')) and
              abs(row['delivery']+row['latency']-row['complete'])<.002 and
              abs(row['delivery']+row['read']-row['observed'])<.002 and
              row['latency']-row['read']-row['fit']-row['cut']>-.003,'Inconsistent camera or solve time')
    pairs=list(zip(rows,rows[1:]))
    check(all(a['delivery']<b['delivery'] for a,b in pairs) and
          data['beforeNext']==sum(a['complete']<b['delivery'] for a,b in pairs),'Wrong delivery order')
    check(abs(data['lastBody']-data['start']-max(r['complete'] for r in rows))<.002 and
          max(r['latency'] for r in rows)==data['maximum'] and
          abs(statistics.median(r['latency'] for r in rows)-data['median'])<.001,'Tracking time mismatch')
    timeline=data['timing']
    check(timeline==clock(events,timeline['client']) and timeline['client']>=timeline['ready'] and
          timeline['video']-.2<=data['start'] and data['lastBody']<=timeline['finish'],'Stage time mismatch')
    for name in ('Read','Fit','Cut'):
        check(abs(sum(row[name.lower()] for row in rows)-data['sum'+name])<.002,'Work time mismatch')



def bursts(tag,stream):
    result=[]
    for path in sorted((DATA/'Bursts'/tag).glob('*.json')):
        sample=read(path)
        rows=sample['rows']
        if (sample['bundle'],sample['reader'])!=(stream['bundle'],stream['reader']):
            raise ValueError('Replay belongs to another actor')
        if len(rows)!=36 or {r['take']:r['film'] for r in rows}!={r['take']:r['film'] for r in stream['rows']}:
            raise ValueError('Wrong burst footage')
        for key,n in (('clips',51),('poses',36)):
            group=sample[key]
            if not group['exact'] or group['count']!=n or group['values']<=0:
                raise ValueError('Burst changed exported motion')
        if not all(0<=r['delivery']<=r['started']<=r['complete']<=sample['elapsed'] for r in rows):
            raise ValueError('Impossible job overlap')
        if path.stem!=str(sample['workers'])+'-'+str(sample['readers']):
            raise ValueError('Worker pool differs from its recorded size')
        result.append(dict(workers=sample['workers'],readers=sample['readers'],
                           elapsed=sample['elapsed'],last=max(r['delivery'] for r in rows),
                           tail=round(sample['elapsed']-max(r['delivery'] for r in rows),3)))
    return sorted(result,key=lambda x:(x['workers'],x['readers']))


def load(path):
    root=DATA/'Captures'/path.stem
    d=read(path)
    verify(d,*(read(root/(k+'.json')) for k in ['timeline','decision','bundle','sources']))
    return d


if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('name')
    ap.add_argument('--archive',type=Path)
    args=ap.parse_args()
    if args.archive:archive(args.name,args.archive)
    item=load(DATA/'Streams'/(args.name+'.json'))
    print(item['skin'],item['median'],item['maximum'],item['lastBody'])
