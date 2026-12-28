"""Fit the approaching support tangent and compare surface samples to the original solved path."""
import argparse
from pathlib import Path
import json
import numpy as np
import approach,export,pose,test_touch

def check(key,limits,actions):
    src=Path('runs')/key/'cut'
    a=pose.Actor(json.load(open('assets/'+key+'/creature.json'))['bind'])
    assert a.kind=='radial'
    names=actions or [p.stem for p in sorted(src.glob('*.npz')) if np.load(p)['gun']>=0]
    report={}
    for strength in [None]+limits:
        data={}
        for name in names:
            c=export.load_clip(a,src,name)
            if strength is not None:
                for frame in c.poses:approach.solve(frame,a.aux['gripArms'][1],strength,True)
            x=test_touch.measure(a,c)['support']
            r=c.matrices()[1]
            step=np.degrees(np.arccos(np.clip(.5*((r[1:]*r[:-1]).sum((-2,-1))-1.),-1,1)))
            data[name]=[x['min_distance_cm']['min'],x['deep_cm2']['max'],x['min_distance_cm']['max'],
                        round(float(step.max()),3),x['contact_cm2']['min']]
        report[str(strength)]=data
        print('limit',strength,'deepest',min((x[0],n) for n,x in data.items()),'area',round(sum(x[1] for x in data.values()),3),
              'loose',max((x[2],n) for n,x in data.items() if not n.startswith('reload')),
              'turn',max((x[3],n) for n,x in data.items()),flush=True)
    return report

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('key')
    p.add_argument('--limits',nargs='+',type=float,default=[.57,.71,.82])
    p.add_argument('--actions',nargs='+')
    p.add_argument('--out',type=Path,required=True)
    cfg=p.parse_args()
    cfg.out.write_text(json.dumps(check(cfg.key,cfg.limits,cfg.actions),indent=2))
