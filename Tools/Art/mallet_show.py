"""Capture both character-specific hammer swings through the Unreal Motion Lab.
Use --sample before a full capture. No cross-character animation reuse.
"""
from pathlib import Path
import argparse
import hashlib
import json
import os
import re
import subprocess
import sys

PROJECT=Path(__file__).resolve().parents[2]
PROOF=PROJECT/'Proof'
WARD=PROJECT/'Content/Wardrobe'
RATE=60
FRAMES=132
# FNightDrive::MalletMark. Impact is a normalized fraction of a .79 s swing.
HITS=tuple(.23+.79*26/60+i*.928 for i in range(2))
LEADS='sol sumi dash kiko kite'.split()


def digest(path):
    with path.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()


def lineup():
    cues=[]
    reports=PROOF/'Validation/Mallet'
    remaining=sorted(p.stem for p in reports.glob('guest_*.json'))
    priority=['guest_lagoon','guest_biscuit','guest_cider','guest_saffron','guest_tango','guest_viper','guest_scarab']
    order=LEADS+priority+[k for k in remaining if k not in priority]+[k+'_meshy' for k in LEADS]
    assert len(set(order))==len(order)==len(list(reports.glob('*.json')))
    for actor in order:
        rec=json.loads((reports/(actor+'.json')).read_text())
        expected=json.loads((PROOF/'Validation/Live'/actor[6:]/'bundle.json').read_text())['id'] if actor.startswith('guest_') else actor
        assert rec['role']==expected and len(rec['strikes'])==2,actor
        sidecar=WARD/'Swing'/(actor+'.pnm')
        if sidecar.is_file():
            motion=digest(sidecar)
        else:
            from night_bundle import bundle
            hammer={}
            bundle(WARD/(actor+'.pns'),hammer=hammer)
            assert hammer['reps']==2 and hammer['samples']==61
            motion=hammer['performance']
        assert rec['performance']==motion,actor
        # The film remains traceable after per-hand tailoring.
        from hand_replay import installed
        captured=motion
        motion=installed(actor,motion)
        root=actor.removesuffix('_meshy')
        lab='meshy' if actor.endswith('_meshy') else ('local' if root in LEADS else '')
        if actor.startswith('guest_'):
            name=json.loads((PROOF/'Validation/Live'/actor[6:]/'spec.json').read_text())['name']
        else:name=root.capitalize()
        cues.append(dict(actor=actor,kind=rec['rig'],name=name,root=root,source=lab,take=rec['take'],
            film=rec['film'],captured=captured,motion=motion,mesh=digest(WARD/(actor+'.pns'))))
    return cues


def scenes(tags,sample=False):
    rows=[]
    for actor in tags:
        kind=actor['kind']
        overhead=kind in ('radial','crawler','ray')
        pitch=17 if overhead else 9
        angle=71 if kind in ('biped','quadruped') else 55
        arc=-25 if overhead else -21
        row=dict(actor=actor['root'],clip='swing',view='clean'+actor['source'],gun=0,
                 count=FRAMES,angle=angle,arc=arc,pitch=pitch,zoom=1.,warmup=15)
        if sample:
            for t in (.14,.42,HITS[0],.87,HITS[1]):
                rows.append(dict(row,at=t,speed=0,count=1,warmup=15 if t==.14 else 2))
        else:rows.append(row)
    if sample:
        for actor in ('sol','sumi','guest_biscuit'):
            rows.append(dict(actor=actor,clip='swing',view='lab',at=HITS[0],angle=70,pitch=8,zoom=1,count=1,gun=0,warmup=10))
        # An explicit grip lens for every body catches accidentally indexing
        # gun geometry with the sixth slot. Exercise switch-back on a mount.
        for actor in tags:
            rows.append(dict(actor=actor['root'],clip='swing',view='cleangrip'+actor['source'],
                             at=HITS[0],angle=75,pitch=11,zoom=1,count=1,gun=0,warmup=12))
        for clip in ('pistol','swing','rifle'):
            rows.append(dict(actor='guest_biscuit',clip=clip,view='labgrip',
                             at=.42,angle=76,pitch=14,zoom=1,count=1,gun=2 if clip=='rifle' else 0,warmup=9))
    rows[0]['warmup']=56
    return rows


def capture(tag,width,sample):
    assert re.fullmatch('[a-z0-9_]+',tag) and width%32==0
    targets=lineup()
    plan=scenes(targets,sample)
    folder=PROJECT/'Saved/Plates'/tag
    folder.mkdir(parents=True,exist_ok=True)
    cues=folder/'plan.json'
    cues.write_text(json.dumps(plan,indent=2)+'\n')
    out=PROOF/'Studio/Tidebreaker.mp4'
    params=[sys.executable,'Tools/plates.py',tag,'--plan',str(cues),'--rate',str(RATE)]
    if not sample:params.extend(['--pipe','--out',str(out)])
    env=dict(os.environ,NIGHT_WIDTH=str(width),NIGHT_HEIGHT=str(width*9//16))
    subprocess.run(params,cwd=PROJECT,env=env,check=True)
    if sample:
        print(folder,flush=True)
        return
    for i,view in enumerate(targets):
        view['frames']=FRAMES
        view['start']=i*FRAMES
        view['impact_frames']=[view['start']+round(RATE*hit) for hit in HITS]
    meta=dict(fps=RATE,frames=len(targets)*FRAMES,shots=targets,sha256=digest(out))
    out.with_suffix('.json').write_text(json.dumps(meta,indent=2)+'\n')


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('tag')
    p.add_argument('--width',type=int,default=1920)
    p.add_argument('--sample',action='store_true')
    capture(**vars(p.parse_args()))
