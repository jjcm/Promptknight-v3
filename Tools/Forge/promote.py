"""Move a reviewed TRELLIS study into the normal job queue on Sabin.

This is a studio command. It is deliberately unavailable over the game wire.
Keep the recipe and validate the raw glb and maps. Never copy takes, trackers
or final exports from a different request. The common production lock applies.
"""
from pathlib import Path
import argparse,fcntl,re,os,sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
import courier,produce
from courier import read,save

def stage(study,attempt,restore=False,graft=False,mirror=False):
    root=courier.WORK.parent
    if restore:
        key=courier.validate({'id':study})
        folder=courier.WORK/key
        base=folder
        if not folder.is_dir():raise ValueError('No matching job')
    else:
        if not re.fullmatch('[a-z0-9_]{1,40}/[a-z0-9_]{1,40}',study):raise ValueError('Invalid study')
        base=root/'trials'/study
        key=courier.validate(read(base/'request.json'))
        folder=courier.WORK/key
        if folder.exists():raise ValueError('Already scheduled')
    param=read(base/('build-%d.json'%attempt))
    job=param['id']
    assert re.fullmatch('[a-z0-9]{16}',job)
    artifact=Path.home()/'demoBuild/sabin-assets'/job
    raw=read(artifact/'job.json')
    assert raw==param and raw['name']==key
    produce.validate_sculpt(artifact,key)
    spec=read(base/'spec.json')
    order=read(base/'choices.json')['order']
    plate=order[attempt%len(order)]
    assert param['concept']['choice']==plate
    assert produce.sha(base/f'Concepts/{plate}.png')==param['inputs']['source.png']
    assert key==spec['id'] and (not graft or spec['rig']=='radial')
    assert not mirror or spec['rig']=='crawler'
    assert attempt in range(6 if spec['rig']=='radial' else 4)
    if not restore:folder.mkdir(mode=0o700,exist_ok=False)
    with (folder/'entry.lock').open('a') as entry:
        fcntl.flock(entry,fcntl.LOCK_EX)
        with (folder/'run.lock').open('a') as lock:
            fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
            if restore:
                state=read(folder/'state.json')
                if state['stage']!='failed' or state.get('films',0) or any((folder/n).exists() for n in
                        ['binding.json','runs','Samples','Readers','Export']):
                    raise ValueError('Retry is only for a failed shape before recording')
                save(folder/'earlier-failure.json',state)
            else:
                for item in ['request.json','spec.json','choices.json','caption.json']:
                    if (base/item).is_file():produce.copy(base/item,folder/item)
                for template in ['build-*.json','Concepts/*.png','Concepts/*.txt','Plates/*.png']:
                    for item in base.glob(template):produce.copy(item,folder/item.relative_to(base))
            save(folder/'studio-choice.json',dict(attempt=attempt,graft_rear=graft,mirror_legs=mirror,source=job))
            save(folder/'state.json',dict(stage='queue',message='Waiting for Sabin',fraction=.001))
        courier.start(folder)
    print(key,job,spec['name'],flush=True)

if __name__=='__main__':
    os.umask(0o077)
    ap=argparse.ArgumentParser()
    ap.add_argument('study')
    ap.add_argument('attempt',type=int)
    ap.add_argument('--restore',action='store_true')
    ap.add_argument('--graft',action='store_true')
    ap.add_argument('--mirror',action='store_true')
    args=ap.parse_args()
    stage(args.study,args.attempt,args.restore,args.graft,args.mirror)
