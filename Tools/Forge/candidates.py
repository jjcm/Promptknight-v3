"""Generate a small local model study before publishing a skeleton type.

Run from an isolated copy of the Sabin tools with a matching skill worker.
Each model uses the actual prompt, concept and reconstruction code. These
are finite test subjects. They never enter a player's locker or a match.
"""
from pathlib import Path
import argparse,os,fcntl,sys,shutil,hashlib,re,json
import produce,courier

def trial(tag,description,kind,version,limit):
    root=courier.ROOT.parent
    assert re.fullmatch('[a-z0-9_]{1,38}',tag)
    workspace=root/'trials'/version/tag
    workspace.mkdir(mode=0o700,parents=True,exist_ok=True)
    os.chdir(workspace)
    key='p'+hashlib.sha256((description+'|'+version).encode()).hexdigest()[:32]
    req=dict(id=key,prompt=description,rig=kind)
    path=Path('request.json')
    if path.exists():assert courier.read(path)==req
    courier.save(path,req)
    batch=produce.Production(req)
    print(tag,key,'waiting for studio',flush=True)
    with (courier.WORK/'production.lock').open('a') as lock:
        fcntl.flock(lock,fcntl.LOCK_EX)
        batch.design()
        for attempt in range(min(limit,len(batch.choices['order']))):
            idx=batch.choices['order'][attempt]
            seed=batch.choices['plates'][str(idx)]['seed']
            source,names=batch.sculpt(idx,seed,attempt)
            dest=Path('models')/str(attempt)
            local=dest/'Art/Local'
            for name in names:
                target=local/(Path(name).name if name.startswith("Bake/") else name)
                produce.copy(source/"result"/name,target)
            (dest/'Art/Briefs').mkdir(parents=True,exist_ok=True)
            courier.save(dest/'Art/Briefs/cast.json',[batch.spec])
            courier.save(dest/'source.json',dict(description=description,key=key,drawing=idx,
                  sha256=produce.sha(local/(key+'.glb')),seed=seed,worker=source.name,generator=produce.GENERATOR))
            print(tag,'study',attempt,'plate',idx,'ready',flush=True)
    print('Done',tag,flush=True)

if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('revision')
    ap.add_argument('plan',type=Path)
    ap.add_argument('--limit',type=int,default=3)
    args=ap.parse_args()
    assert re.fullmatch('[a-z0-9_]{1,36}',args.revision)
    for item in courier.read(args.plan):
        trial(*item,args.revision,args.limit)
