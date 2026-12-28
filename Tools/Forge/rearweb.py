"""Separate the mantle from an extra posterior tentacle in a radial sculpt.

A spatial wedge alone can contain both the tentacle and the underside of
a heavy mantle. Trace the branch within the surface, including UV splits,
and leave every face outside that branch at its original position.
"""
import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components


def ease(t):
    t=np.clip(t,0.,1.)
    return t*t*(3.-2.*t)


def islands(vertices,faces,mask):
    # TRELLIS duplicates vertices at atlas seams. Do not bridge two sheets
    # separated by even a thin gap.
    indices=np.flatnonzero(mask)
    if not len(indices):return np.full(len(vertices),-1,'i')
    _,weld=np.unique(np.round(vertices[indices],4),axis=0,return_inverse=True)
    weld=weld.ravel()
    ids=np.full(len(vertices),-1,'i')
    ids[indices]=weld
    left=ids[faces].ravel()
    right=np.roll(ids[faces],-1,axis=1).ravel()
    use=(left>=0)&(right>=0)
    rank=int(weld.max())+1
    g=coo_matrix((np.ones(np.sum(use),'b'),(left[use],right[use])),shape=(rank,rank))
    _,label=connected_components(g.tocsr(),directed=False)
    groups=np.full(len(vertices),-1,'i')
    groups[indices]=label[weld]
    return groups


def appendages(v,f,main,h):
    # Suckers can be separate pieces. Include the entire island or it
    # will either stretch or appear to float after a limb is retracted.
    from scipy.spatial import cKDTree

    groups=islands(v,f,np.ones(len(v),bool))
    body=groups==np.argmax(np.bincount(groups))
    if np.all(body):return main
    loose=~body
    dist,nearest=cKDTree(v[body]).query(v[loose])
    linked=main[body][nearest]&(dist<.051*h)
    support=np.bincount(groups[loose],weights=linked.astype(float),minlength=groups.max()+1)
    follow=support>=.46*np.bincount(groups,minlength=len(support))
    return main|(loose&follow[groups])


def branch(v,f,u,w,h):
    a=v@u
    b=np.abs(v@w)
    z=v[:,2]
    reach=np.quantile(np.linalg.norm(v[:,:2],axis=1),.999)
    candidates=[(depth*h,.545,.35) for depth in (.196,.213,.243,.267,.293,.314)]
    # Squat sculpts can have a broad web with hardly any neck. Find the
    # base just outside it, still inside the annulus used to count limbs.
    candidates.extend((depth*reach,.438,.425) for depth in (.273,.309,.332,.359,.379))
    for root,width,ceiling in candidates:
        keep=(a>root)&(b<np.maximum(width*a,.209*h))&(z<ceiling*h)
        low=keep&(z<.206*h)&(a>.60*reach)&(b<.265*a)
        if low.sum()<18:continue
        labels=islands(v,f,keep)
        mark=np.isin(labels,np.unique(labels[low]))
        if np.max(z[mark])>(ceiling-.024)*h:continue
        boundary=np.any(mark[f],axis=1)&~np.all(mark[f],axis=1)
        cap=np.unique(f[boundary])
        if len(cap) and a[cap].max()<root+.077*h and z[cap].max()<(ceiling-.065)*h:
            return appendages(v,f,mark,h),root
    raise ValueError("Extra arm could not be separated from the mantle")


def retract(v,f,u,w,h):
    a=v@u
    mark,root=branch(v,f,u,w,h)
    # Keep the base tangent. Taper the hidden shaft inside the web,
    # with a small non-zero derivative so normals remain well-defined.
    ell=np.maximum(0.,a[mark]-root)
    # A broad web can put the branch point almost at the contour
    # survey's inner radius. Leave room for the remaining tangent and
    # the change in measured reach when the longest arm is folded in.
    fan=np.quantile(np.linalg.norm(v[~mark,:2],axis=1),.999)
    room=.426*fan-root-.01*np.max(ell)
    if room<.015*h:raise ValueError("No safe depth behind the rear web")
    d=min(.062*h,room)
    squeeze=1.-.982*ease(ell/(.226*h))
    b=v[mark]@w
    disp=.99*d*np.tanh(ell/d)-.99*ell
    v[mark]+=u*disp[:,None]+w*(b*(np.sqrt(squeeze)-1.))[:,None]
    v[mark,2]+=(.105*h-v[mark,2])*(1.-squeeze)
    return mark,root/h


def dome(v,f,h):
    # A downward-pointed spur can form on the rear of the mantle where
    # the front drawing leaves depth ambiguous. Only intervene if the
    # stalk extends outside a broad ellipsoid behind the eye line.
    x,y,z=v.T
    neck=(z>.36*h)&(z<.72*h)
    if not np.any(neck):return np.zeros(len(x),bool)
    width=np.quantile(np.abs(y[neck]),.993)
    if not .242*h<width<.562*h:return np.zeros(len(x),bool)
    lower=(x<-.34*h)&(np.abs(y)<.26*h)&(z>.263*h)&(z<.505*h)
    if lower.sum()<34:return np.zeros(len(x),bool)
    extent=-np.quantile(x[lower],.001)
    if extent<max(.667*h,1.77*width):return np.zeros(len(x),bool)
    groups=islands(v,f,z>.197*h)
    mask=groups==np.bincount(groups[groups>=0]).argmax()
    if not np.any(mask&lower) or np.max(np.abs(y[mask&(z<.30*h)]),initial=0.)>.57*h:
        return np.zeros(len(x),bool)
    center=np.array([-.125*h,0.,.519*h])
    lens=np.array([1.093*width,width,.366*h])
    d=v-center
    size=np.linalg.norm(d/lens,axis=1)
    tail=np.maximum(0.,size-.902)
    rounded=.902+.150*np.tanh(tail/.150)
    strength=mask*ease((-x/h-.187)/.233)*ease((z/h-.21)/.053)*(1.-ease((z/h-.679)/.141))
    new=d*(1.-strength*np.maximum(size-rounded,0.)/np.maximum(1.e-7,size))[:,None]+center
    mark=np.linalg.norm(v-new,axis=1)>1.e-7
    v[mark]=new[mark]
    return mark


def normals(v,f,n,mask):
    a,b,c=v[f].transpose((1,0,2))
    face=np.cross(c-a,b-a)
    face/=np.linalg.norm(face,axis=1,keepdims=True).clip(1.e-10)
    _,weld=np.unique(np.round(v,4),axis=0,return_inverse=True)
    weld=weld.ravel()
    out=np.zeros_like(n)
    for i in range(3):np.add.at(out,weld[f[:,i]],face)
    out=out[weld]
    length=np.linalg.norm(out,axis=1)
    update=mask&(length>1.e-6)
    n[update]=out[update]/length[update,None]
