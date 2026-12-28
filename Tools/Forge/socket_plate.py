"""Separate the two sides of a mechanical shoulder after fitting.

The calibrated ring from armour.hinges is a geometric prerequisite. Keep the
painted source and every tracking index intact until the final export pass.
The shell, rotating trim, and inset bearing can then move independently.
"""
import json
import numpy as np
from scipy.ndimage import gaussian_filter1d

FIELDS=('v','n','uv','tan','joints','weights','bind_vital')
SAMPLES=80
HINGE_SHARE=.158


def ease(f):
    t=np.clip(f,0.,1.)
    return t*t*(3.-2.*t)


def unit(x):
    return x/np.maximum(1.e-12,np.linalg.norm(x,axis=-1,keepdims=True))


def orbit(a,h,v):
    forward,rise=h['plane']
    axis=unit(np.array([forward,1.,-rise]))
    up=unit(np.cross([1.,0.,0.],axis))
    offset=v.astype(float).copy()
    offset[:,1]=np.abs(offset[:,1])
    center=a.at('shoulderR')
    offset-=center
    offset/=h['radius']
    radial=offset-(offset@axis)[:,None]*axis
    radius=np.linalg.norm(radial,axis=1)
    angle=np.arctan2(offset@up,offset[:,0])
    return axis,up,radial,offset@axis,radius,angle


def profile(chassis,axial,radius,azimuth,angles):
    # Trace the inner silhouette in the fitted ring plane. Its upper part
    # is nearly circular, while the skirt often extends down the rib cage.
    points=chassis&(radius<1.85)&(radius>.78)&(axial>-.712)&(axial<.04)
    span=[]
    for angle in angles:
        keep=points&(np.cos(azimuth-angle)>.991)
        if keep.sum()<4:return
        edge=np.percentile(radius[keep],4)
        front=keep&(radius<edge+.09)
        span.append([edge,np.percentile(axial[front],82)])
    aperture,depth=gaussian_filter1d(np.array(span).T,len(angles)*.018,axis=1,mode='wrap')
    if np.min(aperture)<.84 or np.max(aperture)>1.74:return
    if np.ptp(depth)>.59:return
    return aperture,depth


def owners(a):
    # Include twist joints and individual digits added by the animation
    # bake. A palm must stay on the arm side of a cut through its sleeve.
    roots={a.index[name] for name in ('shoulderR','shoulderL')}
    result=np.zeros(len(a.names),bool)
    for i in range(1,len(result)):
        result[i]=(i in roots or result[a.parent[i]])
    return result


def partition(a,m,ball):
    # Split charts only along the actual junction. Duplicating both the
    # geometry and the UV at a shared point keeps paint on its own panel.
    f=m['f']
    arm_mass=(owners(a)[m['joints']]*m['weights']).sum(1)
    sleeve=(arm_mass[f].sum(1)>1.5)&~ball[f].any(1)
    shell=np.zeros(len(ball),bool)
    shell[f[~sleeve]]=True
    shared=np.unique(f[sleeve][shell[f[sleeve]]])
    if len(shared)>1600 or sleeve.sum()<360:return
    lift=np.arange(len(ball))
    lift[shared]=np.arange(len(ball),len(ball)+len(shared))
    triangles=f.copy()
    triangles[sleeve]=lift[f[sleeve]]
    out=dict(m,f=triangles)
    for field in FIELDS:
        if field in m:out[field]=np.concatenate((m[field],m[field][shared]))
    arm=np.zeros(len(out['v']),bool)
    arm[triangles[sleeve]]=True
    return out,arm,np.r_[ball,ball[shared]],len(shared)


def rigid(a,m,h,arm,ball,axial,radial,rr,axis):
    v=m['v']
    y=v[:,1]
    z=v[:,2]
    size=h['radius']
    distance=np.hypot(rr,axial)
    # Draw torn triangles back under the inside lip without touching the
    # rivets on the rim or the outside of the arm.
    inner=ease((-.12-axial)/.118)*ease((1.85-rr)/.324)*arm
    slope=np.clip((rr-1.045)/.615,0.,1.)
    dz=np.maximum(0.,-.286+.078*slope-axial)
    ds=np.minimum(0.,.934-.18*slope-rr)/np.maximum(.08,rr)
    pull=dz[:,None]*axis+radial*ds[:,None]
    pull[:,1]*=np.sign(y)
    v+=size*pull*inner[:,None]

    weight=np.zeros((len(v),len(a.names)))
    np.add.at(weight,(np.arange(len(v))[:,None],m['joints']),m['weights'])
    from influences import face
    head=(m['weights']*face(a,m)).sum(1)>0
    if 'bind_vital' in m:head|=m['bind_vital']>0
    core=a.index['chest']
    for side,sign in (('L',-1.),('R',1.)):
        near=(y*sign>0)
        joint=a.index['shoulder'+side]
        center=a.p[joint]
        rows=near&ball
        ray=axis*[1.,sign,1.]
        v[rows]=center-ray*size*.36+m['n'][rows]*size*.94
        weight[rows]=0
        weight[rows,joint]=1.-HINGE_SHARE
        weight[rows,a.index['clavicle'+side]]=HINGE_SHARE
        # Keep the elbow transition. A short, stiff sleeve can still bend
        # below its trim, especially while the hand is under the receiver.
        for moving,bone in [(True,joint),(False,core)]:
            row=near&~ball&(arm==moving)&(distance<2.42)&~head
            amount=ease((2.42-distance[row])/.68)
            if moving:
                amount*=ease((z[row]-a.at('elbow'+side)[2]+.305*size)/(1.038*size))
            weight[row]*=1.-amount[:,None]
            weight[row,bone]+=amount
        inner=arm&near&~head
        # A trim ring straddles the seam. Carry a fraction of it with
        # the yoke as the upper arm rotates into a high ready position.
        carry=HINGE_SHARE*ease((1.463-distance[inner])/.328)*ease((.718-axial[inner])/.448)
        weight[inner]*=1.-carry[:,None]
        weight[inner,a.index['clavicle'+side]]+=carry

    # A very thin plated shell can have an inner and an outer wall. Any
    # twist between them reveals the dark inner wall through the paint.
    cap=a.aux['torso']['collar']+.48*size
    floor=a.aux['torso']['pit']
    shell=ease((z-floor)/size+1.)*ease((cap-z)/(.62*size))*(~arm&~ball)
    # At the collar even one percent of an eye or head joint can be
    # present on a painted plate. Carry the facial weights through and
    # rigidify the nonfacial part equally on the inner and outer walls.
    facial=np.zeros(len(a.names),bool)
    facial[a.index['head']]=True
    for i in range(1,len(a.names)):
        if facial[a.parent[i]]:facial[i]=True
    balance=weight[:,~facial].sum(1)
    weight[:,~facial]*=1.-shell[:,None]
    weight[:,core]+=shell*balance
    j=np.argsort(-weight,axis=-1,kind='stable')[:,:4]
    values=np.take_along_axis(weight,j,axis=1)
    # Do not reorder any unmodified hand, head or leg influences. Their
    # first index is also used for surface classification in the client.
    changed=(shell>0)|ball|((distance<2.42)&~head)
    m['joints'][changed]=j[changed]
    m['weights'][changed]=(values[changed]/values[changed].sum(1,keepdims=True))


def lathe(center,ray,up,sign,size,angles,channel,bone,stages,facing,closed=False):
    xyz=[]
    charts=[]
    ring=np.sin(angles[:,None])*up+np.cos(angles[:,None])*[1.,0.,0.]
    level=channel[0]+channel[1]*(.51+.22*np.cos(angles))
    for span,offset,u in stages:
        xyz.append(center+size*(ring*np.asarray(span).reshape(-1,1)+ray*np.asarray(offset).reshape(-1,1)))
        charts.append(np.column_stack([np.full(len(angles),u),level]))
    xyz=np.asarray(xyz)
    tangent=unit(np.roll(xyz,-1,axis=1)-np.roll(xyz,1,axis=1))
    normal=unit(np.cross(tangent,np.gradient(xyz,axis=0))*sign*facing)
    p=np.arange(xyz[:,:,0].size).reshape(-1,len(angles))
    q=np.roll(p,-1,axis=1)
    f=np.vstack([np.stack([p[:-1],q[:-1],p[1:]],axis=-1),
                 np.stack([p[1:],q[:-1],q[1:]],axis=-1)]).reshape(-1,3)
    v,n,t,uv=xyz.reshape(-1,3),normal.reshape(-1,3),tangent.reshape(-1,3),np.vstack(charts)
    if closed:
        f=np.vstack([f,np.column_stack([np.full(len(angles),len(v)),q[0],p[0]])])
        v=np.vstack([v,xyz[0].mean(0)])
        n=np.vstack([n,ray*facing])
        t=np.vstack([t,tangent[0,0]])
        uv=np.vstack([uv,charts[0].mean(0)])
    if sign*facing>0:f=f[:,::-1]
    count=len(v)
    return dict(v=v,n=n,uv=uv,f=f,tan=np.column_stack([t,np.ones(count)]),
                joints=np.tile([bone,0,0,0],(count,1)),weights=np.tile([1.,0.,0.,0.],(count,1)),
                bind_vital=np.zeros(count))


def caps(a,h,strip,axis,up,angles,aperture,depth):
    size=h['radius']
    # First turn the dish on the torso and then a separate seat under the
    # white trim. The narrow middle bearing follows clavicle protraction.
    plate=[(.04,-.355,.59),(.31,-.35,.581),(.37,-.37,.51),(.562,-.376,.46),
           (.664,-.353,.31),(.75,-.38,.239),(.82,-.412,.21),(.858,-.418,.10),
           (.89,-.4,.064),(.90,-.32,.15),(.91,-.251,.207),(.935,-.23,.25),
           (.962,-.241,.37),(.982,-.26,.40),
           (.887+aperture*.101,depth+.017,.426),(aperture+.052,depth+.089,.45),
           (aperture+.145,depth+.042,.487),(aperture+.156,depth-.223,.558),
           (aperture+.144,depth-.436,.621)]
    sleeve=[(.04,-.247,.24),(.48,-.32,.21),(.72,-.355,.31),(.80,-.387,.417),
            (.89,-.359,.44),(.931,-.308,.466),(.937,-.192,.41),(.933,-.13,.35),
            (.896,.002,.28),(.80,.14,.265)]
    collar=[(.641,-.344,.08),(.708,-.278,.15),(.754,-.16,.185),(.795,-.125,.223),
            (.828,-.127,.242),(.876,-.202,.303),(.89,-.266,.387),(.85,-.587,.414),(.74,-.825,.42)]
    for side,sign in (('L',-1.),('R',1.)):
        mirror=[1.,sign,1.]
        args=(a.at('shoulder'+side),axis*mirror,up*mirror,sign,size,angles,strip)
        yield lathe(*args,a.index['chest'],plate,1.,True)
        cuff=lathe(*args,a.index['shoulder'+side],sleeve,-1.,True)
        cuff['joints'][:,1]=a.index['clavicle'+side]
        cuff['weights'][:,:2]=[1.-HINGE_SHARE,HINGE_SHARE]
        yield cuff
        yield lathe(*args,a.index['clavicle'+side],collar,1.)


def elbows(a,m,h,strip):
    """Seat a small bearing inside a hollow mechanical elbow.

    Both cuffs must have a dense enclosing edge, so the radius follows the
    actual inside wall. Each ball follows the elbow pivot without pulling
    on the metal trim either side of the joint.
    """
    import trimesh
    measurements=[]
    for side in ('R','L'):
        b=a.at('elbow'+side)
        axis=unit(a.at('wrist'+side)-a.at('shoulder'+side))
        rest=m['v']-b
        distance=rest@axis
        radial=rest-distance[:,None]*axis
        span=np.linalg.norm(radial,axis=1)
        cross=unit(np.cross(axis,[1.,0.,0.]))
        along=np.cross(axis,cross)
        if abs(axis[0])>.69:return [],None
        for sign in (-1.,1.):
            r=h['radius']
            sel=(distance*sign>r*.08)&(distance*sign<r*.376)&(span<1.18*r)
            if sel.sum()<70:return [],None
            angle=np.arctan2(radial[sel]@cross,radial[sel]@along)
            bins=np.floor((angle+np.pi)*8/np.pi)
            if len(np.unique(bins))<15:return [],None
            sample=span[sel]
            measurements.append(np.percentile(sample,13))
    if np.ptp(measurements)>.197*h['radius']:return [],None
    size=float(np.min(measurements)*.928)
    if not .26*h['radius']<size<.82*h['radius']:return [],None
    result=[]
    sphere=trimesh.creation.icosphere(3,radius=1.)
    normal=np.asarray(sphere.vertices)
    count=len(normal)
    for side in ('R','L'):
        j=a.index['elbow'+side]
        axis=unit(a.at('wrist'+side)-a.at('shoulder'+side))
        tangent=np.cross(normal,axis)
        replace=np.linalg.norm(tangent,axis=1)<.01
        tangent[replace]=np.cross(normal[replace],[1.,0.,0.])
        uv=np.column_stack([.424+.363*(normal@axis),strip[0]+strip[1]*(.5+.194*normal[:,0])])
        result.append(dict(v=normal*size+a.p[j],n=normal,uv=uv,
            tan=np.column_stack([unit(tangent),np.ones(count)]),f=np.asarray(sphere.faces)[:,::-1],
            joints=np.tile([j,0,0,0],(count,1)),weights=np.tile([1.,0.,0.,0.],(count,1)),
            bind_vital=np.zeros(count)))
    return result,round(size,3)


def apply(a):
    h=a.aux.get('torso',{}).get('hinges')
    if not h or a.kind!='biped' or getattr(a,'_fitted_plate',False):return
    meta=a.folder/'undercoat.json'
    if not meta.is_file():return
    region=json.loads(meta.read_text()).get('bearing')
    if not region:return
    src=a.surface()
    uv=src['uv'][:,1]
    offset,height=np.array([region['offset'],region['height']])/len(src['tex'])
    ball=(uv>=offset)&(uv<offset+height)
    if ball.sum()<320 or not np.array_equal(ball[src['f']].all(1),ball[src['f']].any(1)):return
    # This pass belongs only to the measured, paired trim rings. Leave an
    # actor untouched if a later atlas transformation obscured the bearing.
    if len(src['v'])>249000 or len(src['f'])>285000:return
    result=partition(a,src,ball)
    if not result:return
    m,arm,ball,split=result
    axis,up,radial,t,rr,az=orbit(a,h,m['v'])
    if np.any(np.hypot(rr[ball],t[ball])>1.28):return
    theta=np.arange(SAMPLES)*(2.*np.pi/SAMPLES)
    samples=[]
    for sign in (1.,-1.):
        sel=m['v'][:,1]*sign>0
        if (ball&sel).sum()<100:return
        metric=profile(sel&~arm&~ball,t,rr,az,theta)
        if metric is None:return
        samples.append(metric)
    if np.max(np.abs(np.subtract(*samples)))>.32:return
    aperture,depth=np.mean(samples,axis=0)
    rigid(a,m,h,arm,ball,t,radial,rr,axis)
    seats,elbow_cm=elbows(a,m,h,(offset,height))
    parts=list(caps(a,h,(offset,height),axis,up,theta,aperture,depth))+seats
    starts=np.cumsum([len(m['v'])]+[len(p['v']) for p in parts])
    m['f']=np.concatenate([m['f']]+[p['f']+base for p,base in zip(parts,starts)]).astype(src['f'].dtype)
    for k in FIELDS:
        if k in m:m[k]=np.concatenate([m[k]]+[p[k].astype(m[k].dtype) for p in parts])
    assert np.all(np.isfinite(m['v'])) and np.max(np.abs(m['weights'].sum(1)-1.))<1.e-4
    assert m['f'].max()<len(m['v']) and np.min(np.linalg.norm(m['n'][-sum(len(p['v']) for p in parts):],axis=1))>.98
    a.m=m
    a._fitted_plate=True
    return dict(segments=SAMPLES,elbow_radius_cm=elbow_cm,radius_cm=round(h['radius'],3),observations=h['observations'],
                split_vertices=split,added_triangles=len(m['f'])-len(src['f']),
                paired_residual_cm=round(float(np.max(np.abs(np.subtract(*samples))))*h['radius'],3),
                limits=np.round(np.array([aperture.min(),aperture.max()])*h['radius'],3).tolist())
