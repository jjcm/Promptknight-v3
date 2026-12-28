"""Measure real steering and pan contact on skinned poses from cabin_sweep."""
import argparse
from collections import defaultdict
import csv
import json
from pathlib import Path
import numpy as np
from scipy.spatial.transform import Rotation
from cabin_sweep import Surface, selftest, Skin, SAVED
from edge_lighting import chunks

# Subtract the hip offset (FNightSeatProbe) so the wheel and FNightRig
# vertices are in the same space. Positive Y is the driver's right.
shift=np.array([15.,0.,-4.])
hub=shift+[40.,0.,122.]
column=np.array([-.891,0.,.454])
column/=np.linalg.norm(column)

def driver(tag,key,entries,geometry,step=1):
    s=Skin(tag,key)
    v=s.p
    for prop,kind in [('p','d'),('links','B'),('weights','d'),('spin','d'),('off','d')]:
        setattr(s,prop,np.ascontiguousarray(getattr(s,prop),dtype=kind))
    a=Surface(s.tri,v)
    assert len(entries)==s.frames
    f=entries[0]
    at=float(f['runner'])
    pad=float(f['pad'])
    fold=int(f['folded'])
    seat=shift+[at,0.,0.]
    wheelf,wp=geometry[5]
    rim=Surface(wheelf,wp)
    panf,base=geometry[6]
    base=base.copy()
    base[:,2]=40+(base[:,2]-40)*(1.+pad/42.)
    pan=Surface(panf,base)
    backf,shell=geometry[7]
    back=Surface(backf,shell)
    keys=['wheel','cushion','back']
    surfaces=[rim,pan,back]
    offsets=[hub,seat,seat+[-float(f['recess']),0.,.6*pad]]
    # A face's principal link is the dominant joint of the first corner.
    labels=s.links[s.tri[:,0],0]
    facts=[np.zeros((s.frames,len(s.bones))) for _ in keys]
    for i in range(0,s.frames,step):
        a.skin(s,i)
        rotation=Rotation.from_rotvec(np.deg2rad(34.*float(entries[i]['turn']))*column)
        rim.pose(rotation.apply(wp))
        for j,surface in enumerate(surfaces):
            if j==2 and fold:continue
            values=a.cuts(surface,offsets[j])
            cross=np.flatnonzero(values)
            facts[j][i]=np.bincount(labels[cross],weights=values[cross],minlength=len(s.bones))
    collect={}
    for label,hits in zip(keys,facts):
        by_bone={}
        for j,b in enumerate(s.bones):
            col=hits[:,j]
            if col.max()>.01:by_bone[b]=dict(maximum=round(float(col.max()),3),at=int(col.argmax()),frames=int((col>.01).sum()))
        collect[label]=by_bone
    return collect

def study(tag,model='rider321bm7_buggy',step=1,keys=None):
    selftest()
    measures=defaultdict(list)
    with (SAVED.parent/(tag+'-cabin.csv')).open() as f:
        for r in csv.DictReader(f):measures[r['skin']].append(r)
    geometry={i:(tri,v[:,:3].astype(float)) for i,_,_,_,v,tri in chunks(model)}
    assert [len(geometry[i][0]) for i in [5,6,7]]==[1552,566,664]
    summary={}
    for k in sorted(keys or measures):
        output=driver(tag,k,measures[k],geometry,step)
        summary[k]=output
        print(k,*(' '.join(b+' '+str(round(f['maximum'],1)) for b,f in row.items() if not b.startswith(('finger','palm','digit','wrist'))) + ' |' for row in output.values()),flush=True)
    return dict(tag=tag,step=step,model=model,sections=['wheel','cushion','back'],skins=summary)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('tag')
    p.add_argument('--step',type=int,default=1)
    p.add_argument('--keys',nargs='+')
    p.add_argument('--save',type=Path,required=True)
    args=p.parse_args()
    out=study(args.tag,step=args.step,keys=args.keys)
    args.save.write_text(json.dumps(out,indent=2)+'\n')
