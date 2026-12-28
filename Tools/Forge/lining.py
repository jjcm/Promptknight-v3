"""Line deep openings in a fragmented, fur-covered nape.

A direct view from behind can see the eyes through the back of the head.
Keep the original surfaces, UVs, facial controls and bone order. Only add
interior triangles when both measured eye sockets and the rear projection
show that this is an actual through-hole. No new film or fit is needed.
"""
import json
from pathlib import Path
import numpy as np
from scipy import ndimage as ndi
import studio


def scan(a,m,n=320):
    h=a.h
    center=a.at('head').copy()
    center[1]=0.
    center[2]-=.052*h
    scale=h*.46/n
    _,depth=studio.project(m,n,n,studio.camera(180),scale,n*.5,center=center,flat=True)
    depth=depth/h
    y=(np.arange(n)+.5-n*.5)*scale/h
    z=-y
    # Both flanks must provide a rear surface. Require a central jump
    # reaching past the head centre, not an isolated fold or a seam.
    left=depth[:,(-.068<y)&(y<-.031)]
    right=depth[:,(.031<y)&(y<.068)]
    x0=np.sort(left,axis=1)[:,left.shape[1]//2]
    x1=np.sort(right,axis=1)[:,right.shape[1]//2]
    valid=((x0>.047)&(x1>.047)&(abs(np.maximum(x0,-1.)-np.maximum(x1,-1.))<.04)
           &(z>-.112)&(z<.129))
    envelope=np.minimum(x0,x1)
    support=valid[:,None]&(abs(y[None,:])<.055)
    core=support&(depth<envelope[:,None]-.068)
    through=core&(depth<-.038)&np.isfinite(depth)
    crown=ndi.binary_fill_holes(depth>-.009)&(depth<-.029)
    crown&=(abs(y[None,:])<.073)&(z[:,None]<.147)&(z[:,None]>-.099)
    return center,scale,depth,support,core|crown,through,envelope


def ocular(a,folder):
    source=folder/'sockets.npz'
    if not source.is_file() or not (folder/'socket.json').is_file():return
    info=json.loads((folder/'socket.json').read_bytes())
    if (not info.get('enabled') or info.get('type')!='animal' or len(info.get('eyes',[]))!=2 or
            any(not (.89<=e.get('coverage',0)<=1. and .96<=e.get('rigid',0)<=1.) for e in info['eyes'])):return
    with np.load(source,allow_pickle=False) as raw:
        if not {'pts0','pts1','forward0','forward1'}<=set(raw):return
        forward0,forward1=raw['forward0'],raw['forward1']
        if any(p.shape!=(3,) or not .96<=p[0]<=1.0001 for p in (forward0,forward1)):return
        samples=[raw['pts0'],raw['pts1']]
        if any(not p.ndim or not p.size or p.shape[-1]!=3 or not np.isfinite(p).all() for p in samples):return
        mid=np.stack([np.median(p.reshape(-1,3),axis=0) for p in samples])/a.h
    if (not np.all((mid[:,0]>.077)&(mid[:,0]<.176)) or np.ptp(mid[:,0])>.012 or
            not .027<np.ptp(mid[:,1])<.093 or abs(mid[:,1].mean())>.01 or
            not -.028<mid[:,2].mean()<.09 or np.ptp(mid[:,2])>.02):return
    return mid


def eligible(a,eyes,view):
    center,scale,depth,support,holes,through,_=view
    count=support.sum()
    if count<4800 or through.sum()<.009*count or holes.sum()>.155*count:return False
    screen=(eyes*a.h+a.at('head')-center)@studio.camera(180)
    row,col=np.nonzero(through)
    x,y=screen[:,:2].T/scale+len(depth)*.5
    detected=np.hypot(col[:,None]-x,row[:,None]-y)<.022*a.h/scale
    return bool(np.sum(detected)>=12)


def palette(tex,uv):
    # Borrow a small low-variation area of the actual coat from the
    # existing atlas. Its normal and roughness channels remain aligned.
    size=np.array(tex.shape[:2][::-1])
    p=np.clip((uv*size).astype(int),4,size-5)
    target=np.median(tex[p[:,1],p[:,0],:3],axis=0)
    if target.max()>127. or np.ptp(target)>48.:return
    offsets=np.array([[-1,0],[0,-1],[1,0],[0,1],[0,0]])
    sample=p[:,None]+offsets[None]*3
    rgb=tex[sample[:,:,1],sample[:,:,0],:3]
    score=np.linalg.norm(rgb-target*.78,axis=2).max(1)
    if score.min()>32.:return
    return (p[score.argmin()]+.5)/size


def grid(shape):
    index=np.arange(np.prod(shape)).reshape(shape)
    return np.stack([index[:-1,:-1],index[1:,:-1],index[:-1,1:],index[1:,1:]],2).reshape(-1,4)


def triangles(cells):
    return np.vstack([cells[:,[0,1,2]],cells[:,[1,3,2]]])


def geometry(a,m,view,eyes):
    center,scale,depth,support,holes,through,mid=view
    n=len(depth)
    h=a.h
    y,x=np.mgrid[0:n:3,0:n:3]
    cells=grid(y.shape)
    near=ndi.distance_transform_edt(~holes)
    cells=cells[near[y,x].ravel()[cells].min(1)<.011*h/scale]
    if not 8<len(cells)<1800:return
    ids,index=np.unique(cells,return_inverse=True)
    faces=triangles(index.reshape(-1,4))
    rows,cols=y.ravel()[ids],x.ravel()[ids]
    valid=support.any(axis=1)
    curve=ndi.gaussian_filter1d(np.interp(np.arange(n),np.flatnonzero(valid),mid[valid]),n*.021)
    d=curve[rows]-.016-.30*np.maximum(0.,abs(cols-n/2.)*scale/h-.021)
    if d.min()<.009:return
    rear=np.column_stack([(cols+.5-n/2.)*scale,(rows+.5-n/2.)*scale,d*h])
    vertices=rear@studio.camera(180).T+center
    # Smooth the transition from skull to chest through the actual fur.
    # Never copy weak elbow or clavicle influences from a nearby sleeve.
    lateral,level,back=((m['v']-center)@studio.camera(180)).T/h
    sample=(abs(lateral)<.085)&(abs(level)<.113)&(back>.07)
    if sample.sum()<90:return
    uv=palette(m['tex'],m['uv'][sample])
    if uv is None:return
    near=(abs(lateral)<.10)&(back>.047)&(abs(level)<.16)
    band=level[near]
    weights=m['weights'][near]*(m['joints'][near]==a.index['head'])
    w=weights.sum(1)
    # Accumulate by depth rows rather than building an all-pairs distance matrix.
    at=np.clip(np.rint(band*h/scale+n*.5).astype(int),0,n-1)
    # Spread the skull/chest transition over 3.68% of actor height.
    # A short blend can buckle when the filmed win pose tilts the head
    # back. The exported, rounded weights still have to pass every edge.
    smooth=lambda x:ndi.gaussian_filter1d(np.bincount(at,weights=x,minlength=n),n*.08)
    mass=smooth(w)/np.maximum(1.e-6,smooth(np.ones(len(w))))
    if mass[rows].max()<.8 or mass[rows].min()>.34:return
    skin=mass[rows]
    # An oblique shot can otherwise see a pupil from inside an open ear.
    # This tiny inset follows the head rigidly, behind both calibrated eyes.
    x0,_,z0=eyes.mean(0)
    half=np.ptp(eyes[:,1])*.5+.035
    yy,zz=np.mgrid[-9:10,-6:7]
    lens=np.column_stack([(x0-.035+.008*(yy/9.)**2).ravel(),yy.ravel()*half/9.,
                          zz.ravel()*.0032+z0])
    _,face=studio.project(m,400,400,studio.camera(0),h*.2/400.,200.,center=a.at('head'),flat=True)
    i,j=np.round(200.-lens[:,1:]*2000).astype(int).T
    if min(i.min(),j.min())<=3 or max(i.max(),j.max())>=396:return
    limit=ndi.minimum_filter(face,5)[j,i]/h-.004
    lens[:,0]=np.maximum(.05,np.minimum(lens[:,0],limit))
    faces=np.vstack([faces,len(vertices)+triangles(grid(yy.shape))])
    vertices=np.vstack([vertices,a.at('head')+lens*h])
    skin=np.r_[skin,np.ones(len(lens))]
    # Stay inside the original silhouette from every sampled heading.
    valid=np.ones(len(vertices),bool)
    for angle in (0,32,-32,57,-57,90,-90,113,-113,144,-144,180):
        cam=studio.camera(angle)
        _,z=studio.project(m,n,n,cam,scale,n*.5,center=center,flat=True)
        inside=ndi.minimum_filter(ndi.binary_fill_holes(np.isfinite(z)),3)
        xy=((vertices-center)@cam)[:,:2]/scale+n*.5
        col,row=np.round(xy).astype(int).T
        if min(row.min(),col.min())<0 or max(row.max(),col.max())>=n:return
        valid&=inside[row,col]
    faces=faces[valid[faces].all(1)]
    used,number=np.unique(faces,return_inverse=True)
    if not 80<len(used)<2400:return
    return vertices[used],number.reshape(-1,3),skin[used],uv


def extend(a,m,q):
    vertices,faces,skin,uv=q
    if len(m['v'])+len(vertices)>150000 or len(m['f'])+len(faces)>140000:return
    # This is interior geometry. Face it toward the back (UE winding).
    p,x,y=vertices[faces].transpose(1,0,2)
    cross=np.cross(y-p,x-p)
    reverse=cross[:,0]>0.
    faces=faces.copy()
    faces[reverse]=faces[reverse,::-1]
    cross[reverse]*=-1
    normal=np.zeros_like(vertices)
    np.add.at(normal,faces.ravel(),np.repeat(cross,3,axis=0))
    norm=np.linalg.norm(normal,axis=1,keepdims=True)
    if norm.min()<1.e-9:return
    normal/=norm
    tangent=[0.,1.,0.]-normal*normal[:,1:2]
    tangent/=np.linalg.norm(tangent,axis=1,keepdims=True)
    front=skin>.5
    idx=np.zeros((len(vertices),4),dtype=np.uint8)
    idx[:,:2]=a.index['head'],a.index['chest']
    idx[~front,:2]=idx[~front,1::-1]
    alpha=np.maximum(skin,1.-skin)
    mass=np.zeros_like(idx,dtype=float)
    mass[:,0]=alpha
    mass[:,1]=1.-alpha
    facing=np.c_[tangent,np.ones(len(vertices))]
    tex=uv+.007*(vertices-a.at('head'))[:,1:]/a.h
    extra=dict(v=vertices,n=normal,f=faces+len(m['v']),tan=facing,
               uv=tex,joints=idx,weights=mass)
    out=m.copy()
    for key,arr in extra.items():
        out[key]=np.vstack([m[key],arr.astype(m[key].dtype)])
    if 'bind_vital' in m:
        out['bind_vital']=np.r_[m['bind_vital'],np.rint(skin*255).astype(m['bind_vital'].dtype)]
    return out


def strain(a,q,clips):
    # Enumerate every new edge and every exported frame, including the
    # weight rounding the game uses. Skip edges attached to one rigid bone.
    v,f,w,_=q
    edges=np.unique(np.sort(np.vstack([f[:,:2],f[:,1:],f[:,::2]]),axis=1),axis=0)
    rigid=(w[edges].min(1)==1.)|(w[edges].max(1)==0.)
    edges=edges[~rigid]
    if not len(edges):return
    u,t=edges.T
    rest=np.linalg.norm(v[u]-v[t],axis=1)
    if rest.min()<a.h*1.e-6:return
    head=a.index['head']
    chest=a.index['chest']
    lower=upper=1.
    count=0
    for take in clips.values():
        frames=take['poses']
        if not frames:return
        for start in range(0,len(frames),32):
            sample=frames[start:start+32]
            def bone(i):
                r=np.stack([p.r[i] for p in sample])
                x=np.stack([p.p[i] for p in sample])
                return x[:,None,:]+(v-a.p[i])@r.transpose(0,2,1)
            skull=bone(head)
            body=bone(chest)
            for alpha in (w,np.rint(w*255)/255.):
                x=body+(skull-body)*alpha[None,:,None]
                delta=x[:,u,:]-x[:,t,:]
                length=np.sqrt(np.einsum('fij,fij->fi',delta,delta))/rest
                if not np.isfinite(length).all() or length.min()<.2 or length.max()>3.2:return
                lower=min(lower,float(length.min()))
                upper=max(upper,float(length.max()))
            count+=len(sample)
    if not count:return
    return dict(vertices=len(v),triangles=len(f),edges=len(edges),frames=count,
                edge_min=round(lower,5),edge_max=round(upper,5))


def clear(a,m,added,eyes):
    d=.15*a.h/320.
    center=eyes.mean(0)
    yy,xx=np.mgrid[:320,:320]
    for angle in (0,-25,25,-40,40):
        camera=studio.camera(angle)
        u,v=((eyes-center)@camera)[:,:2].T*a.h/d+160
        aperture=np.hypot(xx[:,:,None]-u,yy[:,:,None]-v).min(2)<.020*a.h/d
        def depth(obj):
            return studio.project(obj,320,320,camera,d,160.,center=a.at('head')+center*a.h,flat=True)[1]
        if (aperture&(depth(added)>depth(m)+.0001*a.h)).any():return False
    return True


def apply(a,folder,clips):
    if len(clips)!=51 or a.kind!='biped' or 'case' in a.aux.get('torso',{}):return
    if any((a.folder/name).exists() for name in ('visor.json','felt.npy')):return
    status=a.folder/'undercoat.json'
    if not status.is_file():return
    record=json.loads(status.read_bytes()).get('stitch') or {}
    if record.get('remaining',0)<6000 or record.get('open_edges',0)<10000:return
    eyes=ocular(a,folder)
    if eyes is None:return
    m=a.surface()
    view=scan(a,m)
    if not eligible(a,eyes,view):return
    q=geometry(a,m,view,eyes)
    if q is None:return
    added=extend(a,m,q)
    if added is None:return
    after=scan(a,added)
    if after[5].sum()>.2*view[5].sum() or after[4].sum()>.2*view[4].sum():return
    if not clear(a,m,added,eyes):return
    report=strain(a,q,clips)
    if not report:return
    report.update(final_vertices=len(added['v']),final_triangles=len(added['f']),
                  holes_before=int(view[4].sum()),holes_after=int(after[4].sum()),
                  through_before=int(view[5].sum()),through_after=int(after[5].sum()),
                  rear_support=int(view[3].sum()),front_views=5)
    a.m=added
    return report
