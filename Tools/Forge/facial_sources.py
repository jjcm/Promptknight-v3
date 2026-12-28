"""Verify facial film and edit identities when assembling a skin."""
import json
from pathlib import Path
from provenance import read,require,digest

def verify(role,body,folder):
    home=Path('Expressions')/role
    if not (home/'performance.json').exists():
        require(not any((home/f).exists() for f in ('shutter.npz','performance.npy','acting.npz')),
                'Missing portrait provenance')
        return None
    lens=read(home/'performance.json')
    require((home/'sockets.npz').is_file(),'Missing socket data')
    # A recorded studio cast can have a shorter slate than its immutable
    # job ID. Keep the slate used on set in the camera receipts.
    subject=lens['key']
    stage=Path('runs')/('eyes_'+role)
    cameras={}
    def camera(name,info,ref,film,enabled):
        movie=stage/'films'/(name+'.mp4')
        cue=read(stage/'cues'/(name+'.json'))
        capture=read(movie.with_suffix('.json'))
        require(cue['action']==name and cue['role'] in [subject,'eyes_'+subject] and cue['frames']==124,
                'Camera slate changed for '+name)
        require(all(capture[k]==cue[k] for k in ('role','action','name','ref','prompt','frames','seed')),
                'Camera receipt changed for '+name)
        require(digest(movie)==film and info['seed']==cue['seed'],'Old facial signal for '+name)
        require(digest(stage/'ref'/cue['ref'])==ref,'Wrong facial projection for '+name)
        cameras[name]=dict(slate=cue['role'],seed=info['seed'],frames=124,hz=24,film=film,reference=ref,
                           used=bool(enabled))
    require(set(lens['cameras']) in ({'blink','glance'},{'blink','glance','watch'}),'Incomplete facial cameras')
    for name,item in lens['cameras'].items():
        camera(name,item,item['reference'],item['film'],item['use'])
        cameras[name].update(events=len(item['events']),coverage=item['consent'])
    require(set(lens['order'])=={n for n,it in cameras.items() if it['used']},'Invalid facial edit order')
    require(bool(lens['samples'])==(home/'performance.npy').exists(),'Facial motion file mismatch')
    if (home/'facial.json').exists():
        portrait=read(home/'facial.json')
        require(set(portrait['records'])=={'breath','cheer'},'Incomplete portrait records')
        for name,item in portrait['records'].items():
            camera(name,item,portrait['ref'],item['digest'],True)
            cameras[name].update(coverage=item['coverage'])
    elif (home/'acting.npz').exists():raise ValueError('Missing portrait records')
    used=[x['film'] for x in cameras.values()]+[x['film'] for x in body['films'].values()]
    require(len(set(used))==len(used),'Duplicated facial camera')
    exposures={}
    if (home/'shutter.json').is_file():
        notes=read(home/'shutter.json')
        for name,info in notes.items():
            require(info['film']==body['films'][name]['film'] and
                    digest(Path('runs')/role/folder/(name+'.json'))==info['edit'],'Lid timing out of date')
            exposures[name]=dict(film=info['film'],events=len(info['events']),frames=info['frames'])
    signals={f:digest(home/f) for f in ('sockets.npz','performance.npy','shutter.npz','acting.npz') if (home/f).exists()}
    return dict(cameras=cameras,signals=signals,order=lens['order'],actions=exposures)
