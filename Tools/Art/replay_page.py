"""Assemble the self-contained comparison player from checked camera and training reports."""
import json
from pathlib import Path
import numpy as np
from reader_retime import CLOCKS, SLOW, PARTIAL, BASE
from reader_clips import ROOT,REPORT,sha,read
from replay_screen import CASES,VIEWS,check_reel

HERE=Path(__file__).resolve().parent
PROOF=ROOT/'Proof'
TESTS=['Same schedule','Learning rate ×1.5','26-patch warmup','22-patch warmup','Freeze 4 blocks','Freeze 8 after pass 3',
       'Freeze 8 blocks','Freeze 8, higher rate','Standard layout','Channels last']


def payload():
    r=read(REPORT/'Replay.json')
    initial=read(BASE/'training/original.json')
    assert initial['goal_met']
    rows=[]
    for key,label in zip(CLOCKS+SLOW+PARTIAL,TESTS,strict=True):
        entry=r['runs'][key]
        assert (key in CLOCKS)==bool(entry.get('accepted'))
        compare=r['studies'].get(key,{})
        def peak(mode):
            return compare[mode]['grips_cm']['peak']if compare else None
        rows.append(dict(title=label,seconds=entry['elapsed'],passes=entry['turns'],
                         state='Pass' if key in CLOCKS else 'Stopped at 2' if key in PARTIAL else 'Miss',
                         held=entry.get('p95'),previous=peak('previous'),revised=peak('revised')))
    reels=[]
    for cast,(name,feet,actions)in CASES.items():
        movie=read(REPORT/f'Repeat{cast}.json')
        stats=r['studies'][name]
        assert movie['cast']==cast and movie['feet']==feet and movie['reader']==name
        assert movie['actor']==stats['actor']
        assert [c['skin']for c in movie['checks']]==stats['skins']
        file=PROOF/movie['file']
        assert movie['sha']==sha(file)
        assert check_reel(file,movie['frames'])==(1920,1080)
        count=0
        for scene,key in zip(movie['shots'],actions,strict=True):
            assert scene['id']==key and scene['title']==VIEWS[key][0] and scene['frame']==count
            n=scene['frames']
            t=np.array(scene['track'])
            assert t.shape==(2,n,2)and np.isfinite(t).all()and np.all(t>=0)
            assert t.max(axis=(1,2)).tolist()==scene['peaks']
            assert t.max(axis=-1).argmax(axis=1).tolist()==scene['crest']
            for j,mode in enumerate(('previous','revised')):
                row=stats['clips'][key][mode]
                assert row['frames']==n
                assert abs(scene['peaks'][j]-row['grips_cm']['peak'])<.15,(cast,key,j,scene['peaks'][j],row['grips_cm']['peak'])
            count+=n
        assert count==movie['frames']
        if cast==5:
            times=[initial['after'][-1]['elapsed'],r['runs'][name]['elapsed']]
            assert initial['count']==r['runs'][name]['views'] and initial['validation']==r['runs'][name]['held_out']
            note='Both trackers followed the same training schedule. The last pass depends on the validation score.'
        else:
            plan=read(REPORT/(name+'.json'))['design']
            times=[plan[k]['elapsed']for k in ('reference','trial')]
            note='The second tracker used a shorter training schedule. The release still uses the standard schedule for crabs.'
        info={k:movie[k]for k in ('cast','feet','reader','shots','file','frames')}
        info.update(times=times,note=note,grips=[stats[s]['grips_cm'] for s in ('previous','revised')])
        reels.append(info)
    assert len(r['studies'])==8 and all(len(d['clips'])==51 and d['frames']==4953 for d in r['studies'].values())
    runtime=read(REPORT/'Runtime.json')
    assert runtime['hz']==[24,30,45,60,90,120]
    assert runtime['summary']['after']['flags']==0
    for reel in reels:
        group=runtime['reels'][str(reel['cast'])]
        movie=read(REPORT/f"Repeat{reel['cast']}.json")
        assert group['actor']==movie['actor'] and group['feet']==reel['feet']
        tracks=group['trackers']
        for i,which in enumerate(('original','repeat'),2):
            assert tracks[which]['skin']==movie['checks'][i]['skin']
            assert tracks[which]['after']['scenarios']==360 and tracks[which]['after']['flags']==0
        reel['body']=[max(r[k]['metrics']['root_max_cm']['peak']for r in tracks.values())for k in ('before','after')]
    return dict(reels=reels,tests=rows,baseline=initial['after'][-1]['elapsed'],runtime=runtime['summary'])


def publish():
    content=payload()
    template=(HERE/'repeat.html').read_text()
    assert template.count('__REELS__')==1
    out=PROOF/'Repeat.html'
    out.write_text(template.replace('__REELS__',json.dumps(content,separators=(',',':'),allow_nan=False).replace('<','\\u003c')))
    print(out,len(content['reels']),'casts',sum(r['frames']for r in content['reels']),'matched frames')


if __name__=='__main__':publish()
