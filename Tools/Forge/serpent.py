"""Fit the continuous spine of a legless character.

Find a path through the inside of the actual mesh. Project surface points
to arc length, not world X, so a curved raised neck doesn't stick to the
back where the two branches approach one another. Units are centimetres.
"""
from itertools import product
import numpy as np
from scipy import ndimage as ndi,sparse
from scipy.sparse.csgraph import dijkstra
from scipy.interpolate import CubicSpline

UP=5
BACK=13

def heading(v):
    xy=v[:,:2]
    direction=np.linalg.eigh(np.cov(xy.T))[1][:,-1]
    high=v[:,2]>v[:,2].max()-.203*np.ptp(v[:,2])
    if (xy[high].mean(0)-xy.mean(0))@direction<0.:direction=-direction
    return float(-np.arctan2(direction[1],direction[0]))

def spine(mesh,height):
    from carapace import shell
    origin,step,mask=shell(mesh['v']/height,mesh['f'])
    # The crown can have horns. Select the thickest raised cavity and
    # the furthest end of the abdomen, excluding detached decorations.
    labels,n=ndi.label(mask,np.ones((3,3,3)))
    largest=np.argmax(np.bincount(labels.ravel())[1:])+1
    mask=labels==largest
    thickness=ndi.distance_transform_edt(mask)
    cells=np.argwhere(mask)
    point=cells*step+origin
    width=thickness[tuple(cells.T)]*step
    x,y,z=point.T
    span=np.ptp(x)
    if span<.835:raise ValueError('Spread the serpent out behind its head')
    # Distance to the central axis must not penalize a head turned to one side.
    front=(x-x.min())/span
    head=width-.14*abs(z-.776)-.072*abs(front-.86)
    head[(front<.418)|(z<.498)]=-1
    start=np.argmax(head)
    if head[start]<.021:raise ValueError('No raised head')
    end=np.argmin(x+.11*z-1.6*width)
    lut=np.full(mask.shape,-1,dtype='i4')
    lut[tuple(cells.T)]=np.arange(len(cells))
    rows=[];cols=[];costs=[]
    for delta in product((-1,0,1),repeat=3):
        if delta<=(0,0,0):continue
        link=lut[tuple((cells+delta).T)]
        a=np.flatnonzero(link>=0).astype('i4')
        b=link[a]
        penalty=np.linalg.norm(delta)/(.021+width[a]+width[b])**1.82
        rows.append(a);cols.append(b);costs.append(penalty.astype('f'))
    graph=sparse.coo_matrix((np.concatenate(costs),(np.concatenate(rows),np.concatenate(cols))),shape=(len(point),)*2)
    dist,route=dijkstra(graph.tocsr(),indices=start,directed=False,return_predecessors=True)
    if not np.isfinite(dist[end]):raise ValueError('Disconnected tip')
    order=[int(end)]
    while order[-1]!=start:
        order.append(int(route[order[-1]]))
        if len(order)>650 or order[-1]<0:raise ValueError('Ambiguous centreline')
    p=point[order[::-1]]
    line=ndi.gaussian_filter1d(p,min(2.75,len(p)*.028),axis=0,mode='nearest')
    arc=np.r_[0.,np.cumsum(np.linalg.norm(np.diff(line,axis=0),axis=1))]
    potential=np.where(line[:,2]<max(.174,min(.285,line[:,2].min()+.114)))[0]
    split=arc[potential[0]] if len(potential) else .358*arc[-1]
    split=np.clip(split,.201*arc[-1],.546*arc[-1])
    q=np.r_[np.linspace(0.,split,UP+1,endpoint=False),np.linspace(split,arc[-1],BACK+1)]
    center=CubicSpline(arc,line,axis=0)(q)
    if np.min(np.linalg.norm(np.diff(center,axis=0),axis=1))<.018:raise ValueError('Knot in neck')
    return center*height,arc[-1]*height

def install(rig):
    h=rig.size[2]
    line,length=spine(rig.surface,h)
    fork=UP+1
    rig.add('pelvis',line[fork])
    parent='pelvis'
    for i in range(UP):
        name='chest' if i==1 else 'neck' if i==UP-1 else 'rise'+str(i)
        rig.add(name,line[fork-1-i],parent)
        parent=name
    rig.add('head',line[0],parent)
    parent='pelvis'
    for i in range(BACK):
        name='tail'+str(i)
        rig.add(name,line[fork+1+i],parent,link=i>0)
        parent=name
    rig.aux.update(arc_cm=float(length),stature=float(h),headZ=float(line[0,2]),
            snout=float(np.percentile(rig.v[:,0],99.6)-line[0,0]),
            anchor=[float(q) for q in line[fork]])

def weights(rig,pos):
    order=np.r_[np.arange(UP+1,-1,-1),np.arange(UP+2,len(rig.p))]
    line=rig.bind[order]
    closest=np.full(len(pos),np.inf)
    progress=np.zeros(len(pos))
    for j,(start,end) in enumerate(zip(line,line[1:])):
        d=end-start
        v=pos-start
        t=np.clip((v@d)/(d@d),0.,1.)
        residual=np.sum((v-t[:,None]*d)**2,axis=1)
        better=residual<closest
        progress[better]=j+t[better]
        closest=np.minimum(closest,residual)
    # Slightly broaden the cranial weights around the hood. The boundary
    # still follows the player-facing critical zone through a neck turn.
    slide=np.clip(progress-.36,0.,len(order)-1)
    slide=np.where(progress<2.,np.maximum(0.,progress*1.46-1.28),slide)
    values=np.exp(-.5*((slide[:,None]-np.arange(len(order)))/.749)**2)
    scores=np.zeros_like(values,dtype='f')
    scores[:,order]=values/values.sum(1,keepdims=True)
    return scores

def socket(p):
    a=p.a
    root=p.at('neck')
    # Sit below the eye line, including the height of a top-mounted
    # sight. On a flared neck span the fan before leaving the bracket.
    flare='hood' in a.meta.get('conversion',{})
    offset=np.array([.025*a.h,(.28 if flare else .23)*a.h+8.,
                     -(.207 if flare else .159)*a.h])
    return root+p.rot('neck')@offset

def calibration(p,t,idle=0.,speed=0.,air=0.,direction=0.,g=-1,crouch=0.,aim=1.,pitch=0.,kick=0.,reload=0.,**kw):
    from pose import rx,ry,rz,TAU
    from math import sin,cos
    a=p.a
    phase=TAU*t
    speed=min(1.9,speed)
    lateral=.05+.121*speed
    p.root(np.array([0.,.026*a.h*cos(phase),.169*air*a.h]),rz(.032*sin(phase)))
    for i in range(UP):
        label='chest' if i==1 else 'neck' if i==UP-1 else 'rise'+str(i)
        yaw=lateral*sin(phase+.51*i)
        lean=.062*cos(phase+.36*i)+.051*speed-.123*kick
        lean+=crouch*(.68 if i<2 else -.47)
        p.point(label,ry(lean)@rx(.095*sin(phase+.28*i)-.087*idle)@rz(yaw))
    p.point('head',rz(.123*sin(phase+2.1))@ry(.32*pitch-.145*kick+.076*idle))
    for i in range(BACK):
        p.point('tail'+str(i),rz(lateral*1.6*sin(phase-.538*i))@ry(.163*air*cos(phase-.27*i)))
    if g>=0:
        p.mount(g,socket(p)+[-3.8*kick,0.,0.],ry(pitch+.19*(1-aim)-.143*kick-.449*reload),np.clip(a.h/141.,.72,1.07))
    return p

def slither(clip,key):
    """Keep filmed lateral undulation and stabilize the rolling belly.

    The floor contact propagates along the body, so there are no pinned
    foot sockets. In flight keep the measured vertical wave as well.
    """
    from timing import vectors,matrices,polar,gaussian,GAITS
    import feet,envelope
    a=clip.actor
    p,r=clip.matrices()
    n=len(p)
    hz=n/clip.duration
    smooth=lambda x,t=.041:gaussian(x,max(.7,t*hz),clip.loop)
    air=key in ('jump','fall','glide','win')
    grounded=key not in ('jump','fall','glide')
    angle=vectors(polar(smooth(r)))
    # Smooth neighbouring tangent estimates before resampling. The
    # captured wave still travels in the original direction and phase.
    core=angle[:,0].copy()
    ca=np.array([.119,.113,.265]) if not air else np.array([.38,.39,.41])
    core=feet.softlimit(core,-ca,ca,ca*.33)
    back=ndi.gaussian_filter1d(angle[:,UP+2:],1.038,axis=1,mode='nearest')
    limits=np.array([.248,.42,.654]) if air else np.array([.075,.056,.634])
    back=feet.softlimit(back,-limits,limits,limits*.37)
    if not air:
        # On level ground the thin tail must not drift down from
        # integrating many noisy estimates of pitch.
        back[:,:,:2]-=back[:,:,:2].mean(1,keepdims=True)
        back[:,:,:2]*=.47
    angle[:,UP+2:]=back
    angle[:,0]=core
    head=ndi.gaussian_filter1d(angle[:,1:UP+2],.78,axis=1,mode='nearest')
    head=feet.softlimit(head,-.513,.513,.18)
    if key in ('crouch','crouch_walk','down'):
        # Preserve the recorded direction of the bend. Amplify a shallow
        # crouch only when this rig still carries the head near full height.
        low=p[:,a.index['head'],2]-p[:,0,2]
        amount=np.clip(low/(a.h*.72),0.,1.)
        if key=='down':amount*=np.linspace(0.,1.,n)**.86
        head[:,:2,1]+=.43*amount[:,None]
        head[:,2:UP,1]-=.28*amount[:,None]
    angle[:,1:UP+2]=head
    R=matrices(angle)
    loc=np.empty_like(p[:,0])
    delta=p[:,0]-np.median(p[:,0],axis=0)
    limit=a.h*np.array([.104,.127,.081 if air else .014])
    loc[:]=a.p[0]+smooth(limit*np.tanh(delta/limit))
    for j,row in enumerate(clip.poses):
        row.p[0]=loc[j];row.r=R[j];row.fk()
    if grounded:
        import coilsupport
        coilsupport.settle(clip,key)
    low=envelope.measure(clip)[:,2]
    # Arc height comes from the player's physical jump.
    target=.32+(.84*low if not grounded else 0.)
    dz=target-low
    adjust=-feet.smoother_min(-dz,max(1.13,hz*.031),clip.loop)
    for q,z in zip(clip.poses,adjust):q.p[:,2]+=z
    if key in GAITS:
        clip.stride=float(dict(walk=149,crouch_walk=119,run=215,sprint=274,left=143,right=143,reverse=134)[key])
    clip.meta.update(spine_cm=a.aux['arc_cm'],belly_min_cm=float((low+adjust).min()))
    return clip
