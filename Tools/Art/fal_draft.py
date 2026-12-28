"""Compare 2 sets of tracked films. The 480p replay is a filter test, not a new generation."""
import argparse,json
from pathlib import Path
import numpy as np
from step_preview import digest,prepare_bank,QA,ROOT

def read(p):return json.loads(p.read_bytes())
def stats(a):
    return dict(zip(('p50','p95','p99','max'),np.round(np.quantile(a,[.5,.95,.99,1]),4)))
def compare(a,b,output,cache):
    rows=[]
    exports=[]
    for path in (a,b):
        receipt=read(path/"post.json")
        actor=receipt['role']
        bundle=path/"Export"/(actor+'.pns')
        manifest=read(bundle.with_suffix('.json'))
        assert digest(bundle)==receipt['bundle']==manifest['sha256']
        assert receipt["waves"]==0 and len(manifest['tracks'])==51 and receipt['hammer']['count']==2
        shots=receipt['selection']
        assert len(shots)==36 and not any(c['suspect'] for c in shots)
        exports.append(dict(digest=receipt['bundle'],body=receipt['base'],skeleton=manifest['bones'],
                            tracks=len(manifest['tracks']),weightedPx=round(float(np.median([c['weighted'] for c in shots])),4)))
        if cache:prepare_bank(QA/(cache+str(len(exports))),bundle,actor,manifest,receipt['bundle'])
    assert exports[0]['body']==exports[1]['body'] and receipt['simulated480']
    diffs=[]
    for folder in sorted((a/'clips').iterdir()):
        if not (folder/'fit.npz').is_file():continue
        other=b/'clips'/folder.name
        l,r=(read(d/'fit.json') for d in (folder,other))
        assert l['reader']==r['reader'] and l['role']==r['role']==actor
        f,g=(np.load(d/'fit.npz') for d in (folder,other))
        assert f['positions'].shape==g['positions'].shape==(124,14,3)
        dist=np.linalg.norm(f['positions']-g['positions'],axis=2)
        ang=np.rad2deg(np.arccos(np.clip(((f['rotations']*g['rotations']).sum((-1,-2))-1)/2,-1,1)))
        diffs.append(np.stack([dist,ang]))
        rows.append(dict(take=folder.name,cm=stats(dist),degrees=stats(ang)))
    assert len(rows)==40
    p,r=np.concatenate(diffs,axis=1)
    report=dict(method="Spike Cap, same 42 generated 1344 x 768 H3 clips. Baseline resized to 1024 x 576. Replay first area-filtered to 832 x 480 then resized to the same tracker input. Same reader on Sabin. 40 paired body solves x 124 frames x 14 joints. Two eye films also processed. Raw pre-edit joint distances and rotation differences. Does not measure motion changes from native 480p generation or other rigs.",
                original=exports[0],filtered=exports[1],comparisons=p.size,jointDeltaCM=stats(p),rotationDeltaDegrees=stats(r),
                estimatedUSD={str(n):dict(p768=round(n*5.17*.04,2),p480=round(n*5.17*.025,2)) for n in (42,44)},
                actions=sorted(rows,key=lambda x:-x["cm"]["p95"]))
    print(report['jointDeltaCM'],report['rotationDeltaDegrees'],[e['weightedPx'] for e in exports])
    print(report['actions'][0])
    output.write_text(json.dumps(report,indent=2,allow_nan=False)+'\n')
if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cache')
    parser.add_argument('--out',type=Path,default=ROOT/'Proof/Validation/Timing/SpikeCap/Draft.json')
    args=parser.parse_args()
    compare(QA/'Steps16/review03',QA/'Steps16/review41',args.out,args.cache)
