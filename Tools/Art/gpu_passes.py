"""Join Unreal's Metal frame scopes to PromptKnight's sampled gameplay clock."""
from pathlib import Path
import argparse,csv,json,hashlib
import numpy as np
ROOT=Path(__file__).resolve().parents[2]
WORK=ROOT/'Saved/QA/Passes'
OUT=ROOT/'Proof/Validation/Timing/GPU'
COLUMNS=('game','render','rhi','gpu','wall')
PRESETS=('Quality','Balanced','Performance')
def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()
def scores(values):
    v=np.asarray(values)
    assert np.isfinite(v).all()
    return dict(median=round(float(np.median(v)),4),mean=round(float(v.mean()),4),p95=round(float(np.quantile(v,.95)),4))
def take(tag,seed,tier,scopes=True):
    d=WORK/tag/'Saved'
    sample=d/'QA/Timing'/(tag+'.csv')
    values=np.genfromtxt(sample,delimiter=',',names=True)
    elapsed=values['elapsed']
    selected=np.where((values['phase']==4)&(elapsed<=20))[0]
    assert 1190<=len(selected)<=1202 and max(np.diff(selected))==1 and min(selected)>0
    frame=np.diff(values['wall_ms'],prepend=0)[selected]
    gpu=values['gpu'][selected]
    assert min(frame)>0 and min(gpu)>0 and abs(elapsed[selected[-1]]-20)<.05
    result=dict(test=tag,seed=seed,preset=PRESETS[tier],sampleSHA256=digest(sample),
                frames=len(selected),fps=round(1000/frame.mean(),2),p95FrameFPS=round(1000/np.quantile(frame,.95),2),
                ms={k:scores(frame if k=='wall' else values[k][selected]) for k in COLUMNS})
    if not scopes:return result
    source,=(d/'Profiling/CSV').glob('*.csv')
    with source.open() as f:
        rows=list(csv.reader(l for l in f if not l.startswith('[Metadata]') and len(l)<50000))
    header=next(r for r in reversed(rows) if r and r[0]=='EVENTS')
    rows=[r for r in rows if r and not r[0].startswith('[HasHeader') and r[0]!='EVENTS']
    def samples(field):
        idx=header.index(field)
        return np.array([float(r[idx] or 0) if len(r)>idx else 0. for r in rows])
    trace=samples('GPUTime')
    stamp='PromptKnight/Sample'
    if stamp in header:
        # The controller writes this counter in the same CSV frame as
        # each wall sample. GPU scopes are asynchronous, so preserve
        # the full continuous window instead of cherry-picking matches.
        seq=samples(stamp)
        starts=np.flatnonzero(seq==int(selected[0])+1)
        assert len(starts)==1,(tag,'missing or duplicate start')
        offset=int(starts[0])-int(selected[0])
        inside=selected+offset
        assert inside.min()>=1 and inside.max()+1<len(seq)
        assert np.array_equal(seq[inside],selected+1),(tag,'dropped or duplicate CSV sample')
        assert np.isfinite(trace[inside]).all() and min(trace[inside])>0
        result.update(shift=offset,matchedSequence=int(len(inside)),captureSHA256=digest(source),
            metal={c[4:]:scores(samples(c)[inside]) for c in header if c.startswith('GPU/')},
            project={c.rsplit('/',1)[1]:scores(samples(c)[inside]) for c in header
                     if c.startswith('PromptKnight/') and c!=stamp})
        result['engine']={c:scores(samples(c)[inside]) for c in header if c in (
            'Ticks/Total','Ticks/NightChest','Ticks/PoseableMeshComponent',
            'Exclusive/GameThread/TickActors','Exclusive/GameThread/WorldTickMisc',
            'Exclusive/GameThread/CharacterMovement','Exclusive/GameThread/EndOfFrameUpdates')}
        result['within60Hz']=int((frame<=1000/60).sum())
        # Corroborate the independent trace without adjusting the window.
        # A different route's CSV can also start numbering at one.
        nearby=np.min([np.abs(trace[inside+h]-gpu) for h in (-1,0,1)],axis=0)<.001
        result['matchedWithinOneFrame']=int(nearby.sum())
        assert nearby.mean()>.90,(tag,'unrelated GPU timing',nearby.mean())
        for key in ('Bot','Fighter','Animation','HUD'):
            assert result['project'][key]['mean']>0
        return result
    # Match the actual timestamp series, including any startup frames before
    # the first controller tick. Reject mismatched files and capture drift.
    gap,offset=min((float(np.median(abs(trace[selected+k]-gpu))),k) for k in range(-90,91) if max(selected)+k<len(trace))
    # The GPU timer can update between the engine and controller reads.
    agreed=np.abs(trace[selected+offset]-gpu)<.001
    # Validate asynchronous reads against their immediate neighbors. Keep
    # the original contiguous capture for all FPS and scope statistics.
    nearby=np.min([np.abs(trace[selected+offset+h]-gpu) for h in (-1,0,1)],axis=0)<.001
    assert gap<.001 and agreed.mean()>.90 and nearby.mean()>.98,(tag,gap,offset,agreed.mean(),nearby.mean())
    assert min(section.mean() for section in np.array_split(agreed,10))>.70
    result["matchedWithinOneFrame"]=int(nearby.sum())
    result.update(shift=offset,matchedWithinOneMicrosecond=int(agreed.sum()),captureSHA256=digest(source),
        metal={c[4:]:scores(samples(c)[selected+offset]) for c in header if c.startswith("GPU/")})
    return result

def group(name,start,seeds,levels,scopes=True):
    return [take(name+chr(ord(start)+i),s,t,scopes) for i,(s,t) in enumerate(zip(seeds,levels))]
def main():
    p=argparse.ArgumentParser()
    p.add_argument('--with-menu',action='store_true')
    args=p.parse_args()
    out=dict(machine="Apple M2 Ultra",api="Metal",resolution=[1920,1080],renderScalePercent=100,
             mode="Unreal 5.9 editor game, offscreen, no vsync, isolated user profiles",
             route="Skipper, Sol, seeds 8179 and 712. First 20 seconds in battle, fixed simulation at 60 Hz.",
             methodology="FPS is frames divided by elapsed wall time, including slow frames. Asynchronous GPU readouts are checked for stable alignment in ten blocks and within one neighboring frame. Pass columns use Unreal's GPU CSV labels and include GPU waits. CPU, GPU and wall times can overlap. Device contention can change absolute results. No shader warm-up frames or landing countdown are included.",
             experiment=group("pass40","i",[8179]*3+[712]*3,[0,1,2,2,1,0]),
             timingOnly=group("pass40","o",[8179]*2+[712]*2,[0,2,2,0],False))
    if args.with_menu:
        out["applied"]=group("pass41","a",[712]*3+[8179]*3,[0,1,2,2,1,0])
        for test in out['applied']:
            log=(ROOT/'Saved'/(test['test']+'.log')).read_text(errors='replace')
            if test['preset']!='Quality':
                assert ('Night video '+test['preset']+', verified') in log
                assert 'Night video unavailable' not in log and 'Night video override' not in log
    OUT.mkdir(parents=True,exist_ok=True)
    filepath=OUT/'Metal.json'
    filepath.write_text(json.dumps(out,indent=2,allow_nan=False)+'\n')
    rows=[]
    for label in ['experiment','timingOnly','applied']:
        for v in out.get(label,[]):
            row=dict(series=label,route=v['seed'],preset=v['preset'],fps=v['fps'],gpuMedian=v['ms']['gpu']['median'],wallP95=v['ms']['wall']['p95'])
            for k in ['ShadowDepths','RenderDeferredLighting','SSAO','ShadowProjection','TranslucentLighting','Postprocessing','Basepass','Unaccounted']:
                row[k]=v.get('metal',{}).get(k,{}).get('median',0 if 'metal' in v else '')
            rows.append(row)
    with (OUT/'Comparison.csv').open('w') as f:
        writer=csv.DictWriter(f,fieldnames=rows[0].keys());writer.writeheader();writer.writerows(rows)
    print(filepath.relative_to(ROOT),len(rows),'runs')
if __name__=='__main__':main()

