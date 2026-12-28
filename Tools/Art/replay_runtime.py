"""Check both revised fits of each Starclaw reel in the gameplay animator."""
import argparse,csv,itertools,json,math
from matrix import stats, QUALITY, PROFILES, ALL_PROFILES, ARMS
from reader_clips import ROOT, REPORT, sha, read

RATES=[24,30,45,60,90,120]
SAVES=ROOT/'Saved'/'MotionLab'


def read_sample(folder,tag,skin,cache):
    file=folder/(tag+'.csv')
    log=(folder/(tag+'.log')).read_text(errors='replace')
    assert '-NightCache='+cache+' ' in log and '-NightCast='+skin+' ' in log
    data=list(csv.DictReader(file.open()))
    assert {r['skin']for r in data}=={skin}
    for r in data:
        assert int(r['frames'])==12*int(r['hz']) and int(r['tracks'])==51
        for k in QUALITY:assert math.isfinite(float(r[k])),(file,k)
    return data,sha(file)


def check(cast,build):
    report=read(REPORT/f'Repeat{cast}.json')
    key=report['actor']
    each={}
    for n,tracker in enumerate(['original','repeat'],2):
        suffix=f'{cast}{n}'
        cache='focus'+suffix
        digest=report['checks'][n]['skin']
        runs={}
        for label,tree,prefix in (('before','Lens','fit'+suffix),
                                  ('after','Contact',f'again{suffix}v{build}')):
            folder=SAVES/tree/'Saved'
            assert sha(folder/'QA'/cache/'Skins'/(key+'.pns'))==digest
            data=[]
            logs={}
            for kind in ['matrix','stress']:
                part,logs[kind]=read_sample(folder,prefix+kind,key,cache)
                assert all((int(r['profile'])>=len(PROFILES))==(kind=='stress') for r in part)
                data.extend(part)
            spans={(int(d['profile']),int(d['hz']),int(d['weapon']))for d in data}
            assert len(spans)==len(data) and spans==set(itertools.product(range(len(ALL_PROFILES)),RATES,range(len(ARMS))))
            measures=stats(data)
            flags=sum(m['flags'] for m in measures.values())
            runs[label]=dict(scenarios=len(data),frames=sum(int(d['frames']) for d in data),metrics=measures,
                             flags=flags,source_csv=logs)
            if label=='after' and flags:raise ValueError((label,tracker,cast,{k:v for k,v in measures.items()if v['flags']}))
        each[tracker]=dict(skin=digest,**runs)
    return dict(actor=key,feet=report['feet'],trackers=each)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--build',type=int,default=105)
    p.add_argument('--publish',action='store_true')
    opts=p.parse_args()
    data={str(n):check(n,opts.build) for n in (5,1,2)}
    runs=[r for d in data.values()for r in d['trackers'].values()]
    summary={k:{field:sum(r[k][field]for r in runs)for field in ('scenarios','frames','flags')}for k in ('before','after')}
    info=dict(reels=data,summary=summary,hz=RATES,weapons=ARMS,profiles=ALL_PROFILES,
              metrics={k:dict(limit=cut,direction='maximum'if best is min else 'minimum')for k,(cut,best) in QUALITY.items()},
              scope='Gameplay evaluation of the two revised clip sets per sculpt at six rates. Each trial spans 12 seconds. '
                    'Body translation, sliding and angular steps are normalized to a 60 Hz frame. The film player samples '
                    'the stored clips directly, outside the speed-dependent locomotion blend.')
    print(summary)
    for n,d in data.items():
        for name,r in d['trackers'].items():
            print(n,name,*(r[which]['metrics']['root_max_cm']['peak']for which in ['before','after']))
    if opts.publish:
        (REPORT/'Runtime.json').write_text(json.dumps(info,indent=2,allow_nan=False)+'\n')


if __name__=='__main__':main()
