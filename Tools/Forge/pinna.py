"""Find two raised ears in the skull's own frame, independent of body yaw."""
import numpy as np

def measure(v,h,head):
    v=np.asarray(v,float)
    pts=v[(v[:,0]>head[0]-.25*h)&(v[:,2]>h*.946)]
    if len(pts)<24:return
    c=np.stack([np.median(x[:,:2],0) for x in np.array_split(pts[np.argsort(pts[:,1])],2)])
    for _ in range(8):
        g=np.linalg.norm(c[None]-pts[:,None,:2],axis=2).argmin(1)
        groups=[pts[g==i] for i in (0,1)]
        if min(map(len,groups))<9:return
        c=np.stack([np.median(x[x[:,2]>=np.quantile(x[:,2],.65),:2],0) for x in groups])
    d=np.linalg.norm(c[1]-c[0])
    if not .138*h<d<.66*h:return
    side=(c[1]-c[0])/d
    if side[1]<.40:return
    center=c.mean(0)
    if np.linalg.norm(center-np.asarray(head[:2]))>h*.185:return
    axis=np.array([side[1],-side[0]])
    along=(v[:,:2]-center)@axis
    across=(v[:,:2]-center)@side
    mask=(abs(along)<h*.148)&(abs(across)<d*.148)&(v[:,2]>.63*h)
    if np.count_nonzero(mask)<40:return
    cleft=np.quantile(v[mask,2],.996)
    tips=np.array([np.quantile(p[:,2],.97) for p in groups])
    if cleft>tips.min()-.033*h or cleft<.671*h:return
    # Trace the widening bases just above the brow. The outer and inner rims
    # turn about the same pivot, so take the middle of the shell extent.
    out=dict(direction=axis.tolist(),center=center.tolist(),span=d,cleft=cleft)
    for sign,k,y,z in zip((-1,1),'LR',c,tips):
        gate=(sign*across>d*.157)&(np.abs(along)<h*.127)
        part=gate&(v[:,2]>cleft-.004*h)&(v[:,2]<cleft+min((z-cleft)*.59,h*.038))
        if np.count_nonzero(part)<8:return
        b=np.stack([along[part],across[part]])
        x0,y0=np.quantile(b,[.09,.91],axis=1).mean(0)
        y0=sign*np.clip(sign*y0,.25*d,.55*d)
        p=center+x0*axis+y0*side
        out['ear'+k]=dict(base=np.r_[p,cleft-.023*h].tolist(),tip=np.r_[y,z].tolist())
    return out

def blend(model,v,names,h,smooth):
    """Fold old cheek weights into the skull and taper near the ear roots."""
    def ease(x):
        t=np.clip(x,0.,1.)
        return t*t*(3.-2.*t)
    offset=v[:,:2]-model['center']
    axis=np.asarray(model['direction'])
    along=offset@axis
    across=offset@np.array([-axis[1],axis[0]])
    skull=names.index('head')
    indices=[names.index('ear'+k) for k in 'LR']
    mass=smooth[:,skull]+smooth[:,indices].sum(1)
    for i,sign in zip(indices,(-1.,1.)):
        f=ease((v[:,2]-model['cleft']+.068*h)/(.103*h))
        f*=ease((sign*across/model['span']-.088)/.235)*ease((.161*h-np.abs(along))/(.083*h))
        smooth[:,i]=mass*f
    smooth[:,skull]=np.maximum(0.,mass-smooth[:,indices].sum(1))
    return smooth

def refine(key):
    """Correct an archived bind in a private edition, retaining every bone pivot."""
    import faceview,pose
    a=faceview.actor(key)
    m=dict(np.load(a.folder/'surface.npz'))
    feature=measure(m['v'],a.h,a.at('head'))
    if not feature:raise ValueError('No separate ear peaks')
    print(key,feature)
    size=len(m['v'])
    w=np.zeros((size,len(a.names)))
    np.add.at(w,(np.arange(size)[:,None],m['joints']),m['weights'])
    n=m['weights'].shape[1]
    blend(feature,m['v'],a.names,a.h,w)
    j=np.argsort(-w,axis=1,kind='stable')[:,:n]
    v=np.take_along_axis(w,j,axis=1)
    if v.sum(1).min()<.96:raise ValueError("Joint limit")
    m['joints']=j.astype(m['joints'].dtype)
    m['weights']=(v/v.sum(1,keepdims=True)).astype(m['weights'].dtype)
    np.savez(a.folder/'surface.npz',**m)
    faceview.write(a.folder/'ears.json',feature)
    for cache in ['body.bin','body.version','anchors.npz']:
        (a.folder/cache).unlink(missing_ok=True)
