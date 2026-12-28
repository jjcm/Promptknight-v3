"""Check the synthetic heavy ape and controls privately, without camera inference."""
from pathlib import Path
import argparse
import json
import sys

import numpy as np

HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE),str(HERE.parent/'Forge')]
import lining
import pose
import standing
import studio
import study


def source(path,name):
    req=json.loads((path/'request.json').read_bytes())
    if req!=dict(study.request(study.cases()[name]),rig='auto') or (path/'reference.jpg').exists():
        raise ValueError('Use only the archived text-only synthetic subject')
    return pose.Actor(path/'Binds/Local'/req['id'])


def painted(a,m,angle):
    h=a.h
    center=a.at('head')-[0.,0.,.052*h]
    im,z=studio.project(m,320,320,studio.camera(angle),h*.46/320.,160.,center=center,flat=True)
    r,g,b,q=im.astype(float).transpose(2,0,1)
    # This fixture has two golden eyes. Color is a separate probe for
    # this case only, never used to select eyes or gate a production fit.
    return int(((r>130)&(r>b*1.37)&(g>b*1.14)&(q>0)&(z<-.025*h)).sum())


def check(path,controls):
    a=source(path,'gorilla')
    folder=path/'Expressions'/a.key
    m=a.surface()
    eyes=lining.ocular(a,folder)
    if eyes is None:raise ValueError('Include the original paired animal sockets')
    view=lining.scan(a,m)
    if not lining.eligible(a,eyes,view):raise ValueError('No measured through-hole')
    q=lining.geometry(a,m,view,eyes)
    if q is None:raise ValueError('No conservative interior fit')
    after=lining.extend(a,m,q)
    if after is None or not lining.clear(a,m,after,eyes):raise ValueError('Eye visibly obstructed')
    if standing.separated(after['v'],after['f']):raise ValueError('Detached interior surface')
    for field in ('v','n','f','weights','joints','uv','tex'):
        if not np.array_equal(m[field],after[field][:len(m[field])]):raise ValueError('Changed original geometry')
    repaired=lining.scan(a,after)
    poses=[pose.sample(a,i*.19,g=(i%6)-1,aim=i%2,crouch=(i//3)%2,speed=(i%3)*.81,pitch=(i%4-1.5)*.23)
           for i in range(18)]
    preset=lining.strain(a,q,{0:{'poses':poses}})
    if not preset:raise ValueError('Unsafe movement')
    arcs=[130,150,160,170,180,190,200,210,230]
    before=[painted(a,m,angle) for angle in arcs]
    now=[painted(a,after,angle) for angle in arcs]
    if sum(now)>.15*sum(before) or sum(now[1:-1]) or repaired[5].sum()>.2*view[5].sum():
        raise ValueError('Large rear exposure')
    checks={}
    for label,path in controls:
        if label not in ('chicken','fridge','penguin','wizard','centaur','grandma','mushroom'):
            raise ValueError('Unknown control')
        other=source(path,label)
        # Stress even an actor with no sockets by assuming the exact eye
        # positions that triggered repair on the original. Projection alone
        # should rule these out even without the body and material gates.
        control=lining.scan(other,other.surface())
        if lining.eligible(other,eyes,control):raise ValueError('Spurious lining on control')
        checks.setdefault(label,[]).append(int(control[5].sum()))
    if len(checks)<3:raise ValueError('Use three distinct control subjects')
    return dict(study=study.STUDY,width=320,height=320,probe='Neutral rear projection and 18 synthetic poses',
                holes_before=int(view[4].sum()),holes_after=int(repaired[4].sum()),through_before=int(view[5].sum()),
                through_after=int(repaired[5].sum()),front_apertures=10,angles_deg=arcs,
                distant_gold_before=before,distant_gold_after=now,interior=preset,
                control_through_pixels=checks,false_corrections=0)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('gorilla',type=Path)
    p.add_argument('--control',nargs=2,action='append',metavar=('CASE','FIT'),required=True)
    args=p.parse_args()
    result=check(args.gorilla,[(k,Path(path)) for k,path in args.control])
    print(json.dumps(result,indent=2,allow_nan=False))
