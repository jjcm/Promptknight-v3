"""Measure a repeat solve on the same cricket. No metered calls."""
import argparse,hashlib,json
from pathlib import Path
import numpy as np
from beats import unpack
from night_bundle import bundle

ROOT=Path(__file__).resolve().parents[2]
DEST=ROOT/'Proof/Validation/Timing/Cricket'
QA=ROOT/'Saved/QA'

def read(path):
    return json.loads(path.read_bytes())

def quantiles(a):
    return {k:round(float(v),5) for k,v in zip(("p50","p95","p99","peak"),np.quantile(a,[.5,.95,.99,1]))}

def assess(folder):
    base=folder/'Export'
    f,=base.glob('*.pns')
    m=read(f.with_suffix(".json"))
    assert hashlib.sha256(f.read_bytes()).hexdigest()==m['sha256'] and not m['fallback']
    _,_,bones,takes,*rest=bundle(f)
    assert len(takes)==51 and len(bones)==22
    contacts={}
    motion=read(f.with_suffix('.motion.json'))
    for kind in ('walk','run','sprint'):
        pads=motion[kind]['footing']
        assert len(pads)==6 and min(pad['frames'] for pad in pads.values())>0
        contacts[kind]=round(max(pad['integrated_slide_cm'] for pad in pads.values()),6)
    hammer=read(f.with_suffix('.mallet.json'))
    assert hammer['final'] and hammer['selected']['take']=='swing'
    gap=min(min(t['bell'][0],t['handle'][0]) for t in hammer['selected']['strikes'])
    primary=read(f.with_suffix('.selected.json'))
    assert len(primary)==36 and not any(t['suspect'] for t in primary) and gap>0
    return bones,takes,dict(sha256=m['sha256'],trackedPx=quantiles([t['weighted'] for t in primary]),
        observedSlideCm=contacts,minimumSwingGapCm=round(gap,4),flags=0,tracks=len(takes))

def times(path):
    rows=read(path/'timeline.json')
    at={}
    for row in rows:
        at.setdefault(row['stage'],round(row['at']-rows[0]['at'],3))
    return at

def main(trial):
    initial=QA/'Cricket40'
    bones,original,first=assess(initial)
    skeleton,repeat,second=assess(trial)
    assert bones==skeleton and original.keys()==repeat.keys()
    rows=[];delta=[];rot=[]
    for name,t in original.items():
        u=repeat[name]
        assert len(t[3])==len(u[3]) and t[1:3]==u[1:3]
        frames=len(t[3])
        pose,turn,_=unpack(bones,t)
        again,steer,_=unpack(skeleton,u)
        # Compare actual frames only. The motion analysis helper adds two
        # repeated samples to loops for finite differences.
        distance=np.linalg.norm((pose-again)[:frames],axis=-1)
        trace=(turn[:frames]*steer[:frames]).sum(axis=(-1,-2))
        angle=np.rad2deg(np.arccos(np.clip((trace-1)*.5,-1,1)))
        peak,bone=np.unravel_index(distance.argmax(),distance.shape)
        rows.append(dict(clip=name,frames=frames,jointCm=quantiles(distance),
            worldRotationDegrees=quantiles(angle),peakAt=[int(peak),bones[bone][0]]))
        delta.append(distance);rot.append(angle)
    all_d=np.concatenate(delta)
    start=times(initial);replay=times(trial)
    report=dict(subject="Flicker Fiddle",sameRestRig=True,initial=first,repeat=second,
        clips=len(rows),joints=len(bones),samples=all_d.size,worldJointDeltaCm=quantiles(all_d),
        worldRotationDeltaDegrees=quantiles(np.concatenate(rot)),startSeconds=replay,
        previousConceptAndMeshSeconds=start['rig'],
        combinedEstimateSeconds=round(start['rig']+replay['ready'],2),
        method="Archived TRELLIS.2 output, fresh rig, new reader training, the same 42 verified 480p videos, new solves and export on Sabin. Per-frame distance after composing the quantized game tracks in rig space. This measures repeatability with identical footage. The estimate adds the first run’s concept and sculpt to the repeat. Excludes queue, delivery and game loading.",
        actions=sorted(rows,key=lambda r:-r['jointCm']['p95']))
    print({k:report[k] for k in ('samples','worldJointDeltaCm','worldRotationDeltaDegrees','previousConceptAndMeshSeconds','combinedEstimateSeconds')})
    print(second,report['actions'][0])
    (DEST/'Repeat.json').write_text(json.dumps(report,indent=2,allow_nan=False)+'\n')

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("folder",type=Path)
    main(p.parse_args().folder)
