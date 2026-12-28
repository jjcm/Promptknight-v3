"""Compare a live trial and fresh Sabin motion for its rejected sculpt candidates.

Only the lookup key in the isolated review directory changes. Neither live
wardrobe nor private user catalogues receive these skins.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import zlib

from night_bundle import bundle

BASE=Path(__file__).resolve().parents[2]
QA=BASE/'Saved/QA'
RATE=60


def read(path):
    return json.loads(path.read_bytes())


def rename(raw,src,name):
    def string(key):
        return struct.pack('<I',len(key))+key.encode('ascii')
    initial=string(src)
    decompressed=zlib.decompress(raw[8:])
    assert decompressed.startswith(initial) and len(decompressed)==struct.unpack('<I',raw[4:8])[0]
    changed=string(name)+decompressed[len(initial):]
    return raw[:4]+struct.pack('<I',len(changed))+zlib.compress(changed,3)


def stage(cache,folder,live,archive=None):
    report=read(folder/'state.json')
    bind=read(folder/'binding.json')
    clock=read(folder/'timeline.json')
    assert report['stage']=='ready' and bind['verified']
    assert report['generator']==bind['generator']=='TRELLIS.2'
    key=bind['id']
    original=folder/(key+'.pns')
    src=original.read_bytes()
    assert hashlib.sha256(src).hexdigest()==report['result']
    if live:
        name='guest_'+folder.name
        wardrobe=BASE/'Content/Wardrobe' if archive is None else archive/'content'
        target=wardrobe/(name+'.pns')
        assert zlib.decompress(target.read_bytes()[8:])==zlib.decompress(rename(src,key,name)[8:])
    if not live or archive is not None:
        name='p'+report['result'][:32]
        target=cache/'Skins'/(name+'.pns')
        assert not (BASE/'Content/Wardrobe'/(name+'.pns')).exists()
        target.parent.mkdir(parents=True,exist_ok=True)
        target.write_bytes(rename(src,key,name))
    hammer={}
    label,n,bones,clips,*_=bundle(target,hammer=hammer)
    assert label==name and len(clips)==51 and hammer['reps']==2 and hammer['samples']==61
    actor=dict(name=name,source=key,live=live and archive is None,revision=report['revision'],rig=report['rig'],vertices=n,joints=len(bones),
               tracks=len(clips),swing=hammer['performance'],attempt=bind['attempt']+1,
               total_s=round(clock[-1]['at']-clock[0]['at'],3),films=report['films'],tracked=report['tracked'],
               duration={k:round(v[0],5) for k,v in clips.items()},result=report['result'],
               mesh=bind['mesh_sha256'],bind=bind['bind_sha256'])
    if live:
        shots=read(folder/(key+'.sources.json'))
        assert shots['key']==key and shots['bundle_sha256']==report['result']
        films={k:row['film']for k,row in shots['films'].items()}
        films['swing']=shots['mallet']['film']
        assert len(films)==len(set(films.values()))==report['tracked']==37
        actor.update(filmsByTake=films)
    if not live:
        playback=read(folder/'playback.json')
        assert playback['package']==report['result'] and playback['clips']==51
        assert playback['max_cm']<.034 and not playback['errors'] and not playback['warnings']
        assert playback['sha256']==hashlib.sha256((folder/(key+'.glb')).read_bytes()).hexdigest()
        actor['playback']=playback
        # The archived pieces enter at mesh binding. These are replay times.
        solves=read(folder/'solve.json')
        films={row['take']:row['film'] for row in solves['rows']}
        assert len(films)==len(set(films.values()))==report['tracked']
        assert all(re.fullmatch('[0-9a-f]{64}',s) for s in films.values())
        assert 'swing' in films
        actor.update(filmsByTake=films,reader=read(folder/'tracking.json')['model'])
    return actor


def schedule(actors):
    cues=[]
    for i,a in enumerate(actors):
        who=a['name']
        dogs=a['rig']=='quadruped'
        for index,(clip,frames,yaw,arc,pitch,gun,view) in enumerate([
            ('idle',66,30,27,13,0,'clean'),
            ('run',110,83,-20,9,0,'clean'),
            ('run',80,95,-29,4,0,'cleansteps'),
            ('jump',59,48,30,12,0,'clean'),
            ('aim_rifle',67,36,-18,13,2,'clean'),
            ('reload_smg',100,64,-20,9,1,'clean'),
            ('swing',132,61,-33,12,0,'clean')]):
            assert clip=='swing' or clip in a['duration']
            if not dogs and index==2:view='clean'
            cues.append(dict(actor=who,clip=clip,view=view,angle=yaw,arc=arc,
                             pitch=pitch+(0 if dogs else 10),gun=gun,count=frames,
                             warmup=67 if i==0 and index==0 else 16 if index==0 else 5))
    return cues


def main():
    p=argparse.ArgumentParser()
    p.add_argument('tag')
    p.add_argument('live')
    p.add_argument('studies',nargs='+')
    p.add_argument('--film')
    p.add_argument('--baseline',type=int,help='Use a preserved production revision from before a rebind')
    p.add_argument('--width',type=int,default=1152)
    p.add_argument('--trim',action='store_true')
    p.add_argument('--rebind',action='store_true',help='Compare a new skeleton on the exact same TRELLIS.2 source')
    p.add_argument('--pipe',action='store_true')
    args=p.parse_args()
    assert all(re.fullmatch('[a-z0-9_]+',v) for v in [args.tag,args.live,*args.studies,args.film or 'x'])
    cache=QA/args.tag
    old=None if args.baseline is None else QA/'Lineage'/args.live/str(args.baseline)
    baseline=(QA/'Live' if old is None else old/'live')/args.live
    if old is not None:assert read(baseline/'state.json')['revision']==args.baseline
    actors=[stage(cache,QA/k,False) for k in args.studies]+[stage(cache,baseline,True,old)]
    assert len({a['source'] for a in actors})==len({a['rig'] for a in actors})==1
    for k in ('swing','bind','result'):
        assert len({a[k] for a in actors})==len(actors),k
    for k in ('mesh','attempt'):
        assert len({a[k]for a in actors})==(1 if args.rebind else len(actors)),k
    if args.rebind:
        assert len({a['joints']for a in actors})==len(actors)
    for i,one in enumerate(actors):
        films=set(one['filmsByTake'].values())
        for another in actors[:i]:assert films.isdisjoint(another['filmsByTake'].values())
    for a in actors:
        print(a['attempt'],a['rig'],a['joints'],'joints',a['tracks'],'clips',a['total_s'],'s',flush=True)
    (cache/'actors.json').write_text(json.dumps(actors,indent=2)+'\n')
    plan=cache/'plan.json'
    plan.write_text(json.dumps(schedule(actors),indent=2)+'\n')
    if not args.film:return
    cmd=[sys.executable,'Tools/plates.py',args.film,'--plan',str(plan),'--cache',args.tag,'--rate',str(RATE)]
    if args.trim:cmd+=['--trim']
    if args.pipe:cmd+=['--pipe','--out',str(cache/'reel.mp4')]
    subprocess.run(cmd,cwd=BASE,check=True,env=dict(os.environ,NIGHT_WIDTH=str(args.width),NIGHT_HEIGHT=str(args.width*9//16)))


if __name__=='__main__':main()
