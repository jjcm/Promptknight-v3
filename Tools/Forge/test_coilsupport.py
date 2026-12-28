"""Check the support gradient and measure all 14 sections on finished poses."""
from pathlib import Path
import sys,json,numpy as np
from pose import Actor
from coilsupport import Spine
from timing import matrices
from export import load_clip

def gradient(a,s,clip):
    p,r=clip.matrices()
    p,r=p[::23].astype(float),r[::23].astype(float)
    link=np.diff(p[:,s.bones],axis=1)
    axis=np.stack([link[:,:,1],-link[:,:,0],link[:,:,2]*0],2)
    axis/=np.maximum(1.e-6,np.linalg.norm(axis,axis=2,keepdims=True))
    low,pick=s.minimum(p,r)
    J=s.derivative(p,r,pick,axis)
    # The minimum can move to a different vertex. Compare the same
    # supporting point under a small global pitch on one link.
    q=s.j[s.ends,pick]
    v=s.v[s.ends,pick]
    w=s.w[s.ends,pick]
    error=[]
    def sample(i,t):
        rq=r.copy()
        pq=p.copy()
        if i:
            b=s.bones[i-1]
            rq[:,b]=matrices(axis[:,i-1]*t)@r[:,b]
        else:pq[:,0,2]+=t
        for j in range(1,len(a.p)):
            k=a.parent[j]
            pq[:,j]=pq[:,k]+rq[:,k]@a.rel[j]
        index=np.arange(len(p))[:,None,None]
        rz=rq[index,q,2,:]
        z=pq[index,q,2]+np.sum(rz*(v[:,:,None]-a.p[q]),axis=-1)
        z=np.sum(z*w,axis=-1)
        return z
    np.testing.assert_allclose(sample(0,0.),low,atol=.0001)
    for i in range(len(s.bones)):
        step=(sample(i,.00005)-sample(i,-.00005))/.0001
        error.append(np.max(np.abs(step-J[:,:,i])))
    assert np.max(error)<.00006
    return round(float(np.max(error)),8)

def report(k):
    folder=Path('runs')/k/'cut'
    a=Actor(Path('Binds/Local')/k)
    s=Spine(a)
    assert a.kind=='serpent'
    clips={}
    for src in sorted(folder.glob('*.npz')):
        if src.stem in ('jump','fall','glide'):continue
        clip=load_clip(a,folder,src.stem)
        p,r=clip.matrices()
        low,_=s.minimum(p,r)
        near=(low<=2.).sum(axis=1)
        link=np.abs(np.linalg.norm(np.diff(p[:,s.bones],axis=1),axis=2)-np.linalg.norm(s.links,axis=1))
        assert np.max(link)<.003
        clips[src.stem]=dict(samples=len(low),stations=len(s.zones),within_2cm=int(near.sum()),
              median_contacts=float(np.median(near)),median_gap_cm=round(float(np.median(low)),4),
              link_length_error_cm=round(float(np.max(link)),7))
    assert len(clips)==48
    total=sum(v['samples'] for v in clips.values())
    n=sum(v['within_2cm'] for v in clips.values())
    return dict(actor=k,gradient_max_cm_per_radian=gradient(a,s,load_clip(a,folder,'walk')),
                samples=total,stations=len(s.zones),near_percent=round(100.*n/(total*len(s.zones)),3),tracks=clips)

if __name__=='__main__':
    doc=report(sys.argv[1])
    print(json.dumps(doc,indent=2))
