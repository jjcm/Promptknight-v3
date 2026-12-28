"""Transport the elbow across a busy shoulder without moving the grip."""
import numpy as np
from scipy.ndimage import gaussian_filter1d, minimum_filter1d
from scipy.spatial.transform import Rotation
from pose import unit,axis
from inspect_motion import vertices

def fairing(clip):
    """Filter excess twist around the arm axis in component space.

    Reproject to the same elbow circle. The world positions and rotations
    of the wrist, palm and prop remain on the shot's original curves.
    """
    import fair
    a=clip.actor
    hz=(len(clip.poses)-int(clip.loop))/clip.duration
    for side in 'RL':
        S,E,W=[a.index[b+side] for b in ['shoulder','elbow','wrist']]
        p,r=clip.matrices()
        v=r[:,[S,E]]
        speed=Rotation.from_matrix((v[1:]@v[:-1].transpose(0,1,3,2)).reshape(-1,3,3)).magnitude().max()*hz
        if speed<6.:continue
        scale=np.clip(.016+.012*(speed-6.)/5.,.016,.044)*hz
        turn=fair.fair(v,max(.72,scale),clip.loop)
        arm=p[:,W]-p[:,S]
        span=np.maximum(.05,np.linalg.norm(arm,axis=1))
        n=arm/span[:,None]
        rel=p[:,E]-p[:,S]
        axis0=n*np.sum(rel*n,axis=1)[:,None]
        radial=rel-axis0
        middle=np.einsum('fij,j->fi',turn[:,0],a.rel[E])
        elbow=middle-n*np.sum(middle*n,axis=1)[:,None]
        for i,f in enumerate(clip.poses):
            if np.linalg.norm(elbow[i])<.45:continue
            to=axis0[i]+unit(elbow[i])*np.linalg.norm(radial[i])
            f.r[S]=axis(turn[i,0]@a.rel[E],to)@turn[i,0]
            f.p[E]=p[i,S]+to
            f.r[E]=axis(turn[i,1]@a.rel[W],arm[i]-to)@turn[i,1]

def points(a):
    if hasattr(a,'_elbow'):return a._elbow
    m=a.surface()
    j=m['joints']
    w=m['weights']
    bend=np.isin(j,[a.index['shoulderR'],a.index['elbowR']])
    hands=np.isin(j,[a.index['wristR'],a.index['palmR']])
    ok=(np.sum(w*bend,1)>.3)&(np.sum(w*hands,1)<.49)
    which=np.flatnonzero(ok)
    step=max(.71,.0069*a.h)
    at=np.rint(m['v'][which]/step).astype(int)
    ids=which[np.unique(at,axis=0,return_index=True)[1]]
    a._elbow=ids
    return ids

def swivel(clip,ids):
    """Exact coefficients for linear blend skinning under a twist."""
    a=clip.actor
    S,E,W=[a.index[x+'R'] for x in ['shoulder','elbow','wrist']]
    p,r=clip.matrices()
    n=p[:,W]-p[:,S]
    n/=np.maximum(.01,np.linalg.norm(n,axis=1))[:,None]
    q=np.stack([f.weapon for f in clip.poses])
    R=np.stack([f.weaponR for f in clip.poses])
    m=a.surface()
    j=m['joints'][ids]
    w=m['weights'][ids]
    v=m['v'][ids]
    xyz=vertices(a,p,r,ids)
    scale=clip.poses[0].weaponS
    rotated=np.zeros_like(xyz)
    for i in (S,E):
        weight=(w*(j==i)).sum(1)
        rel=(v-a.p[i])@r[:,i].transpose(0,2,1)+(p[:,i]-p[:,S])[:,None]
        rotated+=rel*weight[None,:,None]
    normal=n[:,None].astype('f')
    parallel=normal*(rotated*normal).sum(-1,keepdims=True)
    cosine=rotated-parallel
    sine=np.cross(normal,rotated)
    local=lambda q:np.einsum('nvi,nij->nvj',q,R).astype('f')/scale
    return local(xyz-q[:,None]-cosine),local(cosine),local(sine),n

def clearance(grid,g):
    x,y,z=grid.transpose(2,0,1)
    L=(0,17,28,30,32)[g]
    y=np.abs(y)
    # Signed distance to conservative bounds of the end plate and comb.
    plate=np.maximum(np.maximum(abs(x+L-1.7-.093*(z-5.2))-3.55,abs(z-5.2)-7.2),y-3.79)
    comb=np.maximum(np.maximum(abs(x+L-8.2)-9.17,abs(z-8.69)-4.03),y-3.5)
    housing=np.maximum(np.maximum(abs(x+1.2)-9.26,abs(z-9.02)-6.67),y-4.)
    return np.minimum(np.minimum(plate,comb),housing).min(1)

def protract(clip,ids):
    """Lower the shoulder just enough to bend a cuff away from a long butt."""
    from pose import blendrot,I
    from stock import camera
    a=clip.actor
    c,s,e,w,h='clavicleR','shoulderR','elbowR','wristR','palmR'
    rows=clip.poses
    p,r=clip.matrices()
    reference=clearance(camera(clip,ids),clip.gun)
    if min(reference)>-.33:return
    hz=(len(rows)-int(clip.loop))/clip.duration
    mode='wrap' if clip.loop else 'nearest'
    span=max(1,int(.041*hz))
    pressure=minimum_filter1d(reference,span*2+1,mode=mode)
    angle=np.clip((.21-pressure)*clip.poses[0].weaponS*.163,0.,.352)
    angle=gaussian_filter1d(angle,max(.8,.044*hz),mode=mode)
    for i,f in enumerate(rows):
        if angle[i]<.001:continue
        old=f.at(e)-f.at(s)
        reach=f.at(w)-f.at(s)
        pole=old-unit(reach)*np.dot(unit(reach),old)
        pad=f.at(s)-f.at(c)
        axis1=unit(f.weaponR@np.array([1.,.03,-.741]))
        arc=np.arccos(np.clip(unit(pad)@axis1,-1.,1.))
        q=blendrot(I,axis(pad,axis1),min(.74,angle[i]/max(.001,arc)))
        target=f.at(w).copy()
        if np.linalg.norm(target-f.at(c)-q@pad) > (a.length(e)+a.length(w))*.992:continue
        fore=f.rot(e).copy()
        lower=target-f.at(e)
        hand=f.rot(w).copy()
        f.point(c,q@f.rot(c))
        f.pos(s)
        f.ik(s,e,w,target,pole,f.rot(s))
        f.point(e,axis(lower,f.at(w)-f.at(e))@fore)
        f.point(w,hand)
        f.pos(h)
    new=clearance(camera(clip,ids),clip.gun)
    loss=lambda x:np.linalg.norm(np.minimum(0.,x-.12))
    if loss(new)>.953*loss(reference):
        for i,f in enumerate(rows):f.p=p[i];f.r=r[i]
    else:
        clip.meta['shoulder_swing_deg']=round(float(max(angle))*57.29578,3)

def fit(clip):
    a=clip.actor
    fairing(clip)
    if clip.gun<=0:return
    ids=points(a)
    if len(ids)<9:return
    protract(clip,ids)
    xyz,cos,sin,n=swivel(clip,ids)
    count=len(n)
    hz=(count-int(clip.loop))/clip.duration
    mode='wrap' if clip.loop else 'nearest'
    angles=np.arange(-12,13)*.065
    def measure(t):return clearance(xyz+cos*np.cos(t)+sin*np.sin(t),clip.gun)
    contact=measure(0.)
    if min(contact)>=.18:return
    span=2*int(hz*.036)+1
    scores=np.stack([measure(x) for x in angles],1)
    risk=minimum_filter1d(scores,span,axis=0,mode=mode)
    soft=np.minimum(0.,.52*scores+.48*risk-.548)
    penalty=soft**2+angles[None,:]**2*1.174
    edges=(angles[:,None]-angles)**2*(.41*hz)**2
    prev=np.zeros(len(angles))
    path=[]
    domain=np.arange(count)
    if clip.loop:domain=np.arange(-count,2*count)%count
    for i in domain:
        cost=edges+prev
        best=cost.argmin(1)
        prev=cost[np.arange(len(cost)),best]+penalty[i]
        path.append(best)
    u=int(prev.argmin())
    step=[]
    for row in reversed(path):
        step.append(angles[u])
        u=row[u]
    t=np.array(step)[::-1]
    if clip.loop:t=t[count:2*count]
    t=gaussian_filter1d(t,max(.83,.0305*hz),mode=mode)
    D=Rotation.from_rotvec(n*t[:,None]).as_matrix()
    s,e=a.index['shoulderR'],a.index['elbowR']
    for i,f in enumerate(clip.poses):
        f.p[e]=f.p[s]+D[i]@(f.p[e]-f.p[s])
        f.r[s]=D[i]@f.r[s]
        f.r[e]=D[i]@f.r[e]
    result=measure(t.astype('f')[:,None,None])
    clip.meta['sleeve']=dict(arc_deg=round(float(max(abs(t))*57.29578),3),
                        before=round(float(min(contact)),3),after=round(float(min(result)),3))
