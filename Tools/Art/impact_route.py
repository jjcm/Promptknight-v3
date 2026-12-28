"""Find clear approaches to real weak walls in the island collision export."""
import argparse
import csv
from math import atan2, degrees
from pathlib import Path

import numpy as np
from scipy.spatial import cKDTree


def approaches(source, seats=1):
    with source.open() as f:
        data = list(csv.DictReader(f))
    panels={int(r["index"]) for r in data if r["kind"]=="panel" and int(r["panel"])==0 and float(r["ax"])==160}
    boxes=[r for r in data if r["kind"]=="block"]
    def field(k):
        return np.array([float(r[k]) for r in boxes])
    x, y, z, a, b, h, qx, qy, qz, qw, owner=map(field,"x y z ax ay az bx by bz w panel".split())
    # Relative extent on each side of a travel corridor. The game
    # checks the road slope, destroyed panels and changing obstacles.
    angle=np.arctan2(2*(qx*qy+qz*qw),1-2*(qy*qy+qz*qz))
    xy=np.stack([x,y],axis=1)
    xaxis=np.stack([np.cos(angle),np.sin(angle)],axis=1)
    yaxis=np.stack([-xaxis[:,1],xaxis[:,0]],axis=1)
    tree=cKDTree(xy)
    seen=set()
    shoulder={1:100.,2:149.,4:158.}[seats]
    for i, panel in enumerate(owner.astype(int)):
        if panel not in panels or panel in seen or h[i]<105 or min(a[i],b[i])>37 or max(a[i],b[i])<shoulder+8:
            continue
        if abs(qx[i])+abs(qy[i])>.001:continue
        wall=xy[i]
        near=np.array(tree.query_ball_point(wall,5850.))
        floor=z[i]-h[i]+84.
        ids=near[(z[near]+h[near]>floor+36)&(z[near]-h[near]<floor+145)&(owner[near]!=panel)]
        for hand,sign in enumerate([1.,-1.]):
            out=sign*(xaxis[i] if a[i]<b[i] else yaxis[i])
            side=np.array([-out[1],out[0]])
            across=np.abs(xaxis[ids]@out)
            along=np.abs(yaxis[ids]@out)
            distance=(xy[ids]-wall)@out
            r=a[ids]*across+b[ids]*along
            near_edge=np.abs((xy[ids]-wall)@side)-a[ids]*along-b[ids]*across
            if ((distance+r>-385.) & (distance-r<4300.) & (near_edge<shoulder)).any():continue
            at=wall+out*3960
            yaw=degrees(atan2(-out[1],-out[0]))
            seen.add(panel)
            yield f"w{panel}b{hand},{at[0]:.2f},{at[1]:.2f},{yaw:.5f},4060,kiko,-10"
            break


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("survey",type=Path)
    p.add_argument("dest",type=Path)
    p.add_argument("--seats",choices=[1,2,4],type=int,default=1)
    p.add_argument("--limit",type=int,default=40)
    a=p.parse_args()
    found=list(approaches(a.survey,a.seats))
    print(len(found),'potential approaches')
    # Spread across all towns instead of depleting one house in a row.
    assert found
    chosen=np.linspace(0,len(found)-1,min(len(found),a.limit),dtype=int)
    a.dest.write_text(''.join(found[k]+'\n' for k in chosen))
