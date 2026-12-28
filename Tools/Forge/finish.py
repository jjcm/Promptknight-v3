"""Seam-aware surface shading for a local TRELLIS.2 skin.

Split texture charts often meet along the cheek, away from a real crease.
Estimate the smooth limit normal on the geometric surface, then bring that
direction back to each chart. Preserve hard edges, thin leaves and lashes.
"""
import numpy as np
from scipy.sparse import coo_matrix

def unit(v):return v/np.maximum(np.linalg.norm(v,axis=-1,keepdims=True),1.e-11)
def dot(a,b):return np.sum(a*b,-1,keepdims=True)
def ease(x):
    s=np.clip(x,0,1)
    return s*s*(3-2*s)

def shading(m,amount=1.,spread=2):
    pos,n,vuv,tri=m['v'].astype(float),m['n'].astype(float),m['uv'].astype(float),m['f']
    xyz,uv=pos[tri],vuv[tri]
    edge=np.roll(xyz,-1,axis=1)-xyz
    u=unit(edge)
    corner=np.arccos(np.clip(dot(u,-np.roll(u,1,axis=1)),-1.,1.))
    # Triangles have their final engine winding. Discard collapsed faces.
    normal=unit(np.cross(-edge[:,2],edge[:,0]))
    small=np.linalg.norm(edge,axis=-1).mean(1)
    area=np.linalg.norm(np.cross(edge[:,0],edge[:,1]),axis=1)
    valid=(area>1.e-9)&(small>.0001)
    weight=corner*valid[:,None,None]
    fn=np.zeros_like(n)
    np.add.at(fn,tri,normal[:,None]*weight)
    ptr,idx=np.unique(pos.round(4),axis=0,return_inverse=True)
    idx=idx.reshape(-1)
    soft=np.zeros_like(ptr)
    np.add.at(soft,idx,fn)
    mean=unit(soft)
    start=unit(n)
    # Blur normals on smoothly connected triangles. Avoid averaging through
    # convex shoulder armor, silhouettes, and reversed interior faces.
    if spread:
        iv=idx[tri]
        pairs=np.column_stack([iv.ravel(),np.roll(iv,-1,axis=1).ravel()])
        i,j=pairs.T
        aligned=dot(mean[i],mean[j]).ravel()
        gain=ease((aligned-.64)/.31)
        adj=coo_matrix((gain,(i,j)),shape=(len(mean),)*2).tocsr()
        adj=adj+adj.T
        degree=np.maximum(1.,np.asarray(adj.sum(1)))
        saved=mean
        for _ in range(spread):
            mean=unit(.27*saved+.22*mean+.51*(adj@mean)/degree)
    shared=mean[idx]
    a=amount*ease((dot(start,shared)-.28)/.52)
    normals=unit(start*(1-a)+shared*a)
    # The primary UV derivative uses exactly the same corner weights as the
    # dense relief pass. Account for the final flipped texture V axis.
    da,db=edge[:,0],-edge[:,2]
    du,dv=uv[:,1]-uv[:,0],uv[:,2]-uv[:,0]
    sign=np.where(du[:,0:1]*dv[:,1:]-du[:,1:]*dv[:,0:1]<0.,-1.,1.)
    ts=unit(da*dv[:,1:]-db*du[:,1:])*sign
    bt=unit(db*du[:,0:1]-da*dv[:,0:1])*sign
    def combine(vec):
        total=np.zeros_like(n)
        np.add.at(total,tri,weight*vec[:,None])
        return total
    tangents=combine(ts)
    tangents-=normals*dot(tangents,normals)
    bad=(dot(tangents,tangents)<1e-10).ravel()
    if np.any(bad):
        side=np.eye(3)[np.abs(normals[bad]).argmin(1)]
        tangents[bad]=np.cross(normals[bad],side)
    tangents=unit(tangents)
    direction=np.where(dot(np.cross(normals,tangents),combine(bt))<0.,-1.,1.)
    assert np.min(dot(normals,normals))>.99
    return dict(m,n=normals.astype('f'),tan=np.column_stack([tangents,direction]).astype('f'))

def grain(image,boost=.66,gain=.21,scale=3.0):
    import cv2
    # Keep fine material relief but remove the broad facet normals recovered
    # from a voxel face, which fight the continuous normals on the final LOD.
    colors=image[:,:,:2].astype('f')-127.5
    blur=cv2.GaussianBlur(colors,(0,0),scale*image.shape[1]/2048.)
    relief=np.clip((colors-blur)*boost+gain*blur,-115.,115.)
    out=image.copy()
    out[:,:,:2]=np.rint(relief+127.5).astype('u1')
    return out

def profiles(a):
    hint=a.spec.get('prompt','').lower()
    metal=a.spec.get('metal',False) or any(x in hint for x in ('armor','metal','robot','steel','chrome','mech'))
    if metal:return 1.,1,.44,.091
    if a.kind=='quadruped':return .95,2,.61,.121
    if a.kind=='biped':return 1.,2,.293,.016
    return 1.,2,.366,.035

def prepare(a):
    if getattr(a,'_reconciled',False) or a.folder.parent.name=='Meshy':return
    amount,cycles,_,_=profiles(a)
    import eyecaps
    a._caps=eyecaps.locate(a)
    eyecaps.round_caps(a.surface(),a._caps)
    a.m=shading(a.surface(),amount,cycles)
    a.m['tex']=eyecaps.shade(a,a.m['tex'])
    if a.kind=='biped' and (a.folder/'felt.json').is_file():
        import json,visage
        report=json.loads((a.folder/'felt.json').read_text())
        if report.get('contour'):visage.harmonize(a.m,report['contour'])
    a._reconciled=True
