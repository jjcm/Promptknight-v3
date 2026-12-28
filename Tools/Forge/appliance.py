"""Close false background wedges at the back of a box-shaped appliance.

The single-view sculptor can turn *enclosed* white background pixels
between a sleeve and a painted cabinet into a second pair of arms. Only
remesh paired, isolated, nearly white tablets behind the actual arms, on
a verified text-only drawing with the same white traps. Preserve the
original face, door hardware, arm sockets, fists and every animation.
"""
from pathlib import Path
import re,json
import cv2
import numpy as np
from scipy.spatial import Delaunay,QhullError
from scipy.spatial.transform import Rotation
from scipy.ndimage import gaussian_filter1d
import finish


def eligible(a,root):
    if a.kind!='biped' or (root/'reference.jpg').exists():return False
    t=a.aux.get('torso',{})
    if not ('case' in t and 'back_gap' in t) or 'hinges' in t:return False
    # Do not touch a described accessory or a deliberately winged creature.
    for key in ('prompt','original'):
        brief=a.spec.get(key,'').lower()
        if not re.search(r'\b(fridge|refrigerator|freezer)\b',brief):return False
        if re.search(r'wing|fly|flap|fin\b|fins|rear|panel|back|propel|cape|shield|spike|horn|blade|jet|rocket|angel|pack|sail|tail|fan\b',brief):return False
    return True


def gaps(pic):
    """Two compact white islands enclosed in otherwise opaque sleeves."""
    if pic is None or pic.ndim!=3 or pic.shape[2]!=4:return False
    alpha=pic[:,:,3]>128
    v,u=np.nonzero(alpha)
    if not len(u) or np.ptp(v)<260:return False
    span=float(np.ptp(v))
    mid=(u.min()+u.max())*.5
    solid=(pic[:,:,:3].min(2)>238)&(pic[:,:,3]>240)
    n,_,stats,centers=cv2.connectedComponentsWithStats(solid.astype('u1'))
    if n<3:return False
    x=(centers[1:,0]-mid)/span
    z=(v.max()-centers[1:,1])/span
    width,height,area=stats[1:,2:].T
    small=(width<.068*span)&(height<.078*span)&(area>.00019*span**2)
    region=(np.abs(x)>.141)&(np.abs(x)<.246)&(z>.596)&(z<.747)&small
    candidates=np.flatnonzero(region)
    if len(candidates)!=2:return False
    i,j=candidates
    return bool(abs(x[i]+x[j])<.022 and abs(z[i]-z[j])<.020 and
                min(area[i],area[j])>.62*max(area[i],area[j]))


def detect(m,t,h):
    v,f=m['v'],m['f']
    x,y,z=v[f].mean(1).T
    side=t['width']
    lo,hi=t['back_gap']
    cut=(lo+hi)*.5
    if not (.134*h<side<.226*h and lo<-.07*h and hi-lo>.026*h):return
    tex=m['tex']
    rear=(x<cut)&(np.abs(y)<side*.56)&(z>.58*h)&(z<.85*h)
    if rear.sum()<48 or np.ptp(np.percentile(x[rear],[2,98]))>.009*h:return
    def colors(mask):
        uv=m['uv'][f[mask]].mean(1)
        a,b=(uv*len(tex)).astype(int).clip(0,len(tex)-1).T
        return tex[b,a,:3].astype(float)
    enamel=np.median(colors(rear),0)
    if np.ptp(enamel)<58:return
    checks=[]
    for sign in (-1,1):
        outer=(x<cut)&(y*sign>side*1.079)
        if outer.sum()<120:return
        a,b=np.percentile(z[outer],[.5,99.5])
        depth=np.ptp(np.percentile(x[outer],[1,99]))
        width=(sign*y[outer]).max()-side
        if not (.597*h<a<b<.827*h and .076*h<b-a<.24*h and
                .044*h<width<.16*h and depth<min(width*.4,.047*h)):return
        shade=colors(outer)
        blank=(shade.min(1)>136)&(np.ptp(shade,1)<59)
        if blank.mean()<.74 or np.linalg.norm(np.median(shade,0)-enamel)<112:return
        checks.append([a,b,width,depth])
    if np.max(np.abs(np.diff(checks,axis=0)))>.024*h:return
    return dict(cut=float(cut),back=float(np.median(x[rear])),side=side,paint=enamel,
                white_faces=int(np.count_nonzero((x<cut)&(np.abs(y)>side*1.079))))


def border(f):
    edges=np.stack((f,np.roll(f,-1,axis=1)),-1).reshape(-1,2)
    _,idx,num=np.unique(np.sort(edges,axis=1),axis=0,return_index=True,return_counts=True)
    if num.max()>2:return
    return edges[idx[num==1]]


def aperture(edges):
    """Require one ordinary directed perimeter, no open or forked parts."""
    if edges is None or not 24<=len(edges)<=384:return
    link=dict(edges)
    if len(link)!=len(edges):return
    idx,chain=next(iter(link)),[]
    while idx in link:
        chain.append(idx)
        idx=link.pop(idx)
    if link or idx!=chain[0]:return
    return np.array(chain)


def triangulate(pts,h):
    # Unroll the L-shaped opening along its diagonal. Rounding the contour
    # *for triangulation only* avoids sliver triangles at irregular cuts.
    outline=gaussian_filter1d(pts,1.1,axis=0,mode='wrap').astype('f')
    step=.0068*h
    u,z=outline.min(0)
    w,end=outline.max(0)
    if not (.05*h<w-u<.21*h and .22*h<end-z<.42*h):return
    row,col=np.mgrid[z:end:step,u:w:step]
    col+=(np.arange(len(col))%2)[:,None]*step*.46
    grid=np.stack((col,row),-1).reshape(-1,2)
    def inside(nodes,margin):
        return np.array([cv2.pointPolygonTest(outline,tuple(point),True)>margin for point in nodes.astype('f')])
    nodes=np.vstack([outline,grid[inside(grid,.56*step)]])
    try:tri=Delaunay(nodes).simplices
    except QhullError:return
    tri=tri[inside(nodes[tri].mean(1),0.)]
    if not len(tri):return
    edge=border(tri)
    if edge is None or len(edge)!=len(outline):return
    forward=(edge[:,1]-edge[:,0])%len(outline)
    if not np.array_equal(np.sort(edge[:,0]),np.arange(len(outline))):return
    if np.all(forward==len(outline)-1):tri=tri[:,::-1]
    elif not np.all(forward==1):return
    if len(np.unique(tri))!=len(nodes):return
    return nodes,tri

def chart(m,f,sign,h,mask,params):
    xx=m['v']
    pts,source,groups=np.unique(xx.round(4),axis=0,return_index=True,return_inverse=True)
    faces=groups.ravel()[f]
    cut=mask[f].any(1)
    if cut.sum()<50 or cut.mean()>.085:return
    loop=aperture(border(faces[cut]))
    if loop is None:return
    rim=source[loop]
    if not np.all(np.isin(loop,faces[~cut])):return
    xyz=xx[rim]
    x,y,z=xyz.T
    outline=np.column_stack((x+y*sign,z))
    patch=triangulate(outline,h)
    if not patch:return
    nodes,tri=patch
    # Derive the side wall at each height from the surviving corners.
    # The actual enclosure tapers, so a single width would leave a bulge.
    u,v=nodes.T
    back=params['back']
    flank=x>params['cut']-.009*h
    if flank.sum()<7 or np.ptp(z[flank])<.18*h:return
    gauss=np.exp(-.5*((v[:,None]-z[flank])/(.034*h))**2)
    side=gauss@(sign*y[flank])/np.maximum(gauss.sum(1),1e-9)
    if np.max(np.abs(side-params['side']))>.026*h:return
    radius=.024*h
    s=u-back-side
    root=np.sqrt(np.maximum(2.*radius**2-s**2,0.))
    depth=back+np.where(np.abs(s)>radius,np.maximum(s,0.),radius+.5*(s-root))
    vertices=np.stack([depth,sign*(u-depth),v],-1)
    # Keep the seam coincident even through the large arm gestures. Both
    # copies of each UV boundary get the exact original weights and rest XYZ.
    n=len(rim)
    corners=vertices.copy()
    vertices[:n]=xyz
    overlap=vertices-corners
    rows=tri.ravel()
    cols=np.roll(tri,-1,axis=1).ravel()
    from scipy.sparse import coo_matrix
    adj=coo_matrix((np.ones(len(rows)),(rows,cols)),shape=(len(nodes),)*2).tocsr()
    degree=np.asarray(adj.sum(1))
    for _ in range(10):
        overlap[n:]=((adj@overlap)/degree)[n:]
    vertices[n:]+=overlap[n:]
    edge=vertices[tri]-np.roll(vertices[tri],-1,axis=1)
    fn=np.cross(edge[:,1],edge[:,0])
    area=np.linalg.norm(fn,axis=1)
    if area.min()<.00000001*h*h or np.linalg.norm(edge,axis=2).max()>.042*h:return
    if (fn[:,1]*sign-fn[:,0]).sum()<0:return
    normal=np.zeros_like(vertices)
    for k in range(3):
        np.add.at(normal,tri[:,k],fn)
    normal=finish.unit(normal)
    if np.linalg.norm(normal,axis=1).min()<.99:return
    # No arm corner or hardware may enter the repair perimeter.
    if (m['weights'][rim]*(m['joints'][rim]>4)).sum(1).max()>.28:return
    norm=(nodes-nodes.min(0))/np.ptp(nodes,axis=0)
    norm[:,1]=1.-norm[:,1]
    return dict(rim=rim,n=normal,v=vertices,uv=norm,f=tri,cut=cut)


def tile(m,used):
    """Find a padded unused square. Never resample an eye or a decal."""
    side=len(m['tex'])
    if m['tex'].shape!=(side,side,3) or side not in (1024,2048,4096):return
    empty=np.full((side,side),255,'u1')
    for tri in np.rint(m['uv'][used]*side).astype('i4'):
        cv2.fillConvexPoly(empty,tri,0)
    empty[[0,-1],:]=0
    empty[:,[0,-1]]=0
    dist=cv2.distanceTransform(empty,cv2.DIST_C,3)
    y,x=np.unravel_index(dist.argmax(),dist.shape)
    span=min(int(dist[y,x])-4,58)
    if span<24:return
    return int(x),int(y),span


def build(a,m,params):
    x,y,z=m['v'].T
    edits=[]
    for sign in (-1,1):
        mask=((x<params['cut'])&(sign*y>params['side']*.56)&
              (z>.56*a.h)&(z<.87*a.h))
        part=chart(m,m['f'],sign,a.h,mask,params)
        if part is None:return
        edits.append(part)
    cut=edits[0]['cut']|edits[1]['cut']
    remaining=m['f'][~cut]
    loc=tile(m,remaining)
    if not loc:return
    x0,y0,s=loc
    # Preserve all the geometry and skinning outside the two lost corners.
    retain,faces=np.unique(remaining,return_inverse=True)
    data={k:m[k][retain].copy() for k in ('v','n','uv','weights','joints')}
    data['f']=faces.reshape(-1,3)
    head=a.index['head']
    collar=a.aux['torso']['collar']
    for item in edits:
        idx=item['rim']
        num=len(idx)
        uv=(item['uv']*(2*s-28)+[x0-s+14,y0-s+14])/len(m['tex'])
        data['f']=np.vstack([data['f'],len(data['v'])+item['f']])
        for k,v in [('n',item['n']),('uv',uv),('v',item['v'])]:
            data[k]=np.concatenate([data[k],v.astype(data[k].dtype)])
        face=finish.ease((item['v'][:,2]-collar+.193*a.h)/(.186*a.h))
        wt=np.column_stack((face,1.-face,face*0.,face*0.))
        bone=np.tile([head,a.index['chest'],0,0],(len(face),1))
        for k,v in [('joints',bone),('weights',wt)]:
            v[:num]=m[k][idx]
            data[k]=np.concatenate([data[k],v.astype(m[k].dtype)])
    data['f']=data['f'].astype('i4')
    data['tex']=m['tex'].copy()
    return data,retain,loc,int(cut.sum())


def cover(rgb,surface,loc,paint):
    x,y,r=loc
    mask=np.s_[y-r:y+r,x-r:x+r]
    # A soft highlight at the change of plane. Do not bake a cast shadow
    # into the coating. Moving lamps still see the original rolled edge.
    scale=np.linspace(0.,1.,2*r)
    band=1.+.025*np.exp(-((scale-.62)/.19)**2)
    rgb[mask]=np.clip(np.rint(paint[None,:]*band[:,None]),0,255).astype('u1')
    surface[mask]=[128,128,118,34]

def brace(a,m):
    """Keep the enamel flat while the hip sockets and sleeves rotate."""
    import influences
    # Leave the precise byte mass of each head vertex intact. A coat of paint
    # should not affect critical hits on the surviving freezer door.
    face=influences.face(a,m)
    old=m['weights']
    byte=np.rint(old*255).astype('i4')
    byte[:,0]+=255-byte.sum(1)
    vital=(face*byte).sum(1)
    x,y,z=m['v'].T
    side=a.aux['torso']['width']
    hip=a.aux['hipZ']
    # Blend the underside over the upper legs. Keep a narrower band on
    # the rear flange, so a deep crouch can fold without bowing that plate.
    lo,hi=a.aux['torso']['back_gap']
    flange=(1.-finish.ease((x-lo-.012*a.h)/max(.045*a.h,hi-lo)))*finish.ease((z-hip+.068*a.h)/(.07*a.h))
    rim=finish.ease((z-hip+.142*a.h)/(.197*a.h))
    leg=finish.ease((z-hip+.155*a.h)/(.260*a.h))
    alpha=(leg+flange*(rim-leg))*(1.-finish.ease((np.abs(y)-side)/(.05*a.h)))
    # Keep the original sleeve swivel outside the cabinet. The entire
    # back panel still turns with one piece of enamel.
    upper=finish.ease((z-hip-.143*a.h)/(.157*a.h))
    alpha*=1.-upper*finish.ease((np.abs(y)-.79*side)/(.062*a.h))
    ids=np.flatnonzero(alpha>0)
    base=np.zeros((len(ids),len(a.names)))
    rows=np.arange(len(ids))
    for k in range(4):
        base[rows,m['joints'][ids,k]]+=old[ids,k]
    facing=vital[ids]/255.
    target=np.zeros_like(base)
    target[:,a.index['head']]=facing
    # Both panels share the same lower frame. Avoid the soft belt of pelvis
    # influence that would curve the bottom door on a running character.
    target[:,a.index['waist']]=.43*(1.-facing)
    target[:,a.index['chest']]=.57*(1.-facing)
    fit=base+(target-base)*alpha[ids,None]
    bone=np.argsort(-fit,axis=1)[:,:4]
    # Select the three strongest pivots plus the head when it carries a
    # nonzero byte. Redistribute only nonfacial mass. Dropping an entire
    # correction when a fifth weight appears can tear a UV seam.
    skull=a.index['head']
    need=(vital[ids]>0)&~(bone==skull).any(1)
    bone[need,-1]=skull
    weights=np.take_along_axis(fit,bone,axis=1)
    is_head=bone==skull
    weights[is_head]=0.
    weights*=((1.-facing)/np.maximum(1.e-12,weights.sum(1)))[:,None]
    weights+=is_head*facing[:,None]
    rank=np.argsort(-weights,axis=1)
    m['joints'][ids]=np.take_along_axis(bone,rank,axis=1)
    m['weights'][ids]=np.take_along_axis(weights,rank,axis=1)
    m['bind_vital']=vital


def unwind(clip,measure):
    """Ease a swap's initial forearm twist without changing either grip.

    Roll the elbow about the forearm axis. This is the only local freedom
    left once the elbow and both wrist transforms have been fixed. Test the
    first *interior* sample so both endpoints still match their source.
    """
    if clip.name!='swap' or clip.loop or len(clip.poses)<5 or not clip.duration>0:return
    a=clip.actor
    if a.kind!='biped' or 'case' not in a.aux.get('torso',{}):return
    hz=(len(clip.poses)-1)/clip.duration
    edits={}
    focus=clip.poses[1]
    for side in ('R','L'):
        elbow=a.index['elbow'+side]
        hand=a.index['wrist'+side]
        if a.parent[hand]!=elbow or np.sum(a.parent==elbow)!=1:continue
        def speed():
            turns=np.stack([p.r[elbow] for p in clip.poses])
            return Rotation.from_matrix(turns[1:]@turns[:-1].transpose(0,2,1)).as_rotvec()
        def profile(w):
            change=np.linalg.norm(np.diff(w,axis=0),axis=1)
            return np.degrees(change)*(hz/60.)**2,np.linalg.norm(w,axis=1).max()
        omega=speed()
        before,peak=profile(omega)
        if before[0]<=24. or before.argmax()!=0:continue
        axis=finish.unit(focus.p[hand]-focus.p[elbow])
        twist=(omega[1]-omega[0])@axis*.5
        if not .01<abs(twist)<np.deg2rad(3.):continue
        margin=measure(clip)
        source=focus.r[elbow].copy()
        focus.r[elbow]=Rotation.from_rotvec(axis*twist).as_matrix()@source
        after,step=profile(speed())
        gap=measure(clip)
        # A sleeve already touching the stock can differ by a fraction of
        # the distance field spacing. Never introduce a new penetration.
        if after.max()>=24. or step>peak or gap<min(margin,0.)-(.05 if margin<0 else 0.):
            focus.r[elbow]=source
            continue
        edits[side]=dict(turn_deg=round(float(np.degrees(twist)),4),
                         before=round(float(before.max()),4),after=round(float(after.max()),4))
    if edits:
        clip.meta['forearm_twist']=edits
        return edits

def frame(a,clips,limit=12.):
    """Limit each local turn across the non-articulated freezer shell.

    The clavicles branch off the chest. Hands, feet, weapon and the
    camera's original aiming reference stay in place.
    """
    poses=[p for take in clips.values() for p in take['poses']]
    if not poses:return
    neck,head,chest=[a.index[n] for n in ('neck','head','chest')]
    old=np.stack([p.r[[chest,neck,head]] for p in poses])
    local=np.matmul(old[:,:2].transpose(0,1,3,2),old[:,1:])
    rotation=Rotation.from_matrix(local.reshape(-1,3,3)).as_rotvec()
    size=np.maximum(1.e-9,np.linalg.norm(rotation,axis=1,keepdims=True))
    cap=np.deg2rad(.5*limit)
    step=rotation*(cap*np.tanh(size/cap)/size)
    motion=Rotation.from_rotvec(step).as_matrix().reshape(-1,2,3,3)
    for p,r in zip(poses,motion):
        p.r[neck]=p.r[chest]@r[0]
        p.r[head]=p.r[neck]@r[1]
        p.p[head]=p.p[neck]+p.r[neck]@a.rel[head]


def export_review(a,clips,quantize):
    """Measure the final closed cabinet, sleeves and shoulders."""
    import inspect_motion
    return inspect_motion.packet_review(a,clips,quantize)


def apply(a,source,clips):
    if a.kind!='biped' or 'case' not in a.aux.get('torso',{}):return
    root=Path(source).parent.parent.parent
    if not eligible(a,root) or Path(source).stem!=a.key:return
    if hasattr(a,'_ornament') or len(clips)!=51:return
    if any(name not in a.index for name in ('waist','chest','neck','head')):return
    if (a.index['head']!=4 or a.parent[4]!=3 or a.parent[3]!=2 or
        a.index['neck']!=3 or a.index['chest']!=2 or np.isin(a.parent[5:],[3,4]).any()):return
    # Eye controls and expression decals reference the original vertex
    # numbers, so do not edit a body using either extra stream.
    eye=root/'Expressions'/a.key/'socket.json'
    binding=root/'binding.json'
    if not binding.is_file() or not eye.is_file() or json.loads(eye.read_bytes()).get('enabled') is not False:return
    receipt=json.loads(binding.read_bytes())
    if (receipt.get('id')!=a.key or not receipt.get('verified') or receipt.get('generator')!='TRELLIS.2'
        or type(receipt.get('index')) is not int):return
    pic=root/'Concepts'/(str(receipt['index'])+'.png')
    if not pic.is_file() or not gaps(cv2.imread(str(pic),cv2.IMREAD_UNCHANGED)):return
    params=detect(a.surface(),a.aux['torso'],a.h)
    if not params:return
    import pack,influences
    finish.prepare(a)
    src=a.surface()
    if len(src['v'])>180000 or len(src['f'])>270000:return
    edited=build(a,src,params)
    if not edited:return
    m,retain,loc,count=edited
    brace(a,m)
    before=influences.quantize(a)
    region=(before*influences.face(a)).sum(1)[retain]
    if not np.array_equal(m['bind_vital'][:len(retain)],region):return
    color,maps=[layer.copy() for layer in pack.textures(a,source)]
    cover(color,maps,loc,params['paint'])
    m['tex']=color
    a.m=finish.shading(m)
    a._ornament=(color,maps)
    if hasattr(a,'soles'):del a.soles
    frame(a,clips)
    return dict(removed_triangles=count,added_triangles=len(m['f'])-len(src['f'])+count,
                occupied_gap_faces=params['white_faces'],original_vertices=len(src['v']),
                final_vertices=len(m['v']),preserved_vertices=len(retain),turn_limit_deg=12.)
