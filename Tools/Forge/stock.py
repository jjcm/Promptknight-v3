"""Match the stock to the animated chest and upper sleeve.

Uses the skinned cross-section normal to the stock. A generous chest can
occlude a receiver long before the shoulder or the cheek gets near it.
Solve a smooth translation, carry both hands with the prop and redirect
the two upper arm chains. Clavicles can swing forward within reach.
"""
import numpy as np
from scipy.ndimage import gaussian_filter1d,maximum_filter1d
from pose import unit,axis,blendrot,I
from inspect_motion import vertices

def guard(a):
    if hasattr(a,'padded'):return a.padded
    bones=['pelvis','waist','chest','neck','clavicleR','shoulderR','clavicleL']
    m=a.surface()
    mask=np.isin(m['joints'][:,0],[a.index[x] for x in bones])
    v=m['v']
    mask&=(v[:,0]>a.at('chest')[0]-a.h*.082)
    mask&=(v[:,2]>a.at('pelvis')[2]-.064*a.h)
    mask&=(v[:,1]>-.126*a.h)
    part=np.flatnonzero(mask)
    order=part[np.argsort(-v[part,0])]
    # One facing sample per cell. Keep a small margin at the tip so
    # a sparse coat and a dense one have the same approximate clearance.
    cell=max(.641,.0076*a.h)
    cells=np.rint(v[order]/cell).astype(int)
    which=np.unique(cells,axis=0,return_index=True)[1]
    a.padded=order[which]
    return a.padded

def camera(clip,ids):
    p,r=clip.matrices()
    q=vertices(clip.actor,p,r,ids)
    g=np.stack([f.weapon for f in clip.poses])
    W=np.stack([f.weaponR for f in clip.poses])
    return np.einsum('nvi,nij->nvj',q-g[:,None],W)/clip.poses[0].weaponS

def points(clip):
    a=clip.actor
    p,r=clip.matrices()
    w=np.stack([f.weaponR for f in clip.poses])
    lengths=[];arms=[];reach=[]
    for k in 'RL':
        start=p[:,a.index['shoulder'+k]]
        d=p[:,a.index['wrist'+k]]-start
        vec=start-p[:,a.index['clavicle'+k]]
        arm=(a.length('elbow'+k)+a.length('wrist'+k))*.982
        lengths.append(arm)
        arms.append(np.einsum('ni,nij->nj',vec,w))
        reach.append(np.einsum('ni,nij->nj',d,w))
    scale=clip.poses[0].weaponS
    return np.stack(arms,1)/scale,np.array(lengths)/scale,np.stack(reach,1)/scale

def needed(q,g,dy=0.,dz=0.):
    x=q[:,:,0];y=q[:,:,1]-dy;z=q[:,:,2]-dz
    butt=(0.,17.,28.,30.,32.)[g]
    # A short continuous shoulder pad sits behind the leading piece of
    # the stock. Outside its edge taper the cost down, leaving room to
    # move the barrel past a raised shoulder.
    outside=np.hypot(np.maximum(0.,abs(y)-3.82),np.maximum(0.,abs(z-5.52)-7.38))
    pad=x+butt+1.81-.08*(z-5.2)-outside*3.2
    # Include the bottom of the grip, guard and the sight.
    rear=x+(10.2 if g else 6.1)
    edge=np.maximum(0.,abs(y)-4.06)+np.maximum(0.,abs(z-3.4)-13.3)
    val=rear-edge*3.06
    if g:val=np.maximum(val,pad)
    if g==4:
        scope=x+18.2-3.1*(np.maximum(0.,abs(y)-5.)+np.maximum(0.,abs(z-21.)-5.))
        val=np.maximum(val,scope)
    return val.max(1)

def propose(clip,allowance,tune=True):
    ids=guard(clip.actor)
    scale=clip.poses[0].weaponS
    g=clip.gun
    q=camera(clip,ids).astype('f')
    raw=np.minimum(48.,np.maximum(0.,needed(q,g)+allowance/scale))
    d=np.stack([raw,raw*0,raw*0],1)
    if not tune or raw.max()<3.5:return d*scale
    # Test nearby lateral and vertical lanes for a bulky plate or a
    # raised shoulder. Favor keeping the original camera trajectory.
    c,l,r=points(clip)
    lengths=np.linalg.norm(c,axis=-1)
    def loss(x):
        y=r+x[:,None]
        norm=np.linalg.norm(y,axis=2)
        cs=(c*y).sum(2)/(lengths*np.maximum(.1,norm))
        # Estimate the available protraction on the two chains.
        spare=lengths*(np.sqrt(np.clip(1.-cs**2,0.,1.))*.4-.112*cs)
        extra=np.maximum(0.,norm-l-np.maximum(spare,0.))
        return (x*x@[1.,1.24,1.48])+2.86*(extra**2).sum(1)
    losslist=[loss(d)]
    candidates=[d]
    for y,z in ((3.,0.),(6.4,0.),(11.6,0.),(0.,3.75),(0.,7.4),(6.,5.1),(-3.6,0.),(-6.6,0.),(0.,-4.8)):
        x=np.maximum(0.,needed(q,g,y,z)+allowance/scale)
        option=np.column_stack([x,np.full_like(x,y),np.full_like(x,z)])
        losslist.append(loss(option));candidates.append(option)
    scores=np.stack(losslist)
    scores-=scores.min(0)
    weights=np.exp(-scores/(4.+raw*.712))
    weights/=weights.sum(0)
    return np.einsum('fc,fci->ci',weights,np.stack(candidates))*scale

def swing(f,goal):
    a=f.a
    joins=[]
    # The palm, wrist, magazine and weapon translate together.
    for side in 'RL':
        c,s,e,w,h=(name+side for name in ['clavicle','shoulder','elbow','wrist','palm'])
        arm=f.at(e)-f.at(s)
        reach=f.at(w)-f.at(s)
        pole=arm-unit(reach)*np.dot(unit(reach),arm)
        d=f.at(w)-f.weapon
        L=(a.length(e)+a.length(w))*.983
        hit=goal+d
        pad=f.at(s)-f.at(c)
        gap=hit-f.at(s)
        deficit=np.linalg.norm(gap)-L
        if deficit>-6.5:
            smooth=1.12*np.logaddexp(0.,(deficit+.44)/1.12)
            theta=np.arccos(np.clip(unit(pad)@unit(gap),-1.,1.))
            # When the support arm passes across the front of a broad
            # chest, let its socket lead a little further round the shell.
            cap=.881 if side=='L' else .694
            alpha=cap*np.tanh(1.49*smooth/(cap*np.linalg.norm(pad)))
            prop=blendrot(I,axis(pad,gap),min(.881,alpha/max(.0001,theta)))
            f.point(c,prop@f.rot(c))
            f.pos(s)
        joins.append((s,e,w,h,pole,d,L))
    # Project onto the common reachable volume before either elbow moves.
    pivot=goal.copy()
    for _ in range(6):
        for s,e,w,h,pole,d,L in reversed(joins):
            v=pivot+d-f.at(s)
            pivot-=unit(v)*max(0.,np.linalg.norm(v)-L)
    for s,e,w,h,pole,d,L in joins:
        hand=f.rot(w).copy();fore=f.rot(e).copy()
        old=f.at(w)-f.at(e)
        f.ik(s,e,w,pivot+d,pole,f.rot(s))
        f.point(e,axis(old,f.at(w)-f.at(e))@fore)
        f.point(w,hand)
        f.pos(h)
    f.weapon=pivot

def fit(clip,passes=2):
    if clip.actor.kind!='biped' or clip.gun<0:return
    if len(guard(clip.actor))<8:return
    aim=clip.name.startswith(('aim_','fire_'))
    loop=clip.loop
    mode='wrap' if loop else 'nearest'
    hz=(len(clip.poses)-int(loop))/clip.duration
    blur=max(.81,hz*(.027 if aim else .043))
    allowance=-.157 if aim and clip.gun else .735
    original=clip.matrices()
    orig_pos=np.stack([f.weapon for f in clip.poses])
    orient=np.stack([f.weaponR for f in clip.poses])
    demand=orig_pos*0.
    for j in range(passes):
        value=propose(clip,allowance,j==0)
        if np.max(abs(value))<.12:break
        # A small anticipation window prepares clearance before a rapid
        # turn. Filter relative to the prop so the filmed roll is unchanged.
        peak=maximum_filter1d(value[:,0],2*int(round(blur))+1,mode=mode)
        value[:,0]+=(peak-value[:,0])*.68
        demand+=gaussian_filter1d(value,blur,axis=0,mode=mode)
        length=np.linalg.norm(demand,axis=1)
        demand*=np.minimum(1.,51./np.maximum(.01,length[:,None]))
        targets=orig_pos+np.einsum('nij,nj->ni',orient,demand)
        for i,f in enumerate(clip.poses):
            if j:
                f.p=original[0][i].copy()
                f.r=original[1][i].copy()
                f.weapon=orig_pos[i].copy()
            if np.linalg.norm(demand[i])>.001:swing(f,targets[i])
    actual=np.stack([f.weapon for f in clip.poses])-orig_pos
    import turnout
    turnout.fit(clip)
    clip.meta['seat_clearance_cm']=np.round(np.percentile(np.linalg.norm(actual,axis=-1),[50,100]),3).tolist()
