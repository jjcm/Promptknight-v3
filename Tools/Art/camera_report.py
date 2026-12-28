"""Verify and publish timing-only receipts for isolated H3 camera repeat runs."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[2]
BASE = ROOT/'Proof/Validation'
LOGS = BASE/'Timing'
RESULT = LOGS/'Pilots'


def read(path):
    return json.loads(path.read_bytes())


def check(value, message):
    if not value:
        raise ValueError(message)


def clean(source, label):
    check(re.fullmatch('[a-z]+',label), 'Invalid receipt name')
    data=read(source)
    job=data['actor']
    check(read(BASE/'Live'/label/'binding.json')['id']==job, 'Wrong source job')
    field=read(LOGS/'Field'/(label+'.json'))['summary']
    timing=data['timings']
    check(timing['stations']==1 and len(timing['startup'])==1 and not timing['errors'] and not timing['reused'],
          'Expect one real camera with no reused takes')
    startup=timing['startup'][0]
    check(data['fallback'] or not timing.get('stopped'), 'Support failed during the run')
    check(timing['recipe']['engine']=='H3-Pruned' and timing['recipe']['steps']==4 and timing['recipe']['rate']==24,
          'Unexpected film protocol')
    check(0<startup['model_s']<=startup['ready_s']<=startup['at']<=data['elapsed']+.1, 'Bad startup timeline')
    body={r['take']:r for r in data['solver']['rows']}
    checked={r['cue']:r for r in data['checks']}
    takes=timing['shots']
    check(len(checked)==len(takes)==5 and len(body)==4 and data['solver']['reused']==[], 'Invalid pilot size')
    last=startup['at']
    rows=[]
    for i,shot in enumerate(takes):
        name=Path(shot['path']).stem
        check(re.fullmatch('[a-z0-9_]+', name), 'Invalid take name')
        test=checked[name]
        role=job if name in body else 'eyes_'+job
        check(shot['path']==f'runs/{role}/cues/{name}.json' and shot['pid']==startup['pid']
              and shot['worker']==startup['worker'] and shot['sequence']==i, 'Different camera on retry')
        check(test['equal_movie'] is True and shot['bytes']>8192 and shot['sent']>1024, 'Movie changed')
        span=shot['return_s']+shot['publish_s']
        check(0<shot['seconds']<=shot['return_s']+.0002 and last+span<=shot['at']+.001
              and shot['at']<=data['elapsed']+.1, 'Shot timeline changed')
        last=shot['at']
        row=dict(take=name,video_sha256=shot['sha256'],cue_digest=shot['key'],video_bytes=shot['bytes'],
                 plate_bytes=shot['sent'],frame_count=124,ready_s=shot['at'],render_s=shot['seconds'],
                 local_io_s=round(shot['return_s']-shot['seconds'],4),publish_s=shot['publish_s'],
                 vram_mib=shot['peak_mib'],identical_movie=True)
        if name in body:
            r=body[name]
            check(test['frames']==124 and test['det']['equal'] is True and test['fit']['equal'] is True
                  and test['position_delta_max']==0 and r['film']==shot['sha256'], 'Motion differs from reference')
            row.update(landmark_values=test['det']['samples'],fit_values=test['fit']['samples'],
                       identical_motion=True,fit_s=r['fit'],edit_s=r['cut'],tracks=r['tracks'])
        rows.append(row)
    return dict(label=label,name=field['title'],rig=field['rig'],source_revision=field['revision'],
                device='RTX PRO 6000 Blackwell',recipe=timing['recipe'],model_s=startup['model_s'],
                ready_s=startup['at'],elapsed_s=data['elapsed'],overlap=data['overlap'],
                recovery=data['fallback'],local_copy=True,renderer_count=1,reader_count=data['solver']['streams'],
                reader_sha256=data['solver']['reader'],workers=data['solver']['workers'],
                clock='From the GPU reservation to the end of the measured five-take trial. Earlier fitting, training and final game export excluded.',
                reader_note=('Tracking resumed from saved movies after a Linux rebuild.' if data['fallback'] else
                             'Reader ran alongside H3.' if data['overlap'] else 'Reader ran after H3.'),
                source_sha256=hashlib.sha256(source.read_bytes()).hexdigest(),takes=rows)


def payload():
    trials=[]
    for path in sorted(RESULT.glob('*.json')):
        d=read(path)
        check(path.stem==d['label'] and d['renderer_count']==1 and len(d['takes'])==5,'Invalid camera pilot')
        check(all(r.get('identical_movie') and (r.get('fit_values') is None or r.get('identical_motion'))
                  for r in d['takes']),'Different footage')
        check(sum('fit_values' in r for r in d['takes'])==4,'Missing solver')
        check(all(math.isfinite(r['ready_s']) and 0<r['ready_s']<=d['elapsed_s']+.1 for r in d['takes']),
              'Unmeasured delivery')
        trials.append(d)
    return sorted(trials,key=lambda q:(q['recovery'],q['label']))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('report',type=Path)
    parser.add_argument('label')
    args=parser.parse_args()
    trial=clean(args.report,args.label)
    RESULT.mkdir(exist_ok=True,parents=True)
    dst=RESULT/(args.label+'.json')
    dst.write_text(json.dumps(trial,indent=2,allow_nan=False)+'\n')
    print(dst,trial['name'],'loaded',trial['model_s'],'total',trial['elapsed_s'])
