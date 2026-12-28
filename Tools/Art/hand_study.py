"""Verify Sabin hand editions against archived films, then compare their real UE poses."""
from pathlib import Path
import argparse
import json
import os
import re
import subprocess
import sys

from alternate_review import QA,BASE,rename,read
from hand_replay import plan,digest
from night_bundle import bundle


def compare(folder,edition,slug):
    live=QA/'Live'/slug
    study=QA/edition
    old=read(next(live.glob('*.sources.json')))
    new=read(next(study.glob('*.sources.json')))
    for key in ('key','films','takes','samples','tracks','library','face'):
        assert old.get(key)==new.get(key),key
    key=old['key']
    footage=old['mallet']['film']
    assert footage==new['mallet']['film']
    actors=[]
    for original,data,path in [(True,old,live),(False,new,study)]:
        actor='p'+data['bundle_sha256'][:32]
        src=path/(key+'.pns')
        assert data['bundle_sha256']==digest(src)
        renamed=folder/'Skins'/(actor+'.pns')
        renamed.parent.mkdir(exist_ok=True,parents=True)
        renamed.write_bytes(rename(src.read_bytes(),key,actor))
        mallet={}
        name,n,bones,clips,*_=bundle(renamed,hammer=mallet)
        assert name==actor and len(clips)==data['tracks']==51
        assert mallet['reps']==2 and mallet['samples']==61
        assert mallet['performance']==data['mallet']['performance']
        assert not any(t in ('..','.') for t in (edition,slug))
        actors.append(dict(actor=actor,source=key,live=original,edition=slug if original else edition,
                           mesh=digest(src),swing=mallet['performance'],film=footage,
                           joints=len(bones),tracks=len(clips),vertices=n))
    assert actors[0]['vertices']==actors[1]['vertices']
    assert actors[0]['joints']<=actors[1]['joints']
    assert len({a['swing'] for a in actors})==2
    return actors


def main():
    p=argparse.ArgumentParser()
    p.add_argument('tag')
    p.add_argument('live')
    p.add_argument('edition')
    p.add_argument('--film')
    p.add_argument('--width',type=int,default=1312)
    a=p.parse_args()
    assert all(re.fullmatch('[a-z0-9_]+',s)for s in (a.tag,a.live,a.edition,a.film or 'none'))
    folder=QA/a.tag
    actors=compare(folder,a.edition,a.live)
    (folder/'pair.json').write_text(json.dumps(actors,indent=2)+'\n')
    shots=[]
    for item in actors:
        key=item['actor']
        shots.extend(plan([key]))
        for clip,gun,view,yaw in (('aim_rifle',2,'cleanhandl',55),('aim_rifle',2,'cleanhandr',-85),
                                  ('carry_pistol',0,'clean',58),('aim_shotgun',3,'clean',-75),
                                  ('reload_smg',1,'clean',-54),('aim_sniper',4,'clean',62),
                                  ('run',0,'clean',23)):
            shots.append(dict(actor=key,clip=clip,view=view,at=.46,angle=yaw,pitch=12,
                              count=1,warmup=12,gun=gun,speed=0,zoom=1))
    path=folder/'plan.json'
    path.write_text(json.dumps(shots,indent=2)+'\n')
    print('Matched archived film',actors[0]['film'][:16],'joints',[a['joints'] for a in actors])
    if a.film:
        subprocess.run([sys.executable,'Tools/plates.py',a.film,'--plan',str(path),'--cache',a.tag,'--rate','60'],
                       env=dict(os.environ,NIGHT_WIDTH=str(a.width),NIGHT_HEIGHT=str(a.width*9//16)),cwd=BASE,check=True)


if __name__=='__main__':main()
