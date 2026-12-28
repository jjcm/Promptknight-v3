"""Assemble the self-contained production timing viewer from verified reports."""
from pathlib import Path
import json
import re
import shutil
import stream_receipt
import shot_clock
import travel_clock
import camera_report
import first_fit
import reader_screen

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[1]
PROOF=ROOT/'Proof'
LIVE=PROOF/'Validation/Live'
DATA=PROOF/'Validation/Timing'


def read(f):return json.loads(f.read_bytes())


def spike():
    report=read(DATA/'SpikeCap/Motion.json')
    runtime=read(DATA/'SpikeCap/Runtime.json')
    takes={key:row['clock'] for key,row in report['takes'].items()}
    assert len(takes)==report['count']==42
    for name,value in report['latestSeconds'].items():
        assert abs(max(t[name] for t in takes.values())-value)<.001
    assert all(t['submit']<=t['ack']<=t['done']<=t['downloaded'] for t in takes.values())
    assert abs(report['activeSeconds']-report['latestSeconds']['downloaded']-sum(report['postSeconds'].values()))<.01
    assert report['selected']['original']['retakes']==1 and report['selected']['trial']['retakes']==0
    pieces=[dict(title=t['title'],start=t['start']) for t in runtime['sequence']]
    return dict(takes=takes,pieces=pieces,fps=runtime['fps'],
                **{key:report[key] for key in ('latestSeconds','postSeconds','activeSeconds','nominalUSD','selected')})


def payload():
    jobs=read(DATA/'bench.json')
    measured={}
    portraits=set()
    for name,job in jobs.items():
        if not re.fullmatch('[a-z]+[0-9]*',name):raise ValueError(name)
        total=sum(job[t] for t in ['waiting','design','build','teach','capture','solve','finish'])
        if abs(total-job['total'])>.015:raise ValueError('Stage times do not account for the run')
        # Later dress rehearsals may replace the public bundle. Keep the
        # original ready-state receipt with this historical measurement.
        original=read(LIVE/name/'binding.json')['id']
        record=DATA/'Manifests'/(name+'.json')
        if not record.exists():
            record.parent.mkdir(parents=True,exist_ok=True)
            shutil.copyfile(ROOT/'Saved/QA/Live'/name/(original+'.json'),record)
        manifest=read(record)
        if (manifest['sha256']!=job['bundle'] or manifest['fallback'] or len(manifest['tracks'])!=51):
            raise ValueError('Unverified export '+name)
        if sum(not t['face'] for t in job['takes'][:job['first']])!=36:raise ValueError('Missing films')
        if abs(job['capture']-job['overhead']-sum(t['seconds'] for t in job['takes'][:job['first']]))>.015:
            raise ValueError('Camera time mismatch')
        portraits.add(name)
    for path in sorted((DATA/'Replays').glob('*.json')):
        who=path.stem
        report=read(path)
        for k,n in [('marks',36),('poses',36),('animations',51)]:
            test=report['files'][k]
            if test['exact'] is not True or test['count']!=n:raise ValueError('Inexact reproduction '+who)
        if not report.get('polish') or not report.get('serialPolish'):
            raise ValueError('Missing editor measurements '+who)
        record=DATA/'Sources'/(who+'.json')
        if not record.exists():
            original=read(LIVE/who/'binding.json')['id']
            record.parent.mkdir(parents=True,exist_ok=True)
            shutil.copyfile(ROOT/'Saved/QA/Live'/who/(original+'.selected.json'),record)
        source=read(record)
        expected={r['action']:r['film'] for r in source}
        if len(expected)!=36 or expected!={r['take']:r['film'] for r in report['shots']}:
            raise ValueError('Different footage '+who)
        if {r['reader'] for r in source}!={report['reader']}:raise ValueError('Different reader')
        measured[who]={k:v for k,v in report.items() if k not in {'shots','reader','files'}}
        portraits.add(who)
    if len(measured)<9 or len({r['form'] for r in measured.values()})<7:
        raise ValueError('Missing comparison runs')
    for key in sorted(portraits):
        out=LIVE/key/'portrait.png'
        if not out.exists():
            original=read(LIVE/key/'binding.json')['id']
            shutil.copyfile(ROOT/'Saved/QA/Live'/key/(original+'.png'),out)
    streams={}
    for path in sorted((DATA/'Streams').glob('*.json')):
        if not re.fullmatch('[a-z]+[0-9]*',path.stem):raise ValueError('Invalid test name')
        item=stream_receipt.load(path)
        item['bursts']=stream_receipt.bursts(path.stem,item)
        streams[path.stem]=item
    if 'cider' not in streams:raise ValueError('Missing concurrent test')
    # These use identical source footage, before and after adapting the
    # reader. Keep them separate from the launch-to-export stopwatches.
    teachers={}
    for key in ('delta','atlas','cider','moss'):
        data=read(DATA/'Readers'/(key+'.json'))
        before,after,check,batch=map(data.get,('training','short','evaluation','batch'))
        if not (check['before']==before['checkpoint'] and check['after']==after['checkpoint']==batch['reader']
                and check['takes']==batch['takes']==36 and check['clips']==51
                and check['seconds']==batch['elapsed'] and before['family']==after['family']==check['family']):
            raise ValueError('Mismatched reader replay '+key)
        score=after['after'][after['selected']]
        teachers[key]=dict(family=after['family'],passes=after['passes'],old=before['after'][-1]['elapsed'],
                           short=after['after'][-1]['elapsed'],seconds=data['process'],p95=score['p95'],
                           delta=check['body_relative_cm']['p95'],solve=check['seconds'],
                           auto=after['goal_met'] and after['family'] in ('coils','people'))
    return dict(spike=spike(),course=travel_clock.payload(),runs=jobs,reruns=measured,streams=streams,teachers=teachers,field=shot_clock.payload(),pilots=camera_report.payload(),fits=first_fit.payload(),grips=reader_screen.payload())


if __name__=='__main__':
    data=payload()
    template=(HERE/'pipeline.html').read_text()
    for marker,code in [('__LOGS__',json.dumps(data,separators=(',',':')).replace('<','\\u003c')),
                        ('__MODEL__',(HERE/'pipeline.js').read_text()),
                        ('__SPIKE__',(HERE/'spike_clock.js').read_text()),
                        ('__COURSE__',(HERE/'travel_clock.js').read_text()),
                        ('__READER__',(HERE/'reader_screen.js').read_text())]:
        if template.count(marker)!=1:raise ValueError(marker)
        template=template.replace(marker,code)
    dest=PROOF/'Production.html'
    dest.write_text(template)
    print(dest,len(data['runs']),'production logs',len(data['reruns']),'comparisons',len(data['streams']),'streaming tests')
