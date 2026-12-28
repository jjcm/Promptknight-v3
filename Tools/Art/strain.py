"""Find long edges on the shipped, quantized game mesh across all actions."""
import argparse,json
from pathlib import Path
import numpy as np
from scipy.sparse import coo_matrix
from beats import unpack
from night_bundle import bundle
from palms import locate


def series(bones,tracks):
    history=[]
    labels=[]
    for key,track in sorted(tracks.items()):
        p,r,hz=unpack(bones,track)
        n=len(track[3])
        history.append(np.concatenate([r[:n],p[:n,:,:,None]],axis=3))
        labels.extend((key,i,float(i/hz)) for i in range(n))
    f=np.concatenate(history,axis=0)
    return np.ascontiguousarray(f.transpose(1,3,0,2).reshape(len(bones)*4,-1),'f'),labels


def check(path):
    m={}
    name,n,bones,tracks,*_=bundle(path,mesh=m)
    names,parents,rest=zip(*bones)
    v,f,j,w=(m[k] for k in ('points','triangles','joints','weights'))
    joint=j.astype('i')
    links=np.c_[f.ravel(),np.roll(f,1,axis=1).ravel()]
    edges=np.unique(np.sort(links,axis=1),axis=0).astype('i')
    # Equal skin weights on both ends imply at most unit extension.
    # The difference of two weighted rotations has norm at most two.
    eq=(joint[edges[:,0]]==joint[edges[:,1]]).all(1)&(w[edges[:,0]]==w[edges[:,1]]).all(1)
    matrix,labels=series(bones,tracks)
    points=np.concatenate([v[:,None]-np.asarray(rest)[joint],np.ones((*j.shape,1))],axis=2)
    data=points*w[:,:,None]
    idx=np.broadcast_to(np.arange(n)[:,None,None],data.shape)
    col=joint[:,:,None]*4+np.arange(4)
    coeff=coo_matrix((data.ravel(),(idx.ravel(),col.ravel())),shape=(n,len(bones)*4)).tocsr()
    i,t=edges[~eq].T
    delta=(coeff[i]-coeff[t]).astype('f')
    delta.eliminate_zeros()
    base=np.linalg.norm(v[i]-v[t],axis=1)
    peak=base.copy()
    where=np.zeros(len(i),'i')
    for lo in range(0,len(i),224):
        k=slice(lo,lo+224)
        diff=delta[k]@matrix
        p=diff.reshape(len(diff),len(labels),3)
        d=np.einsum('ijk,ijk->ij',p,p)
        peak[k]=np.sqrt(d.max(1))
        where[k]=d.argmax(1)
    extra=peak-base
    result=dict(skin=name,frames=len(labels),edges=len(edges),moving=len(i),
                counts={str(b):int((extra>b).sum()) for b in (.5,1,2,3,5,10,20)},worst=[])
    for x in np.argsort(-extra)[:64]:
        a,b=int(i[x]),int(t[x])
        action,frame,time=labels[where[x]]
        result['worst'].append(dict(extra_cm=round(float(extra[x]),4),at_rest=round(float(base[x]),3),
           link=[names[j[k,0]] for k in (a,b)],edge=[a,b],xyz=np.round(v[[a,b]].astype(float),3).tolist(),
           clip=action,frame=frame,time=round(time,4)))
    print(name,result['counts'],*[result['worst'][0][k] for k in ('extra_cm','clip','link')] if len(i) else [],flush=True)
    return result


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('dest',type=Path)
    p.add_argument('actors',nargs='+')
    args=p.parse_args()
    args.dest.mkdir(parents=True,exist_ok=True)
    for actor in args.actors:
        row=check(locate(actor))
        (args.dest/(actor+'.json')).write_text(json.dumps(row,indent=2)+'\n')
