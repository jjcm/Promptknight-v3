"""Measure the visible surface of both hind paws against the actual fitted cushion.
Positive gap is daylight. Negative is compression. Units are cm.
"""
import argparse
import csv
import json
from collections import defaultdict
from pathlib import Path
import numpy as np
from scipy.ndimage import map_coordinates
from edge_lighting import chunks
from skin_motion import Skin, SAVED

def pillow(model,rate=8):
    """Upper envelope of the pan mesh, sampled every 1/rate cm."""
    _,_,_,_,v,faces=list(chunks(model))[6]
    assert len(faces)==566
    uvw=v[:,:3].astype(float)
    origin=np.floor(uvw.min(0)[:2])-1.
    uvw[:,:2]=(uvw[:,:2]-origin)*rate
    h=np.full(np.ceil(uvw.max(0)[:2]).astype(int)+1+rate,-99.)
    for a,b,c in uvw[faces]:
        p=b-a
        q=c-a
        denom=p[0]*q[1]-p[1]*q[0]
        if abs(denom)<1.e-8:continue
        x,y=np.ceil(np.minimum(np.minimum(a,b),c)[:2]-1.e-6).astype(int)
        w,t=np.floor(np.maximum(np.maximum(a,b),c)[:2]+1.e-6).astype(int)+1
        u,d=np.ogrid[x:w,y:t]
        s=((u-a[0])*q[1]-(d-a[1])*q[0])/denom
        l=((d-a[1])*p[0]-(u-a[0])*p[1])/denom
        z=np.where((s>=-1.e-6)&(l>=-1.e-6)&(s+l<=1.000001),a[2]+s*p[2]+l*q[2],-99.)
        h[x:w,y:t]=np.maximum(h[x:w,y:t],z)
    def top(xy):
        p=np.moveaxis((xy-origin)*rate,-1,0)
        return map_coordinates(h,p,order=1,cval=-99.)
    return top

def trace(tag,model='rider321bm7_buggy',step=1,rate=8):
    top=pillow(model,rate)
    sample=defaultdict(list)
    with (SAVED.parent/(tag+'-cabin.csv')).open() as f:
        for row in csv.DictReader(f):
            if row['kind']=='quadruped':sample[row['skin']].append(row)
    assert sample
    stats={}
    for key,rows in sample.items():
        skin=Skin(tag,key)
        assert skin.frames==len(rows)
        runner=float(rows[0]['runner'])
        scale=1.+float(rows[0]['pad'])/42.
        legs={}
        for name in ['backR','backL']:
            bone=skin.bones.index(name)
            ids=np.flatnonzero(skin.links[:,0]==bone)
            points=skin.points(ids,slice(None,None,step))+[-15.-runner,0.,4.]
            roof=40.+(top(points[...,:2])-40.)*scale
            gap=points[...,2]-roof
            best=np.min(gap,axis=1)
            drift=np.linalg.norm(skin.at[:,bone]-skin.at[0,bone],axis=-1)
            legs[name]=dict(min=round(float(best.min()),4),max=round(float(best.max()),4),
                minAt=int(best.argmin())*step,maxAt=int(best.argmax())*step,
                floatFrames=int((best>1.).sum()),sunkenFrames=int((best<-1.8).sum()),
                drift=round(float(drift.max()),5),vertices=len(ids),frames=len(best))
        print(key,*('%s: %.2f .. %.2f (%d floating / %d sunk) joint %.4f'%(b,d['min'],d['max'],d['floatFrames'],d['sunkenFrames'],d['drift']) for b,d in legs.items()),flush=True)
        stats[key]=legs
    return dict(tag=tag,model=model,spacingCm=1./rate,step=step,skins=stats)

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('tag')
    ap.add_argument('--model',default='rider321bm7_buggy')
    ap.add_argument('--rate',type=int,default=8)
    ap.add_argument('--step',type=int,default=1)
    ap.add_argument('--save',type=Path)
    args=ap.parse_args()
    result=trace(args.tag,args.model,args.step,args.rate)
    if args.save:args.save.write_text(json.dumps(result,indent=2)+'\n')
