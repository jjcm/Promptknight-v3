"""Stage isolated Sabin refits, then replay the exact game attachment path."""
from pathlib import Path
import argparse
import hashlib
import json
import os
import re
import subprocess
import sys

ROOT=Path(__file__).resolve().parents[2]
CAST=ROOT/'Content/Wardrobe'
SKINS=ROOT/'Proof/Validation/Mallet'
ACTORS=['guest_'+s for s in ('pea','marin','mango','iris','bulk','atlas','bolt','delta','juno','nova','saffron')]
ACTORS+=['sol','sol_meshy','kiko','kiko_meshy']
HIT=.23+.79*26/60

def digest(f):
    with open(f,'rb') as h:return hashlib.file_digest(h,'sha256').hexdigest()


def stage(folder,actors):
    stamp={n:bytes.fromhex(key.split('-')[-1])for n,key,*_
        in (line.split(',')for line in (CAST/'Exposure.pnt').read_text().splitlines())}
    target=folder/'Hands'
    target.mkdir(exist_ok=True)
    for n in actors:
        base=folder/'Study'/n
        item=json.loads(base.with_suffix('.json').read_text())
        original=json.loads((SKINS/(n+'.json')).read_text())
        assert item['skin']==n and original['rig']=='biped'
        assert item['performance']==original['performance'],n
        assert digest(CAST/(n+'.pns'))==item['source']
        assert digest(base.with_suffix('.pnm'))==item['refit']
        raw=base.with_suffix('.pnm').read_bytes()
        assert raw[:4]==b'MAL2' and len(stamp[n])==32
        (target/(n+'.pnh')).write_bytes(b'GRP1'+stamp[n]+raw)


def installed(n,original):
    """Keep the captured take and its fitted version individually verifiable."""
    path=CAST/'Hands'/(n+'.pnh')
    if not path.is_file():return original
    data=path.read_bytes()
    uid=next(v.split(',')[1]for v in (CAST/'Exposure.pnt').read_text().splitlines()if v.split(',')[0]==n)
    assert data[:4]==b'GRP1' and data[4:36]==bytes.fromhex(uid.split('-')[-1]),n
    assert data[36:40]==b'MAL2',n
    rec=json.loads((SKINS.parent/'Hands'/(n+'.json')).read_text())
    assert rec['source']==digest(CAST/(n+'.pns')) and rec['performance']==original,n
    assert rec['refit']==hashlib.sha256(data[36:]).hexdigest() and rec['installed']==digest(path),n
    return rec['refit']


def publish(folder,actors):
    import shutil
    target=CAST/'Hands'
    audit=SKINS.parent/'Hands'
    target.mkdir(exist_ok=True)
    audit.mkdir(exist_ok=True)
    for n in actors:
        src=folder/'Hands'/(n+'.pnh')
        record=json.loads((folder/'Study'/(n+'.json')).read_text())
        before=json.loads((folder/'Before'/(n+'.json')).read_text())
        for field in ('source','skin','performance'):assert record[field]==before[field],n
        assert all(item['contact']==122 and item['empty']==0 for item in record['hands'].values()),n
        record.update(before=before['hands'],installed=digest(src))
        (audit/(n+'.json')).write_text(json.dumps(record,indent=2)+'\n')
        shutil.copyfile(src,target/src.name)
        installed(n,record['performance'])


def plan(actors):
    frames=[]
    for n in actors:
        mode='clean'+('meshy' if n.endswith('_meshy') else 'local' if n in ('sol','kiko') else '')
        name=n.removesuffix('_meshy')
        for k,(t,yaw,pitch) in enumerate(((HIT,75,11),(.42,-83,9),(HIT+ .928,243,25),
                                         (.12,56,4),(.42,89,6),(HIT,41,6),(HIT+.928,-69,14))):
            frames.append(dict(actor=name,view=mode+('grip' if k<3 else ''),clip='swing',
                at=t,count=1,warmup=13 if not k else 2,gun=0,angle=yaw,pitch=pitch,speed=0,zoom=1))
    frames[0]['warmup']=60
    return frames


def main():
    p=argparse.ArgumentParser()
    p.add_argument('tag')
    p.add_argument('--film')
    p.add_argument('--publish',action='store_true')
    p.add_argument('--width',type=int,default=1312)
    p.add_argument('names',nargs='*',default=ACTORS)
    args=p.parse_args()
    assert re.fullmatch('[a-z0-9_]+',args.tag)
    folder=ROOT/'Saved/QA'/args.tag
    if args.tag!='original':stage(folder,args.names)
    if args.publish:
        assert args.tag!='original' and all(n in ACTORS for n in args.names)
        publish(folder,args.names)
    if args.film:
        assert re.fullmatch('[a-z0-9_]+',args.film)
        script=ROOT/'Saved/Plates'/args.film/'plan.json'
        script.parent.mkdir(exist_ok=True,parents=True)
        script.write_text(json.dumps(plan(args.names),indent=2)+'\n')
        subprocess.run([sys.executable,'Tools/plates.py',args.film,'--plan',str(script),'--rate','60',
            '--cache',args.tag],cwd=ROOT,check=True,env=dict(os.environ,NIGHT_WIDTH=str(args.width),
            NIGHT_HEIGHT=str(args.width*9//16)))


if __name__=='__main__':main()
