"""Probe the actual cooked landscape along a normal to a biome boundary.
Mirrors the two triangles per cell in NightReach::Climate. Distances in m.
"""
import math
import numpy as np
from shoreline import CELL, HALF, TITLES


def sample(land,xy):
    uv=np.clip((xy+HALF)/CELL,0,len(land)-1)
    x,y=np.minimum(uv.astype(int),len(land)-2).T
    dx,dy=uv.T-[x,y]
    right=dx>dy
    ab=np.abs(dx-dy)
    ac=np.minimum(dx,dy)
    a,b,c=land[y,x],land[y+~right,x+right],land[y+1,x+1]
    def interp(field):
        u,v,w=[q[field].astype(float) for q in (a,b,c)]
        return u+(v-u)*ab[:,None]+(w-u)*ac[:,None] if u.ndim==2 else u+(v-u)*ab+(w-u)*ac
    weights=interp('w')
    total=weights.sum(1)
    assert (total>0).all()
    return weights/total[:,None],np.floor(interp('colour')[:,:3]+.5).astype(int),interp('z')*.01


def cross(land,entry,pair):
    yaw=math.radians(entry['yaw'])
    delta=np.array([math.cos(yaw),math.sin(yaw)])
    start=np.array(entry['worldM'])
    lines=np.arange(-240,241)
    xy=start[None]+lines[:,None]*delta
    weights,colors,z=sample(land,xy)
    a,b=pair
    assert abs(weights[240,a]-weights[240,b])<.11
    assert min(weights[240,a],weights[240,b])>.25
    first=(lines<0)&(weights[:,a]>.90)&(z>.32)
    last=(lines>0)&(weights[:,b]>.90)&(z>.32)
    width=int(lines[last][0]-lines[first][-1]) if first.any() and last.any() else None
    step=abs(np.diff(weights,axis=0)).max()
    assert step<.035,(entry['edge'],step)
    # Store every fourth metre, including both ends and the centre.
    # Use largest remainders to avoid displaying a total of 99 or 101 percent.
    track=[]
    for w,col,h in zip(weights[::4],colors[::4],z[::4]):
        units=(w*100).astype(int)
        units[np.argsort(units-w*100)[:100-units.sum()]]+=1
        assert sum(units)==100
        track.append(['%02x%02x%02x'%tuple(col),round(h,2),*(int(v) for v in units)])
    return dict(width=width,track=track,step=round(float(step),5),angle=entry['yaw'])


if __name__=='__main__':
    import json
    from shoreline import ROOT,atlas
    _,land=atlas(ROOT/'Content/Archipelago/Lantern.pni')
    for entry in json.loads((ROOT/'Saved/Reach/Shore/shore.json').read_text())['transitions']:
        data=cross(land,entry,[i for i,n in enumerate(TITLES) if n in entry['edge']])
        print(entry['edge'],entry['width10to90M'],data['width'],data['step'],data['track'][60][0])
