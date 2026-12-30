"""Infer a left/right walking fan on a beetle or spider reconstruction.

Lengths in fit() are normalized by standing height. The joint finder works
on a closed volume, the weight solver on the original textured triangles.
No landmarks from a particular character are required.
"""
from itertools import product
import math
import numpy as np
from scipy import ndimage as ndi, sparse
from scipy.spatial import cKDTree
from scipy.sparse.csgraph import dijkstra
from scipy.optimize import minimize

def heading(vertices):
    """Align the best symmetry plane near the direction of the concept."""
    height=np.ptp(vertices[:,2])
    p=vertices/height
    if np.min(np.ptp(p,axis=0))<.35:raise ValueError('Thin walking fan')
    tree=cKDTree(p)
    a=p[np.random.default_rng(18).choice(len(p),min(len(p),1500),replace=False)]
    def score(q):
        yaw,offset=q
        normal=np.array([math.sin(yaw),math.cos(yaw),0])
        error=tree.query(a-2*(a@normal-offset)[:,None]*normal)[0]
        return np.sqrt((np.minimum(error,.138)**2).mean())+.003*np.abs(yaw)
    trial=[]
    for angle in np.radians(np.arange(-63,66,3)):
        n=np.array([math.sin(angle),math.cos(angle),0])
        bias=np.quantile(p@n,[.007,.993]).mean()
        for t in (0.,bias):
            trial.append((score((angle,t)),angle,t))
    value,yaw,shift=min(trial)
    sol=minimize(score,[yaw,shift],method="Powell",bounds=[(yaw-.093,yaw+.093),(shift-.08,shift+.08)],
                 options=dict(xtol=2e-4,ftol=1e-5,maxiter=14))
    return float(sol.x[0]),float(sol.x[1]*height)

def fan(pairs):
    return [(j,side,1 if side=='R' else -1) for j in range(pairs) for side in 'RL']
def tip_names(pairs):
    return ['pad'+str(j)+side for j,side,s in fan(pairs)]
def leg(j,side):
    return [name+str(j)+side for name in ('coxa','knee','pad')]

def shell(v,f):
    """Close small pinholes in the distance field, keeping separate feet."""
    lo=v.min(0)
    dx=max(.0142,np.ptp(v,axis=0).max()/182.)
    size=np.ceil(np.ptp(v,axis=0)/dx).astype(int)+11
    base=lo-5*dx
    cap=np.zeros(tuple(size),bool)
    pos=(v-base)/dx
    # Include triangles with large empty interiors. Their vertices alone
    # would leave open windows in the low-poly areas of the sculpture.
    def paint(p):
        idx=np.rint(p).astype(int)
        cap[tuple(idx.T)]=1
    paint(pos)
    tri=pos[f]
    scale=np.max(np.linalg.norm(tri-np.roll(tri,1,axis=1),axis=2),axis=1)
    for cutoff,steps in [(.88,2),(2,4),(4.4,7),(8,10),(14,20)]:
        large=tri[scale>cutoff]
        if not len(large):break
        for i in range(1,steps):
            for j in range(steps+1-i):
                paint((i*large[:,0]+j*large[:,1]+(steps-i-j)*large[:,2])/steps)
        for i in range(1,steps):paint((i*large[:,1]+(steps-i)*large[:,2])/steps)
    fill=ndi.binary_fill_holes(ndi.binary_closing(cap,iterations=1))
    if fill.sum()<cap.sum()*1.53:
        fill=ndi.binary_fill_holes(ndi.binary_closing(cap,iterations=2))
    # Closing first can re-open porous cavities across fine UV seams.
    # Seed the exterior on a thickened skin, then shrink the filled solid.
    # Use this only on a significant hollow shell to preserve visible toes.
    padded=ndi.binary_dilation(cap)
    core=ndi.binary_erosion(ndi.binary_fill_holes(padded))
    if core.sum()>fill.sum()*1.14:fill|=core
    return base,dx,cap|fill

def find_feet(volume,base,dx,pairs,raised=False,*,evidence=None):
    try:return _contacts(volume,base,dx,pairs,raised=raised)
    except ValueError:
        if not raised and pairs in (3,4,5):
            feet,split=_contacts(volume,base,dx,pairs,wide=True)
            if evidence is not None:
                evidence['broad_pads']=dict(pairs=pairs,split=round(split,4))
            return feet,split
        if not raised or pairs not in (3,4,5,6):raise
    # A pincer can clear the ground by more than a fifth of the
    # character's height. Extend the cut only for a raised pair. Never
    # apply this tolerance to a walking spider or to any of the walking pads.
    try:return _contacts(volume,base,dx,pairs,high=True,raised=True)
    except ValueError:return upright(volume,base,dx,pairs)


def loose_pair(m,conversion,spec):
    """Discard only an isolated, mirrored extra pair, never cut a leg off a body."""
    import crawler_brief
    if not crawler_brief.flexible(spec):return
    v=m['v']/np.ptp(m['v'][:,2])
    base,dx,volume=shell(v,m['f'])
    region,n=ndi.label(volume,np.ones((3,3,3)))
    if n<3:return
    counts=np.bincount(region.ravel())
    largest=1+counts[1:].argmax()
    links=region[tuple(np.rint((v-base)/dx).astype(int).T)]
    extra=[]
    for idx in range(1,n+1):
        if idx==largest or counts[idx]*dx**3<.002:continue
        blob=v[links==idx]
        if len(blob)<50:continue
        low=blob.min(0);high=blob.max(0)
        if low[2]>.13 or high[2]>.55 or high[2]-low[2]<.215:continue
        if abs(blob[:,1]).min()<.42 or low[1]*high[1]<=0:continue
        extra.append((idx,blob.mean(0),high-low))
    if len(extra)!=2:return
    (i,p,a),(j,q,b)=extra
    if (np.linalg.norm(p-q*[1,-1,1])>.063 or np.linalg.norm(a-b)>.069 or
        max(counts[i],counts[j])>1.42*min(counts[i],counts[j])):return
    # Require the attached body to support a complete six- or eight-foot
    # rig and two distinct claws before touching the original triangles.
    for pairs in (4,5):
        try:upright(region==largest,base,dx,pairs)
        except ValueError:continue
        break
    else:return
    keep=(links!=i)&(links!=j)
    valid=keep[m['f']]
    if np.any(valid.any(1)!=valid.all(1)):return
    if keep.mean()<.84:return
    source=len(m['f'])
    remap=np.cumsum(keep)-1
    for key in ('v','uv','n'):m[key]=np.ascontiguousarray(m[key][keep])
    m['f']=np.ascontiguousarray(remap[m['f'][valid.all(1)]],dtype='i4')
    conversion['loose_pair']=dict(original_triangles=source,kept_triangles=len(m['f']),
                                  remaining_pairs=pairs-1)


def upright(volume,base,dx,pairs):
    """Two to five grounded pairs with two elevated pincers."""
    feet,split=_contacts(volume,base,dx,pairs-1)
    if feet[:,:,2].max()>=.16:raise ValueError('High walking pads')
    # Follow the two projecting lobes from above. A beret and eye stalks
    # tend to merge into the head, taper early or lie near the midline.
    # Subsequent mesh tests must still find a physical gap in both claws.
    for floor,peak in ((.56,.80),(.464,.68)):
        tips=upper_pair(volume,base,dx,feet,floor,peak)
        if tips is not None:return tips,split
    raise ValueError('Two separate upper claws were not found')


def upper_pair(volume,base,dx,feet,first,minimum):
    import chela
    options=[]
    for h in np.arange(first,.802,.032):
        top=round((h-base[2])/dx)
        labels,n=ndi.label(volume[:,:,top:],np.ones((3,3,3)))
        sides={1:[],-1:[]}
        for k,slc in enumerate(ndi.find_objects(labels),1):
            xyz=np.argwhere(labels[slc]==k)
            if len(xyz)*dx**3<.002:continue
            points=base+(xyz+[s.start for s in slc]+np.array([0,0,top]))*dx
            floor=points[:,2].min()
            peak=points[:,2].max()
            spread=np.ptp(points,axis=0)
            if floor>h+.036 or peak<minimum or spread[2]<.16 or spread[1]<.09:continue
            if points[:,1].min()<.055 and points[:,1].max()>-.055:continue
            sign=int(np.sign(points[0,1]))
            target=peak-.193
            mid=points[abs(points[:,2]-target)<.054]
            if len(mid)*dx**3<.00048:continue
            anchor=mid.mean(0)
            if anchor[0]<np.median(feet[:,:,0])+.128:continue
            sides[sign].append((anchor,len(points)*dx**3))
        if any(len(items)!=1 for items in sides.values()):continue
        (r,sr),(l,sl)=sides[1][0],sides[-1][0]
        if min(sr,sl)<.46*max(sr,sl):continue
        tips=np.concatenate((feet,np.array([[r,l]])))
        try:chela.choose(tips.reshape(-1,1,3),four_feet=len(feet)==2)
        except ValueError:continue
        options.append((min(sr,sl)/max(sr,sl)-.7*abs(h-.68),tips))
    if options:return max(options,key=lambda pair:pair[0])[1]


def _contacts(volume,base,dx,pairs,high=False,raised=False,wide=False):
    # Track the separate ground components across many slices. Shoes may
    # sit at slightly different elevations or contain several tiny points.
    options=[]
    surplus=0
    for height in np.arange(.246,.555,.014) if high else np.arange(.121,.407,.014):
        level=round((height-base[2])/dx)
        labels,count=ndi.label(volume[:,:,:level],np.ones((3,3,3)))
        sizes=np.bincount(labels.flatten(),minlength=count+1)
        regional=[]
        for j in np.where(sizes>max(18,.00055/dx**3))[0]:
            if not j:continue
            block=np.argwhere(labels==j)*dx+base
            floor=block[:,2].min()
            peak=block[:,2].max()
            if peak<height-.035 or floor>(.435 if high else .185) or height-floor<.066:continue
            q=block[block[:,2]<floor+.102]
            anchor=np.mean(q,axis=0)
            if abs(anchor[1])<.11:continue
            distance=np.linalg.norm(np.ptp(q,axis=0))
            # Count a large shoe in the surplus check even when solving
            # for small feet. Otherwise an eight-legged model with broad
            # front pads could be accepted as a six-legged one.
            if distance>(.51 if raised or pairs<3 else .65):continue
            regional.append((len(q),anchor,floor,distance))
        # Distinct pads at the floor outweigh a fused silhouette at a
        # higher slice. A small stray stirrup or toe isn't an extra leg.
        extra=False
        if height<.248:
            for sign in (1,-1):
                group=sorted((e for e in regional if e[1][1]*sign>0 and e[2]<.105),key=lambda e:-e[0])
                if len(group)>pairs and group[pairs][0]>.54*group[pairs-1][0]:
                    pts=np.asarray([e[1][:2] for e in group[:pairs+1]])
                    if np.min(np.linalg.norm(pts[:,None]-pts[None,:],axis=2)+np.eye(len(pts)))>.136:
                        extra=True
        surplus+=int(extra)
        if surplus>=3:raise ValueError('Additional walking legs present at ground contact')
        if not wide:regional=[e for e in regional if e[3]<=.51]
        sides=[];grade=0
        for sign in (1,-1):
            group=sorted([entry for entry in regional if entry[1][1]*sign>0],key=lambda entry:-entry[0])
            if len(group)<pairs:break
            if len(group)>pairs and group[pairs][0]>group[pairs-1][0]*.65:break
            chosen=sorted(group[:pairs],key=lambda entry:-entry[1][0])
            coords=np.array([e[1] for e in chosen])
            if np.min(np.linalg.norm(np.diff(coords,axis=0),axis=1))<.094:break
            if wide:
                # Oversized shoes on low, wide walkers can exceed the
                # usual half-height diagonal. Only accept distinct, evenly
                # sized grounded feet, far from the centre of the shell.
                diameters=np.array([e[3] for e in chosen])
                if (max(e[2] for e in chosen)>.095 or np.min(np.abs(coords[:,1]))<.28
                        or min(e[0] for e in chosen)<.45*group[0][0]):break
                gaps=np.linalg.norm(np.diff(coords[:,:2],axis=0),axis=1)
                if np.any(gaps<.45*(diameters[:-1]+diameters[1:])):break
            grade+=min(e[0] for e in chosen)/max(e[0] for e in chosen)
            sides.append(coords)
        if len(sides)==2:
            if raised:
                import chela
                # The two sides can have opposite depth ordering if a
                # front foot is exactly abreast of a claw. Keep matching
                # feet in order, then align that raised tip with its mate.
                right,left=(np.flatnonzero(side[:,2]>=.16) for side in sides)
                if len(right)==len(left)==1 and right[0]!=left[0]:
                    order=list(range(pairs))
                    order.insert(int(right[0]),order.pop(int(left[0])))
                    sides[1]=sides[1][order]
                tips=np.stack(sides,1).reshape(-1,1,3)
                try:chela.choose(tips,four_feet=pairs==3)
                except ValueError:continue
            error=np.linalg.norm(sides[0]-sides[1]*[1,-1,1],axis=1)
            if wide and error.max()>.12:continue
            reward=grade*.12-error.mean()+height*.35
            options.append((reward,np.stack(sides,1),height))
    if not options:raise ValueError('Separate ground contacts for all walking legs were not found')
    score,feet,split=max(options,key=lambda q:q[0])
    return feet,float(split)

def paths(volume,base,dx,contacts):
    """Shortest medial paths with an edge cost that avoids the surface."""
    thickness=ndi.distance_transform_edt(volume)
    cell=np.argwhere(volume)
    pt=cell*dx+base
    x,y,z=pt.T
    d=thickness[tuple(cell.T)]
    value=d*dx-.27*np.abs(y)-.1*np.abs(z-.51)-.099*np.abs(x)
    idx=int(np.argmax(value))
    center=pt[idx].copy()
    center[1]=0
    link=np.full(volume.shape,-1,'i')
    link[tuple(cell.T)]=np.arange(len(cell))
    # Use 26 neighbors and symmetric edge weights.
    rows=[];cols=[];cost=[]
    for delta in product(range(-1,2),repeat=3):
        if delta<=(0,0,0):continue
        other=link[tuple((cell+delta).T)]
        src=np.flatnonzero(other>=0)
        dest=other[src]
        row=np.linalg.norm(delta)/(d[src]+d[dest]+.78)**1.68
        rows.append(src.astype('i'));cols.append(dest);cost.append(row)
    graph=sparse.coo_matrix((np.concatenate(cost),(np.concatenate(rows),np.concatenate(cols))),shape=(len(pt),len(pt))).tocsr()
    dist,prev=dijkstra(graph,directed=False,indices=idx,return_predecessors=True)
    result=[]
    for foot in contacts.reshape((-1,3)):
        near=np.linalg.norm(pt-foot,axis=1)
        i=int(np.argmin(np.where(np.isfinite(dist),near-.46*d*dx,np.inf)))
        if near[i]>.093:raise ValueError("Detached walking leg")
        route=[i]
        while i!=idx:
            i=int(prev[i])
            if i<0 or len(route)>512:raise ValueError('Walking leg did not join the shell')
            route.append(i)
        path=ndi.gaussian_filter1d(pt[route],1.35,axis=0,mode='nearest')
        length=np.r_[0,np.cumsum(np.linalg.norm(np.diff(path,axis=0),axis=1))]
        radius=d[route]*dx
        # The coxa enters the torso where this thin limb opens into
        # a wide cavity. Limit the search to its own side of the body.
        legwidth=np.clip(np.quantile(radius[:max(6,len(route)//3)],.61),.029,.133)
        central=(radius>max(legwidth*1.48,.10))&(abs(path[:,1])<.49)&(length>.34)
        centerline=abs(path[:,1])<min(.238,abs(path[0,1])*.37)
        cand=np.flatnonzero(central|centerline)
        k=int(cand[0]) if len(cand) else len(route)-2
        limit=np.clip(k,6,len(route)-1)
        piece=path[:limit+1]
        if len(piece)<8 or length[limit]<.32:raise ValueError('Limb medial axis too short')
        endpoint=piece[0]
        socket=piece[-1]
        axis=(endpoint-socket)/max(.001,np.linalg.norm(endpoint-socket))
        bend=piece-socket
        lever=bend-(bend@axis)[:,None]*axis
        weight=np.linalg.norm(lever,axis=1)+.37*(piece[:,2]-piece[0,2])
        weight*=np.clip(length[:limit+1]/(.29*length[limit]),0,1)
        weight*=np.clip((length[limit]-length[:limit+1])/(.24*length[limit]),0,1)
        knee=piece[np.argmax(weight)]
        folded=min(np.linalg.norm(knee-socket),np.linalg.norm(knee-endpoint))<.087
        if folded and foot[2]>.485:
            # An upturned claw reverses the height preference of a walking
            # knee. On a straight arm, choose a narrow cross-section near
            # the middle of its own medial axis, away from either tip.
            part=length[:limit+1]/length[limit]
            zone=np.flatnonzero((part>=.34)&(part<=.64))
            if len(zone):
                score=radius[zone]+.143*np.abs(part[zone]-.53)
                knee=piece[zone[np.argmin(score)]]
        if min(np.linalg.norm(knee-socket),np.linalg.norm(knee-endpoint))<.087:raise ValueError("Folded leg")
        pole=knee-socket-axis*np.dot(knee-socket,axis)
        if np.linalg.norm(pole)<.084:
            if folded and foot[2]>.485:
                knee=knee+[0,.025*np.sign(knee[1]),-.019]
            else:knee=knee+[0,.042*np.sign(knee[1]),.091]
        result.append(np.stack((socket,knee,endpoint)))
    return center,np.stack(result),pt,d*dx


def bilateral(m,side):
    """Clip at the true sagittal plane and keep one intact walking fan.

    Insert shared edge cuts on the midline. Both the original and the
    reflected triangles retain their source UVs, including island borders.
    Reverse winding and normal direction on the mirror axis only.
    """
    names=('v','n','uv')
    vertices=np.column_stack([m[s] for s in names]).astype('d')
    v=vertices[:,:3]
    y=v[:,1]*side
    y[abs(y)<np.ptp(v[:,2])*1.e-6]=0.
    v[y==0,1]=0.
    faces=m['f']
    depth=y[faces]
    whole=faces[(depth>=0).all(1)&(depth>0).any(1)]
    split=faces[(depth<0).any(1)&(depth>0).any(1)]
    if len(split)<12:raise ValueError('Sparse midline')
    cache={}
    seam=[]
    def cut(A,B):
        if y[A]==0:return A
        if y[B]==0:return B
        edge=min(A,B),max(A,B)
        if edge in cache:return cache[edge]
        t=y[A]/(y[A]-y[B])
        point=vertices[A]+(vertices[B]-vertices[A])*t
        point[1]=0.
        cache[edge]=len(vertices)+len(seam)
        seam.append(point)
        return cache[edge]
    fan=[]
    for face in split:
        piece=[]
        for i in range(3):
            a,b=face[i],face[(i+1)%3]
            if y[a]>=0:piece.append(a)
            if y[a]*y[b]<0:piece.append(cut(a,b))
        for j in range(2,len(piece)):fan.append((piece[0],piece[j-1],piece[j]))
    full=np.vstack([whole,np.asarray(fan).reshape(-1,3)])
    use,inv=np.unique(full,return_inverse=True)
    original=np.vstack([vertices,np.asarray(seam).reshape(-1,vertices.shape[1])])[use]
    mid=original[:,1]==0
    original[mid,4]=0.
    original[:,3:6]/=np.maximum(1.e-8,np.linalg.norm(original[:,3:6],axis=1,keepdims=True))
    other=original[~mid].copy()
    other[:,1]*=-1.
    other[:,4]*=-1.
    mapping=np.arange(len(original))
    mapping[~mid]=len(original)+np.arange(len(other))
    half=inv.reshape(-1,3)
    coords=np.vstack([original,other])
    out=dict(m,v=coords[:,:3].copy(),n=coords[:,3:6].copy(),uv=coords[:,6:].copy(),
             f=np.vstack([half,mapping[half[:,::-1]]]).astype('i4'))
    span=np.ptp(out['v'],axis=0)
    if len(coords)>148000 or len(out['f'])>130000:raise ValueError('Large walking fan')
    if abs(span[1]/np.ptp(m['v'][:,1])-1.)>.135:raise ValueError('Strongly asymmetric body')
    out['v'][:,2]-=out['v'][:,2].min()
    return out

def recover(m,pairs,conversion,raised=False):
    """Keep a successful initial solve. Repair only missing or extra limbs."""
    def test(shape):
        origin,dx,body=shell(shape['v']/np.ptp(shape['v'][:,2]),shape['f'])
        feet,split=find_feet(body,origin,dx,pairs,raised)
        return feet,float(split)
    try:
        test(m)
        return
    except ValueError:pass
    options=[]
    for side in (1,-1):
        try:
            fixed=bilateral(m,side)
            support,height=test(fixed)
        except ValueError:continue
        # Select the most evenly spaced, level set of contacts.
        half=support[:,0]
        gaps=np.linalg.norm(np.diff(half,axis=0),axis=1)
        score=np.min(gaps)-np.ptp(half[:,2])+.12*height
        options.append((score,side,fixed))
    if not options:
        import pare
        try:
            fixed,repair=pare.prune(m,pairs)
            test(fixed)
        except ValueError:
            if not raised or pairs not in (4,5):raise
            # A walking fan with ONE extra grounded pair plus TWO separate
            # upper claws. Do not count the elevated pair as feet or move
            # the face and grip sockets when respacing the surviving legs.
            origin,dx,body=shell(m['v']/np.ptp(m['v'][:,2]),m['f'])
            tips,_=upright(body,origin,dx,pairs+1)
            if tips[-1,:,2].min()<=.485:raise
            fixed,repair=pare.prune(m,pairs-1,raised=True)
            after,_=test(fixed)
            if after[-1,:,2].min()<=.485:raise
            # A revoxelized grid can choose a different cross section of
            # the same pincer. Check the actual geometry and UVs above the
            # walking fan, independent of voxel origin and triangle indexing.
            limit=.48*np.ptp(m['v'][:,2])
            def upper(shape):
                high=shape['v'][:,2]>=limit
                return np.column_stack([shape['v'][high],shape['uv'][high]])
            a,b=upper(m),upper(fixed)
            if a.shape!=b.shape or not np.allclose(a,b,atol=.00001,rtol=0):raise
            repair['separate_upper_pair']=True
        conversion['symmetry']=repair
        m.update(fixed)
        return
    _,side,fixed=max(options,key=lambda row:row[0])
    conversion['symmetry']=dict(source_side='R' if side==1 else 'L',pairs=pairs,
                                original_triangles=len(m['f']),corrected_triangles=len(fixed['f']))
    m.update(fixed)

def install(rig):
    if 'symmetry' in rig.conversion:rig.aux['repair']=rig.conversion['symmetry']
    height=rig.size[2]
    v=rig.v/height
    pairs=int(rig.spec.get('pairs',3))
    import chela
    claws=chela.requested(rig.spec)
    if pairs not in (3,4,5) and not (pairs==2 and claws):
        raise ValueError('Unexpected number of walking legs')
    base,dx,volume=shell(v,rig.surface['f'])
    import crawler_brief
    layouts=[pairs]
    if claws and crawler_brief.flexible(rig.spec):
        # Only accept another count when all the supporting limbs have
        # separate contacts AND both elevated claws pass the same tests.
        layouts.extend(n for n in (3,4,5) if n!=pairs)
    for candidate in layouts:
        try:
            feet,plane=find_feet(volume,base,dx,candidate+int(claws),claws,evidence=rig.conversion)
            center,chains,points,radii=paths(volume,base,dx,feet)
            if claws:
                index,chains=chela.choose(chains,four_feet=candidate==2)
                chains=np.asarray(chains)
                rig.aux['claws']=dict(source_pair=index)
                if chains[-2:,-1,2].min()>.485:rig.aux['claws']['raised']=True
        except ValueError:
            if candidate==layouts[-1]:raise
            continue
        if candidate!=pairs:
            rig.conversion['walking_pairs']=dict(drawn=pairs,measured=candidate)
            pairs=rig.spec['pairs']=candidate
        break
    # The silhouette through the centre gives the two lobes of the shell.
    # Prefer a visible constriction in that profile to a fixed neck height.
    x,y,z=points.T
    interior=(abs(y)<.095)&(z>.16)&(radii>.035)
    if not interior.any():raise ValueError('Missing central shell')
    fore=np.quantile(x[interior],.995)
    aft=np.quantile(x[interior],.005)
    reach=fore-aft
    if reach<.47:raise ValueError('Missing central shell')
    grid=np.linspace(aft,fore,72)
    width=np.array([np.quantile(radii[selected],.93) if (selected:=interior&(abs(x-t)<.023)).any() else 0. for t in grid])
    width=ndi.gaussian_filter1d(width,1.7)
    j=np.where((grid>aft+.54*reach)&(grid<aft+.845*reach))[0]
    balance=(grid[j]-aft)/reach
    neck=grid[j[np.argmin(width[j]+(balance-.686)**2*4.)]]
    facial=interior&(x>neck)
    if not facial.any():raise ValueError('Missing facial shell')
    at=np.quantile(z[facial],[.035,.965]).mean()
    pivot=chains[:2*pairs,0].mean(0)
    root=.62*pivot+.38*center;root[1]=0
    root[0]=np.clip(root[0],aft+.284*reach,aft+.496*reach)
    head=np.array([neck,0.,at])
    breast=np.array([root[0]*.44+neck*.56,0.,root[2]*.66+at*.34])
    rear=np.array([root[0]*.56+aft*.44,0.,center[2]])
    rig.add('pelvis',root*height)
    rig.add('chest',breast*height,'pelvis')
    rig.add('head',head*height,'chest')
    rig.tip('head',[fore*height,0,at*height])
    rig.add('abdomen',rear*height,'pelvis',link=False)
    rig.tip('abdomen',[aft*height,0,center[2]*height])
    top=np.quantile(z[(abs(y)<.15)&(abs(x-root[0])<.09)],.972)
    rig.aux.update(pairs=pairs,feet=tip_names(pairs),separation=plane*height,
                   headZ=at*height,shoulderZ=float(top*height),snout=float((fore-neck)*height),
                   dorsal=float((top-root[2])*height),stature=height,reach=float(reach*height))
    for (j,side,sign),chain in zip(fan(pairs),chains):
        tag=['F','O','B','H','I'][j]+side
        names=leg(j,side)
        for i,key in enumerate(names):
            rig.add(key,chain[i]*height,names[i-1] if i else 'pelvis',names[0],tag,i>0)
        end=chain[-1]
        rig.tip(names[-1],(end+np.array([0,.012*sign,-.053]))*height)
    if claws:chela.add(rig,chains[-2:])

def scores(rig,name,pos,r2):
    h=rig.size[2]
    x,y,z=pos.T
    if name in rig.zones:
        root=rig.p[rig.zones[name]]
        side=1 if name.endswith('R') else -1
        r2+=np.maximum(0,-side*y+.026*h)**2*28
        r2+=np.maximum(0,abs(root[1])*.79-side*y)**2*5.
        if not (name.startswith('claw') and rig.aux.get('claws',{}).get('raised')):
            r2+=np.maximum(0,z-rig.aux['shoulderZ']*.93)**2*2.4
        if name.startswith('pad') or name in ('clawL','clawR'):r2*=.68
    else:
        r2*=.57
        r2+=np.maximum(0,.285*h-z)**2*6
        if name=='head':
            r2+=np.maximum(0,rig.p['head'][0]-.018*h-x)**2*4
    return r2

def weight(rig,pos,w,neighbors):
    def ease(v):
        x=np.clip(v,0,1)
        return x*x*(3-2*x)
    h=rig.size[2]
    x,y,z=pos.T
    width=rig.aux['reach']
    i=rig.names.index('head')
    centre=np.sum(w[:,:4],axis=1)
    outer=pos[:,:2]
    # Head rotations carry the complete face, feelers and eye caps.
    face=ease((x-rig.p['head'][0]+width*.081)/(width*.122))*centre
    face=np.maximum(face,ease((z-rig.aux['shoulderZ']*.74)/(.18*h))*ease((x-rig.p['head'][0])/(width*.12)))
    raised=rig.aux.get('claws',{}).get('raised',False)
    if raised:
        # The head rule covers high eye stalks. Protect the arms when
        # the claw tips stand even higher than those eye stalks.
        face*=ease((centre-.2)/.63)
        import chela
        fore=rig.p['head'][0]/h
        found=chela.stalks(pos/h,neighbors,centre,fore)
        if found is None:
            import crawler_brief
            # A tall hat can take up the entire upper slice. Recover the
            # two forward projections without separating the brim in two.
            if crawler_brief.clear_brim(rig.spec.get('original') or rig.spec['prompt']):
                found=chela.stalks(pos/h,neighbors,centre*(x/h>fore-.03),fore)
        if found is not None:
            pair,base=found
            rig.aux['claws']['stalks']=(pair*h).round(5).tolist()
            # Carry both stalks and the crown of the shell with the head.
            # Ease into the thorax below the stalks to avoid a crease.
            above=ease((z/h-base+.178)/.172)
            mid=ease((.43-np.abs(y/h))/.13)
            back=ease((x/h-pair[:,0].mean()+.36)/.135)
            face=np.maximum(face,above*mid*back*ease((centre-.26)/.55))
    w*=1.-face[:,None]
    w[:,i]+=face
    # A distal section can be thinner than one smoothing radius. Establish
    # an actual pad below each tibia to retain a compact contact patch.
    for j,side,sign in fan(rig.aux['pairs']):
        names=leg(j,side)
        base,knee,pad=[rig.p[n] for n in names]
        foot=rig.names.index(names[-1])
        lower=rig.names.index(names[-2])
        direction=knee-pad
        t=((pos-pad)@direction)/np.dot(direction,direction)
        total=w[:,foot]+w[:,lower]
        f=1.-ease((t-.052)/.214)
        w[:,foot]=total*f
        w[:,lower]=total*(1.-f)
    if raised:
        for side,sg in [('R',1),('L',-1)]:
            # A solid pincer must stay rigid all the way to its lips.
            # Propagate the distal weight through the wrist, keeping each
            # branch on its side of the body.
            name='claw'+side
            tip=rig.names.index(name)
            wrist=rig.p[name]
            hinge=rig.p['clawElbow'+side]
            along=wrist-hinge
            level=((pos-hinge)@along)/np.dot(along,along)
            active=ease((w[:,tip-2:tip+1].sum(1)-.1)/.6)
            active*=ease((y*sg-.026*h)/(.08*h))
            f=active*ease((level-.195)/.42)
            w*=1.-f[:,None]
            w[:,tip]+=f
    original=w.copy()
    for _ in range(6):w=.144*original+.856*(neighbors@w)
    return w
