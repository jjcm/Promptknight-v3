"""Surface finishing after verification of a human pair in a frontal drawing."""

import cv2
import numpy as np
import finish


def unit(x):
    t=np.clip(x,0.,1.)
    return t*t*(3.-2.*t)


def lobe(m,space):
    """Shorten only free, downward sheets under a detected pair of hair marks."""
    from scipy.sparse import csr_matrix,csgraph
    _,unique,back=np.unique(m['v'].round(4),axis=0,return_index=True,return_inverse=True)
    back=back.ravel()
    tri=back[m['f']]
    edges=csr_matrix((np.ones(tri.size,'u1'),(tri.ravel(),np.roll(tri,1,axis=1).ravel())),
                     shape=(len(unique),)*2)
    points=space[unique]
    x,y,z=points.T
    def strand(sign):
        side=(x*sign>.78)&(x*sign<1.34)&(z>.42)&(z<1.01)
        # A cut through an ear or cheek will touch an edge of the box.
        # Require a single attachment along its upper border.
        for level in np.arange(.337,.782,.019):
            candidates=np.flatnonzero(side&(y>level)&(y<1.28))
            if len(candidates)<6:break
            _,group=csgraph.connected_components(edges[candidates,:][:,candidates],directed=False)
            for label in np.where(np.bincount(group)>5)[0]:
                ids=candidates[group==label]
                rim=np.setdiff1d(edges[ids].indices,ids)
                if not len(rim) or y[rim].max()>level+1.e-6:continue
                size=np.ptp(points[ids],axis=0)
                if size[0]>.291 or size[2]>.372 or not .145<size[1]<.48:continue
                return ids,rim,level
    both=[strand(s) for s in [-1,1]]
    if any(item is None for item in both):return 0
    a,b=[points[item[0]].mean(0) for item in both]
    if np.linalg.norm(a*[-1.,1.,1.]-b)>.099:return 0
    for ids,rim,base in both:
        anchor=points[rim].mean(0)
        span=y[ids].max()-base
        t=unit((y[ids]-base)/span)
        points[ids,1]=base+.144*(y[ids]-base)
        for k in [0,2]:
            points[ids,k]+=(anchor[k]-points[ids,k])*.69*t
        # Round the rim into the ear. Move welded points only, including
        # the attachment where the original sheet flared into a corner.
        local=np.unique(np.r_[ids,rim])
        weight=np.where(np.isin(local,ids),.581,.216)
        adjacent=edges[local].astype('d')
        adjacent.data[:]=1.
        norm=np.maximum(1.,np.asarray(adjacent.sum(1)))
        for _ in range(5):
            mean=(adjacent@points)/norm
            points[local]+=weight[:,None]*(mean-points[local])
        use=np.isin(back,local)
        space[use]=points[back[use]]
    return int(sum(len(item[0]) for item in both))


def finish_profile(m,scene,boxes,strands):
    centers=(boxes[:,:2]+boxes[:,2:])*.5*scene.n+[(scene.w-scene.n)//2,0]
    origin=centers.mean(0)
    gap=centers[1,0]-centers[0,0]
    span=gap*scene.step
    space=(m['v']-scene.c)@scene.basis/span
    space[:,:2]+=(scene.origin-origin)/gap
    old=space.copy()
    lobes=lobe(m,space) if strands else 0
    # A reconstructed lash can form a double layer reaching out over the
    # cornea. Estimate its supporting bone between the forehead and orbit.
    # Preserve the frontal registration by changing only depth.
    x,y,z=space.T
    sel=np.where((abs(x)>.04)&(abs(x)<.963)&(y>-.401)&(y<.165))[0]
    X,Y,Z=space[sel].T
    depth=np.where(scene.valid,scene.z/span,0.).astype('f')
    haze=cv2.GaussianBlur(depth,(0,0),gap*.027)
    def at(row):
        uv=np.column_stack([X,row+X*0])*gap+origin
        return cv2.remap(haze,np.ascontiguousarray(uv[:,None,:],'f'),None,
                         cv2.INTER_LINEAR,borderMode=cv2.BORDER_REPLICATE).ravel()
    high,low=at(-.273),at(.049)
    weight=unit((Y+.273)/.322)
    bone=high+weight*(low-high)
    edge=unit((abs(X)-.055)/.137)*unit((.96-abs(X))/.129)
    edge*=unit((Y+.359)/.111)*unit((.117-Y)/.098)
    # A continuous compression keeps the order of the inner and outer
    # sheets. Stop before flattening the fold into the skin.
    over=Z-bone
    step=np.logaddexp(0.,(over-.015)/.022)*.022
    shift=edge*.89*np.minimum(step,.33)
    space[sel,2]-=shift
    movement=(space-old)*span@scene.basis.T
    changed=np.flatnonzero(np.linalg.norm(movement,axis=1)>1.e-6)
    if len(changed):
        m['v'][changed]+=movement[changed]
        m.update(finish.shading(m))
    camera=dict(axes=scene.basis.tolist(),gap=float(gap),origin=origin.tolist(),step=scene.step,
                c=scene.c.tolist(),n=scene.n,w=scene.w,h=scene.h)
    return dict(ear_tips=lobes,brow_depth_cm=round(float(shift.max(initial=0.)*span),3),camera=camera)

def harmonize(m,contour):
    """Transfer the visible skin normals to folded eyelash triangles.

    Edges split by the layer reconstruction can have opposing shading at
    the same visible position. Estimate the supporting plane in the local
    camera, then express each smoothed normal back in its own chart.
    """
    import studio
    if 'camera' not in contour:return
    cam=contour['camera']
    n=cam['n']
    basis=np.array(cam['axes'])
    c=np.array(cam['c'])
    gap=cam['gap']
    width,height=cam['w'],cam['h']
    step=cam['step']
    origin=np.array([width/2,n/2])
    xyz=(m['v']-c)@basis
    uv=xyz[:,:2]/step+origin
    x,y=((uv-cam['origin'])/gap).T
    choice=(abs(x)<1.04)&(abs(x)>.027)&(y>-.464)&(y<.351)
    _,z=studio.project(m,width,height,basis,step,n*.5,c,flat=True)
    valid=np.isfinite(z)
    def smooth_depth(sigma):
        def blur(f):return cv2.GaussianBlur(f,(0,0),gap*sigma)
        return blur(np.where(valid,z,0))/np.maximum(blur(valid.astype('f')),.02)
    values=np.ascontiguousarray(uv[choice,None,:],'f')
    def sample(view):
        return cv2.remap(view,values,None,cv2.INTER_LINEAR,borderMode=cv2.BORDER_REPLICATE).ravel()
    depth=sample(smooth_depth(.013))
    dy,dx=np.gradient(smooth_depth(.054).astype('d'),step)
    corrected=finish.unit(np.stack((-sample(dx),-sample(dy),np.ones(len(depth))),1))@basis.T
    radius=np.hypot((abs(x[choice])-.507)/.49,(y[choice]+.103)/.323)
    edge=unit((1.342-radius)/.188)
    distance=depth-xyz[choice,2]
    weight=edge*unit((.194-distance/(gap*step))/.071)
    old=m['n'][choice]
    mixed=finish.unit(old+weight[:,None]*(corrected-old))
    tangent=m['tan'][choice,:3]
    t=tangent-finish.dot(mixed,tangent)*mixed
    good=(np.linalg.norm(t,axis=-1)>.0002)&(weight>1.e-5)&(np.linalg.norm(mixed,axis=-1)>.9)
    ids=np.flatnonzero(choice)[good]
    m['n'][ids]=mixed[good]
    m['tan'][ids,:3]=finish.unit(t[good])

def orbits(actor,maps,contour):
    """Seat the folded skin of both repaired orbits under a smooth surface.

    Blend the dense outer contour back into the original skin on the
    undamaged rim. Keep the brow support and re-use its measured pigment.
    Stop inside the cheek, well away from the lower jaw and lips.
    """
    import studio
    cam=contour['camera']
    width,height,n=cam['w'],cam['h'],cam['n']
    c=np.array(cam['c'])
    basis=np.array(cam['axes'])
    scale=cam['step']
    gap=cam['gap']
    span=scale*gap
    center=np.array(cam['origin'])
    m=actor.surface()
    v=(m['v']-c)@basis
    v[:,:2]=v[:,:2]/scale+[width*.5,n*.5]
    relative=(v[:,:2]-center)/gap
    rgb,z=studio.project(m,width,height,basis,scale,n*.5,c,flat=True)
    valid=np.isfinite(z)
    def blur(channel,sigma):
        return cv2.GaussianBlur(channel,(0,0),gap*sigma)
    density=blur(valid.astype('f'),.046)
    skin=blur(np.where(valid,z,0.),.046)/np.maximum(.01,density)
    def sample(img,uv):
        return cv2.remap(img,np.ascontiguousarray(uv[:,None,:],'f'),None,
                         cv2.INTER_LINEAR,borderMode=cv2.BORDER_REPLICATE)[:,0]
    size=len(m['tex'])
    charts=m['uv'][:,1]*size>size-331
    if not charts.any():return
    x0=int(np.ceil(m['uv'][charts,0].max()*size))+11
    cell=min(258,(size-x0-1)//2)
    if cell<135:return
    pivot=actor.index['head']
    nr=23
    nt=68
    angle=np.arange(nt)*(2.*np.pi/nt)
    radii=np.arange(1,nr+1)/nr
    rays=np.column_stack((np.cos(angle),np.sin(angle)))
    disc=np.vstack([np.zeros((1,2)),*(rays*r for r in radii)])
    radius=np.linalg.norm(disc,axis=1)
    triangles=[]
    for k in range(nt):
        a,b=1+k,1+(k+1)%nt
        triangles.append([0,b,a])
        for j in range(nr-1):
            triangles.extend(([a,b,a+nt],[b,b+nt,a+nt]))
            a,b=a+nt,b+nt
    triangles=np.asarray(triangles,'i4')
    additions=[]
    recess=np.zeros(len(v))
    for side in (-1,1):
        mid=np.array([side*.491,-.093])
        half=np.array([.463,.347])
        px=mid+half*disc
        uv=center+gap*px
        if sample(density,uv).min()<.988:return
        # The last row seats inside the measured outer wall all around.
        depth=sample(z,uv)
        outer=sample(skin,uv)
        blend=unit((radius-.719)/.237)
        raised=(.007-.019*unit((radius-.754)/.24))*span
        alt=outer+(depth-outer)*blend+raised
        if not np.isfinite(alt).all():return
        pos=np.column_stack([(uv-[width*.5,n*.5])*scale,alt])@basis.T+c
        count=len(pos)
        # Preserve the exact scale of the front drawing in each UV chart.
        start=np.array([x0+(0 if side<0 else cell),size-331+12])
        window=cell-21
        height_px=int(half[1]/half[0]*window)
        bounds=np.array([window,height_px])
        chart=(start+10.5+.5*(1.+disc)*bounds)/size
        rr,cc=np.mgrid[:cell,:cell]
        q=2.*((np.stack([cc,rr],axis=-1)-10)/bounds)-1.
        target=np.ascontiguousarray(center+gap*(mid+q*half),'f')
        color=cv2.remap(rgb[:,:,:3],target,None,cv2.INTER_CUBIC,borderMode=cv2.BORDER_REPLICATE)
        joints=np.zeros((count,4),'u1')
        joints[:,0]=pivot
        weights=np.zeros((count,4),'f')
        weights[:,0]=1.
        normal=np.broadcast_to(basis[:,2],(count,3)).copy()
        tan=np.tile(np.r_[basis[:,0],1.],(count,1))
        seg=dict(v=pos,n=normal,tan=tan,uv=chart,joints=joints,weights=weights)
        additions.append((seg,start,color))
        r=np.linalg.norm((relative-mid)/half,axis=1)
        ids=np.flatnonzero(r<.94)
        near=sample(skin,v[ids,:2])
        cap=unit((.759-r[ids])/.173)
        distance=v[ids,2]-near
        recess[ids]=np.maximum(recess[ids],cap*np.maximum(0.,distance+.032*span))
    m['v']-=recess[:,None]*basis[:,2]
    for seg,start,color in additions:
        rows=np.s_[start[1]:start[1]+cell,start[0]:start[0]+cell]
        m['tex'][rows]=color
        maps[rows]=[128,128,188,1]
        m['f']=np.vstack((m['f'],triangles+len(m['v'])))
        for k in seg:m[k]=np.vstack([m[k],seg[k].astype(m[k].dtype)])
    m.update(finish.shading(m))
    contour['new_orbit_vertices']=int(2*len(disc))
    contour['chart_pixels']=cell
