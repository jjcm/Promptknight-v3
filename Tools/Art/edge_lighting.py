"""Find likely faceting on low-angle bends in a -NightModelTrace snapshot.

Match whole edges within individual panels. Never assume every crease should be
smoothed. Intentional paint changes, facets, UV cuts and sharp features still
need visual inspection. Length is in centimetres. Units on the chart are local.
"""
from pathlib import Path
import argparse
import csv
import math
import mmap
import struct
import numpy as np
from scipy.spatial import cKDTree
from overlooks import plots,root

KINDS=['Timber','Masonry','Glass','Roof','Floor','Stair','Prop']


def chunks(tag):
    with (root/'Saved'/(tag+'.nmt')).open('rb') as file:
        raw=mmap.mmap(file.fileno(),0,access=mmap.ACCESS_READ)
        code,count=struct.unpack_from('<4sI',raw,0)
        assert code==b'NMT1'
        cur=8
        while cur<len(raw):
            panel=struct.unpack_from('<i',raw,cur)[0]
            if panel==-1:
                assert cur+4==len(raw)
                return
            panel,layer,role,n,m,x,y,z=struct.unpack_from('<5i3d',raw,cur)
            assert 0<=panel<count and n>0 and m>0 and m%3==0
            cur+=44
            v=np.frombuffer(raw,'<f4',n*12,cur).reshape(-1,12)
            cur+=n*48
            f=np.frombuffer(raw,'<i4',m,cur).reshape(-1,3)
            cur+=m*4
            assert f.min()>=0 and f.max()<len(v) and np.isfinite(v).all(),(tag,panel)
            yield panel,layer,role,np.array([x,y,z]),v,f
        raise ValueError('incomplete snapshot')


def norm(p):
    return np.sqrt(np.einsum('...i,...i->...',p,p))


def turn(a,b):
    return np.arccos(np.clip(np.einsum('...i,...i->...',a,b),-1,1))*180./math.pi


def seams(raw,f):
    p=raw[:,:3]
    normals=raw[:,3:6]
    ink=raw[:,6:9]
    # 0.01 cm coincidence, in each panel's own coordinate system.
    quant=np.rint(p*100.).astype(np.int64)
    quant-=quant.min(0)
    cap=quant.max(0)+1
    assert math.prod(list(map(int,cap)))<2**63
    packed=(quant[:,0]*cap[1]+quant[:,1])*cap[2]+quant[:,2]
    _,label=np.unique(packed,return_inverse=True)
    label=label.ravel()
    a=f.ravel()
    b=f[:,[1,2,0]].ravel()
    u,v=label[a],label[b]
    edge=np.minimum(u,v)*len(p)+np.maximum(u,v)
    order=edge.argsort()
    first=np.r_[0,np.flatnonzero(np.diff(edge[order]))+1,len(order)]
    pair=first[:-1][np.diff(first)==2]
    i,j=order[pair],order[pair+1]
    split=(u[i]==v[j])&(v[i]==u[j])&(v[i]!=u[i])&((a[i]!=b[j])|(b[i]!=a[j]))
    i,j=i[split],j[split]
    x,y,z=p[f.T]
    face=np.cross(y-x,z-x)
    area=norm(face)
    usable=(area[i//3]>.00001)&(area[j//3]>.00001)
    face/=np.maximum(area[:,None],1.e-10)
    phi=turn(face[i//3],face[j//3])
    keep=usable&(phi<39.9)
    i,j,phi=i[keep],j[keep],phi[keep]
    left=np.stack([a[i],b[i]],axis=1)
    right=np.stack([b[j],a[j]],axis=1)
    theta=turn(normals[left],normals[right]).max(axis=1)
    tint=(np.clip(ink,0.,1.)**(1./2.2))*255.
    delta=norm(tint[left]-tint[right]).mean(axis=1)
    length=norm(p[a[i]]-p[b[i]])
    center=.5*(p[a[i]]+p[b[i]])
    # Keep painting seams and bends separate. Guards against marking subtle
    # variations or huge deliberate color blocks as lost curved shading.
    bend=(theta>=6.)&(phi>=2.)&(delta<47.)
    bands=(phi>=1.5)&(delta>=8.)&(delta<47.)
    return length,center,phi,theta,delta,bend,bands,area


def summary(tag,kinds,sample=False):
    out=root/'Saved'/'QA'/(tag+'-model')
    out.mkdir(exist_ok=True,parents=True)
    land=list(plots())
    tree=cKDTree(np.asarray(land)[:,:2])
    totals={}
    npoints=0
    nfaces=0
    invalid=0
    near=0
    with (out/'Panels.csv').open('w')as main,(out/'Edges.csv').open('w')as detail:
        panels=csv.writer(main)
        edges=csv.writer(detail)
        metrics='panels vertices faces degenerate normal_breaks paint_breaks normal_cm paint_cm union_cm'.split()
        panels.writerow('panel cloth lot kind edition structure x y z'.split()+metrics[1:])
        edges.writerow('panel cloth lot kind edition a b z angle normal tint length bend band'.split())
        for panel,layer,role,anchor,raw,tri in chunks(tag):
            npoints+=len(raw)
            nfaces+=len(tri)
            size=norm(raw[:,3:6])
            invalid+=int(((size<.99)|(size>1.01)).sum())
            d,k=tree.query(anchor[:2])
            x,y,z,r,angle,kind,edition=land[k]
            if d>r*1.85:kind=edition=k=-1
            if kinds and kind not in kinds:continue
            if sample and kind<40:continue
            near+=1
            length,center,phi,theta,delta,bend,bands,area=seams(raw,tri)
            mask=bend|bands
            info=[1,len(raw),len(tri),int((area<1.e-6).sum()),int(bend.sum()),int(bands.sum()),
                  round(float(length[bend].sum()),3),round(float(length[bands].sum()),3),round(float(length[mask].sum()),3)]
            key=kind,edition if kind>=0 else -1
            if key not in totals:totals[key]=np.zeros(len(info))
            totals[key]+=info
            panels.writerow([panel,layer,k,kind,edition,KINDS[role%256],*np.round(anchor,2),*info[1:]])
            center=center+anchor-[x,y,z]
            a=np.cos(angle)*center[:,0]+np.sin(angle)*center[:,1]
            b=np.cos(angle)*center[:,1]-np.sin(angle)*center[:,0]
            for i in np.where(mask&(length>4.))[0]:
                edges.writerow([panel,layer,k,kind,edition,*(round(float(p[i]),3)for p in
                            (a,b,center[:,2],phi,theta,delta,length)),int(bend[i]),int(bands[i])])
    assert totals
    with (out/'Totals.csv').open('w')as dst:
        writer=csv.writer(dst)
        writer.writerow(['kind','edition',*metrics])
        for key,row in sorted(totals.items(),key=lambda p:-p[1][-1]):
            writer.writerow([*key,*row[:6].astype(int),*np.round(row[6:],1)])
    print(npoints,'vertices',nfaces,'faces',invalid,'nonunit normals',near,'sections',out)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('tag')
    p.add_argument('kinds',nargs='*',type=int)
    p.add_argument('--sample',action='store_true')
    a=p.parse_args()
    summary(a.tag,a.kinds,a.sample)
