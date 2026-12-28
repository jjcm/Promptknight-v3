"""Replay a finished cast and its original Sabin motion in an isolated study."""
import argparse
from pathlib import Path
import hashlib
import json
import sys
import numpy as np
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'Forge'))
from night_bundle import bundle
import hammer_seat as h


def read(name):
    src=Path('input')/(name+'.pns')
    geometry={}
    embedded=bytearray()
    label,n,bones,moves,_,_,_=bundle(src,mesh=geometry,swing=embedded)
    a=h.Surface(*zip(*bones),geometry['points'],geometry['joints'],geometry['weights'])
    if embedded:packet=bytes(embedded)
    else:packet=(Path('strikes')/(name+'.pnm')).read_bytes()
    grips={}
    for k in ('aim_pistol','aim_smg','aim_rifle','aim_shotgun','aim_sniper'):
        samples=moves[k][3]
        x=samples[len(samples)//2]
        q=h.turn(np.frombuffer(x,dtype='<i2',offset=12,count=len(bones)*4).reshape(len(bones),4))
        at=np.frombuffer(x,dtype='<f4',count=3,offset=-24+len(x)).astype(float)
        root=np.frombuffer(x,dtype='<f4',count=3,offset=0).astype(float)
        orient=h.turn(np.frombuffer(x,dtype='<i2',count=4,offset=len(x)-12))
        scale=float(np.frombuffer(x,dtype='<f4',count=1,offset=len(x)-4)[0])
        grips[k]=(q,at-root,orient,scale)
    return a,packet,grips,hashlib.sha256(src.read_bytes()).hexdigest()


def probe(a,packet,grips):
    m=h.Motion(a,packet)
    d={}
    for s in 'RL':
        hand=h.Palm(a,s)
        if not any(j in m.mask for j in hand.digits):
            m.local[:,hand.digits]=grips['aim_pistol'][0][hand.digits]
        d[s]=hand.measure(m)
    return d


def main():
    p=argparse.ArgumentParser()
    p.add_argument('names',nargs='*')
    p.add_argument('--output',type=Path,required=True)
    p.add_argument('--correct',action='store_true')
    args=p.parse_args()
    out=args.output
    out.mkdir(exist_ok=True,parents=True)
    for name in args.names or sorted(q.stem for q in Path('input').glob('*.pns')):
        a,packet,grips,source=read(name)
        meta=dict(skin=name,source=source,performance=hashlib.sha256(packet).hexdigest())
        if args.correct:
            packet,details=h.fit(a,packet,grips)
            meta.update(details=details,refit=hashlib.sha256(packet).hexdigest())
            (out/(name+'.pnm')).write_bytes(packet)
        meta['hands']=report=probe(a,packet,grips)
        (out/(name+'.json')).write_text(json.dumps(meta,allow_nan=False,indent=2)+'\n')
        print(name.removeprefix('guest_'),*(('%+.2f %d %.1f %.1f%%'%(v['worst_cm'],v['empty'],v['mean_sectors'],100*v['peak_overlap_fraction']))for v in report.values()),flush=True)


if __name__=='__main__':main()
