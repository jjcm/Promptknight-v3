"""Stage the same prompt and lens at three points in the crab rig study.

Private study skins remain in Saved/QA. Verify the delivered bundle and
each selected source against the Sabin take manifest before capture.
"""
from pathlib import Path
import argparse
import hashlib
import json
import re
import numpy as np

from night_bundle import bundle

ROOT=Path(__file__).resolve().parents[2]
SAVED=ROOT/'Saved'
QA=SAVED/'QA'

# Each camera has one shared frame range across all editions. Sources can
# differ in phase and speed. They are deliberately not synchronized to H3.
SHOTS=[
    ('Read the shell','idle',0,0,9,25,12,111,1.),
    ('Six feet','run',0,0,67,20,7,120,1.),
    ('Toe contact','run',0,3,68,26,10,92,1.),
    ('Landing','jump',0,0,42,24,12,86,1.),
    ('Sidearm','pistol',0,0,68,-42,12,297,1.),
    ('SMG','smg',1,0,21,44,13,297,1.),
    ('Both grips','smg',1,2,38,-26,17,100,1.),
    ('Rifle aim','aim_rifle',2,0,49,23,13,122,1.),
    ('Magazine','reload_smg',1,2,58,-15,15,87,1.),
    ('Shotgun','shotgun',3,0,44,-13,11,297,1.),
    ('Long barrel','sniper',4,0,63,27,16,297,1.),
    ('Rifle','rifle',2,0,57,-38,12,297,1.),
    ('On the run','carry_rifle',2,0,61,34,8,125,1.),
    ('Tidebreaker','swing',0,0,78,-30,12,132,1.),
    ('Pivot','swing',0,2,41,21,10,132,1.),
    ('Victory','win',0,0,55,-36,12,228,1.)
]


def read(src):return json.loads(src.read_bytes())
def sha(src):return hashlib.sha256(src.read_bytes()).hexdigest()
def save(dest,obj):dest.write_text(json.dumps(obj,indent=2)+'\n')


def stage(name):
    assert re.fullmatch('[a-z0-9_]+',name)
    work=QA/name
    src=work/'Sabin'
    state=read(src/'state.json')
    binding=read(src/'binding.json')
    selection=read(src/'choices.json')
    prompt=read(src/'request.json')
    key=binding['id']
    assert key==read(src/'spec.json')['id']==prompt['id'] and re.fullmatch('p[a-f0-9]{32}',key)
    assert binding['verified'] and state['stage']=='ready'
    assert binding['generator']==state['generator']=='TRELLIS.2'
    pns=work/'Skins'/(key+'.pns')
    assert sha(pns)==state['result']
    assert not (ROOT/'Content/Wardrobe'/(key+'.pns')).exists()
    mask={}
    sockets={}
    actor,count,bones,clips,*_=bundle(pns,hammer=mask,sockets=sockets)
    assert key==actor and len(clips)==51 and mask['samples']==61 and mask['reps']==2
    shots=read(src/'Export'/(key+'.sources.json'))
    assert shots['bundle_sha256']==sha(pns) and shots['key']==key and set(shots['library'])==set(clips)
    assert mask['performance']==shots['mallet']['performance']
    trails={**shots['films'],shots['mallet']['take']:shots['mallet']}
    assert len(trails)==state['tracked']==37
    films={}
    for take,m in trails.items():
        f=src/'runs'/key/'films'/(take+'.mp4')
        tracker=f.parents[1]/'clips'/take
        assert m['film']==sha(f)==read(tracker/'fit.json')['film']
        assert (tracker/'overlay.mp4').stat().st_size>1000
        films[take]=sha(f)
    for name2,v in shots.get('face',{}).get('cameras',{}).items():
        f=src/'runs'/v['slate']/'films'/(name2+'.mp4')
        assert sha(f)==v['film']
        films[name2]=sha(f)
    assert len(set(films.values()))==len(films) and len(films)<=state['films']
    rig=read(src/'Binds/Local'/key/'rig.json')
    wrist=rig['aux'].get('claws',{})
    pads=len(rig['aux']['feet'])
    assert pads in (6,8,10) and len(bones)==4+3*pads+6*int(bool(wrist))
    assert (len(sockets)==2)==bool(wrist.get('sockets'))
    if sockets:np.testing.assert_allclose([sockets[s]for s in 'RL'],wrist['sockets'],atol=.00001)
    index=binding['index']
    assert selection['plates'][str(index)]['seed']==binding['seed']
    audit=read(src/'Binds/Local'/key/'fitcheck.json')
    assert audit['accepted'] and len(audit['tests'])==8
    stats=read(src/'timeline.json')
    assert stats[-1]['stage']=='ready'
    elapsed=stats[-1]['at']-stats[0]['at']
    plan=[]
    ranges=[]
    for label,clip,gun,lens,yaw,arc,pitch,frames,zoom in SHOTS:
        if label=='Six feet':label={6:'Six feet',8:'Eight feet',10:'Ten feet'}[pads]
        take=shots['library'][clip]['source'] if clip!='swing' else shots['mallet']['take']
        assert take in trails
        view={0:'clean',2:'cleangrip',3:'cleansteps'}[lens]+'measure'
        plan.append(dict(actor=actor,clip=clip,gun=gun,view=view,angle=yaw,arc=arc,pitch=pitch,
                         count=frames,zoom=zoom,warmup=72 if not ranges else 8))
        ranges.append(dict(title=label,clip=clip,take=take,fromFrame=sum(v['count']for v in plan[:-1]),count=frames))
    record=dict(title=state['title'],cache=name,rig=state['rig'],prompt=prompt['prompt'],revision=state['revision'],
                plate=index,seed=binding['seed'],joints=len(bones),feet=pads,bind=binding['bind_sha256'],
                mesh=binding['mesh_sha256'],bundle=sha(pns),vertices=count,grips=sockets,clips=len(clips),
                filmCount=state['films'],films=films,meanErrorPx=shots['mean_projection_error_px'],
                swing=mask['performance'],samples=shots['samples'],timeS=round(elapsed,3),
                replay=any((src/f).exists() for f in ('studio-choice.json','ranked.json')),frames=sum(v['count']for v in plan),chapters=ranges)
    save(work/'angles.json',plan)
    save(work/'study.json',record)
    print(name,len(bones),'joints',len(films),'movies',len(sockets),'grips',record['frames'],'frames',flush=True)
    return record


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('cache',nargs='+')
    args=p.parse_args()
    for name in args.cache:stage(name)
