"""Measure tracker sensitivity across a matched collection of Sabin replays.

Each comparison fixes the rig, training seed, source views and edit rate.
Only the tracker changes within a pair. Compare the older edits with each
other and the newer ones with each other. No phase search or dropping frames.
"""
import argparse
import json
from pathlib import Path
import numpy as np
from reader_clips import read,sha,stats,compare,compare_tracks,QA,REPORT

BASE=QA/'Fit'
CLOCKS=['clock88ref','clock91full','clock90mid','clock89low','clock86f4','clock87late']
PARTIAL=['clock83','clock83nh']
SLOW=['clock84f8','clock85g']
TABLE=[(name,'cut1','bead','refit67','refit67b'if name==CLOCKS[0] else 'refit67c')for name in CLOCKS]
TABLE.extend([('berryread60','cut2','berry','refit67six','refit67six'),
              ('tenread60','cut1','berryten','refit67eight','refit67eight')])


def load(root,name):
    folder=BASE/root
    path=folder/name/'comparison.json'
    assert sha(path)==read(folder/'manifest.json')[name]
    d=read(path)
    assert d['label']==name and len(d['actions'])==37
    assert sum(r['tracks']for r in d['actions'])==51 and d['before']['films']==d['after']['films']
    assert len({t['film']for t in d['actions']})==37
    tracks=read(path.parent/'tracking.json')
    assert tracks['model']==d['reader'] and tracks['initial']==d['initial'] and tracks['actor']==d['actor']
    if 'bundle' in d:
        key=d['actor']
        assert sha(path.parent/'Export'/(key+'.pns'))==d['bundle']
        assert d['hammer']['film']in [r['film']for r in d['actions']]
        assert len(d['hammer']['strikes'])==2
    return path.parent,d


def matched(name,cut,cache,ref,trial):
    before=compare(name,cut,cache)
    left,x=load(ref,'teacher')
    right,y=load(trial,name)
    assert x['release'].startswith('forge-') and x['release'].endswith('-trellis03')
    for field in ('release','actor','source','initial','geometry','study'):
        assert x[field]==y[field],(name,field)
    first=before['comparison']
    assert first['key']==x['actor'] and first['before']['bundle']==x['source']
    for bank,previous in [(x,first['before']),(y,first['after'])]:
        for field in ('reader','films','tracks'):
            assert bank['before'][field]==previous[field],(name,field)
    assert x['reader']!=y['reader'] and x['initial']==before['design']['initial']
    for data in (x,y):
        assert {a['film']for a in data['actions']}==set(x['before']['films'].values())|{before['source']['hammer']['film']}
    label=dict(key=x['actor'],before=x['after'],after=y['after'])
    after=compare_tracks(left,right,label)
    if name in CLOCKS:
        clock=read(BASE/'training'/name/'clock.json')
        assert clock['output']==y['reader']and clock['fit']['goal_met']
        assert clock['actor']==x['actor']and clock['initial']==x['initial']
    rows={}
    for old,new in zip(before['clips'],after['clips'],strict=True):
        action=new['action']
        assert old['action']==action and old['clip']==new['clip']and old['frames']==new['frames']
        rows[action]=dict(previous=old,revised=new)
    return dict(actor=x['actor'],study=x['study'],release=x['release'],rig=x['geometry'],
                initial=x['initial'],reference=x['reader'],alternate=y['reader'],
                comparison=name,skins=[first['before']['bundle'],first['after']['bundle'],x.get('bundle'),y.get('bundle')],
                revision_receipts=[sha(t/'comparison.json')for t in (left,right)],
                fit_and_cut_seconds=[x['seconds'],y['seconds']],frames=sum(d['revised']['frames']for d in rows.values()),
                previous=before['summary'],revised=after['summary'],clips=rows)


def train_summary():
    data={}
    original=read(BASE/'training/original.json')
    for name in CLOCKS+SLOW+PARTIAL:
        path=BASE/'training'/name/'clock.json'
        record=read(path)
        inp=record['config']
        assert inp['label']==name and inp['source']=='pearleye64' and record['seed']==original['seed']
        updates=[k for k in record['passes']if k['stage']=='update']
        assert all(k['batches']==117 for k in updates)
        item=dict(receipt=sha(path),recipe=inp,device=record['device'],initial=record['initial'],
                  turns=len(updates),elapsed=record['duration'],
                  pass_seconds=[k['seconds']for k in updates],
                  gpu_seconds=round(sum(k['gpu_work']for k in updates),3),
                  waiting_seconds=round(sum(k['exposed_input']for k in updates),3))
        if name not in PARTIAL:
            f=record['fit']
            assert f['validation']==original['validation'] and f['count']==original['count']
            assert f['goal_met']==(name in CLOCKS)
            outcome=f['after'][f['selected']]
            item.update(accepted=f['goal_met'],held_out=f['validation'],views=f['count'],
                        measured=outcome['means'],p95=outcome['p95'],model=record['output'])
        else:assert record['truncated'] and len(updates)==2
        data[name]=item
    assert len({k['initial'] for k in data.values()})==1
    return data


def main(publish=False):
    studies={}
    for trial in TABLE:
        d=matched(*trial)
        name=trial[0]
        studies[name]=d
        def show(k):
            g=d[k]['grips_cm']
            return '/'.join(str(round(g[j],2))for j in ['p95','p99','peak'])
        worst=sorted(d['clips'].items(),key=lambda t:-t[1]['revised']['grips_cm']['peak'])
        print(name,d['frames'],show('previous'),'to',show('revised'),'top',
              *[f"{k} {a['revised']['grips_cm']['peak']:.2f}" for k,a in worst[:4]],flush=True)
    runs=train_summary()
    assert len({d['release']for d in studies.values()})==1
    record=dict(runs=runs,studies=studies,
                scope='Three sculpts, eight comparisons. All 51 clips per reader and both claw sockets on every frame. '
                      'Different readers may select different strides from the same take. Weapon tracks use a subset of clips. '
                      'Two hammer strikes use a separate channel and are outside these measurements.',
                distances='Centimetres between tracked grips at the same fraction of clip time, relative to the root.',
                caveat='Variation across training runs measures repeatability. Both versions can miss the same landmark. '
                       'Training times include initial validation and saving the local result, excluding model imports. '
                       'Fit and cut replay times exclude tracking, footage generation, later checks, bundling and transfer.')
    if publish:
        REPORT.mkdir(parents=True,exist_ok=True)
        (REPORT/'Replay.json').write_text(json.dumps(record,indent=2,allow_nan=False)+'\n')


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--publish',action='store_true')
    main(**vars(ap.parse_args()))
