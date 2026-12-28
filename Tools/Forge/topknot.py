"""A compact updo pinned at its measured hair tie.

Use the dip in the reconstructed silhouette as a collar. Only the cap
above this collar can turn. The pivot and direction come from this head.
"""
import re
import numpy as np


def locate(a):
    if a.kind!='biped' or 'head' not in a.index:return
    prompt=a.spec.get('prompt','')
    if not re.search(r'\b(pony[ -]?tail|top[ -]?knot|hair bun|high bun|afro puff|high puff)\b',prompt,re.I):
        return
    if any(name.startswith(('tuft','braid')) for name in a.names):return
    # A helmet, double buns or pigtails need their own attachment points.
    if re.search(r'\b(hat|helmet|beret|twin|double|tiara|cap|crown)\b',prompt,re.I):return
    m=a.surface()
    head=a.at('head')
    p=m['v']-head
    high=p[:,2].max()
    if not .22*a.h<high<.46*a.h:return
    near=p[(p[:,2]>.28*high)&(p[:,2]<.44*high)]
    top=p[p[:,2]>.88*high]
    if min(len(top),len(near))<85:return
    middle=np.quantile(near,[.04,.96],axis=0).mean(0)
    middle[1]=0.
    summit=np.median(top,axis=0)
    if abs(summit[1])>.034*a.h:return
    axis=summit-middle
    axis[1]=0.
    axis/=np.linalg.norm(axis)
    if axis[0]>.1 or axis[2]<.65:return
    forward=np.cross([0.,1.,0.],axis)
    t=(p-middle)@axis
    depth=(p-middle)@forward
    scale=t.max()
    t/=scale
    profile=[]
    for s in np.arange(.19,.82,.021):
        mask=np.abs(t-s)<.034
        if mask.sum()<22:return
        left,right=np.quantile(p[mask,1],[.03,.97])
        if left>0. or right<0.:return
        profile.append((s,right-left))
    # Width along the lateral axis is stable when the puff overlaps
    # the back of the skull in a side view.
    tie,width=min((x for x in profile if .296<=x[0]<=.509),key=lambda x:x[1])
    up=max(y for x,y in profile if x>tie+.083)
    down=max(y for x,y in profile if x<tie-.083)
    if not .048*a.h<width<.197*a.h or up<width*1.16 or down<width*1.09:return
    ids=np.flatnonzero(t>tie)
    cloud=p[ids]
    if (np.ptp(cloud[:,1])>.342*a.h or cloud[:,2].min()<.067*a.h or
        abs(np.median(cloud[:,1]))>.032*a.h or np.ptp(depth[ids])>.338*a.h):return
    joints=m['joints'][ids]
    mass=(m['weights'][ids]*(joints==a.index['head'])).sum(1)
    if np.min(mass)<.94:return
    span=(.993-tie)*scale
    origin=middle+head
    base=origin+axis*tie*scale
    link=dict(joints=base+np.array([0.,.247,.526])[:,None]*axis*span,
              tip=base+axis*span,length=float(span),style='puff')
    return dict(link=link,ids=ids,origin=origin,axis=axis,normal=forward,
                scale=scale,tie=tie,span=span,profile=width)


def install(a,clips):
    fit=locate(a)
    if fit is None:return a,clips,[]
    from secondary import bend
    import copy
    bank={key:dict(c,poses=[copy.copy(p) for p in c['poses']]) for key,c in clips.items()}
    stats=bend(a,bank,fit['link'],0,fit['ids'])
    stats.update(style='puff',points=len(fit['ids']),tie=round(float(fit['tie']),4),
                 width_cm=round(float(fit['profile']),3))
    a._updo=fit
    for clip in bank.values():
        for frame in clip['poses']:
            frame.a=a
            frame.idx=a.index
    return a,bank,[stats]


def shade(a,image):
    """Pull an isolated skin-coloured splat back to the neighbouring dark hair."""
    fit=getattr(a,'_updo',None)
    if fit is None:return image
    prompt=a.spec.get('prompt','')
    if not re.search(r'\b(dark|black)\b',prompt,re.I):return image
    if re.search(r'\b(bow|ribbon|hairband|scrunchie|clip|dyed|highlights|streaks)\b',prompt,re.I):
        return image
    import orbitshade
    axis=fit['axis']
    front=fit['normal']
    scale=fit['scale']
    center=fit['origin']+(.45*axis+.265*front)*scale
    frame=np.column_stack(([0.,1.,0.],axis,front))
    coords=orbitshade.coordinates(a.surface(),image,frame,center,scale)
    if coords is None:return image
    rows,cols,pos=coords
    u,t,w=(pos+[0.,.45,.265]).T
    rgb=image[rows,cols].astype('d')
    r,g,b=rgb.T
    crop=(abs(u)<.231)&(t>.31)&(t<.62)&(w>.03)
    hair=(abs(u)<.183)&(t>.313)&(t<.423)&(w>.235)
    if hair.sum()<180:return image
    base=np.quantile(rgb[hair],.55,axis=0)
    if max(base)>64:return image
    tie=crop&(r>90)&(g<r*.33)&(b<r*.65)
    if tie.sum()>crop.sum()*.005:return image
    hot=crop&(r>102)&(g>.34*r)&(g<.795*r)&(b<.62*r)
    if not .005*crop.sum()<hot.sum()<.22*crop.sum():return image
    bounds=np.percentile(pos[hot],[1,99],axis=0)
    if np.ptp(bounds[:,0])>.25 or np.ptp(bounds[:,1])>.18:return image
    fit['discoloration']=np.median(np.c_[u,t,w][hot],axis=0)
    # Use a local mask in object space so the correction is continuous
    # across UV seams and cannot bleed to the eyebrows or the ears.
    curve=orbitshade.curve
    blend=curve((.159-abs(u))/.047)*curve((w-.147)/.07)
    blend*=curve((t-.391)/.055)*curve((.613-t)/.059)
    blend*=np.maximum(curve((r-base[0]-.65*(b-base[2])-6.)/32.),curve((r-.89*base[0])/25.))
    i=np.where(blend>.001)[0]
    tone=np.clip(.8+(g[i]-base[1])*.008,.78,1.56)
    target=base[None]*tone[:,None]
    out=image.copy()
    out[rows[i],cols[i]]=np.rint(rgb[i]+(target-rgb[i])*blend[i,None]).astype('u1')
    # Extend corrected pigment only into the matching warm bleed at
    # chart boundaries, preserving pixels elsewhere in the atlas.
    import cv2
    stamp=np.zeros(out.shape[:2],'u1')
    warm=i[blend[i]>.77]
    stamp[rows[warm],cols[warm]]=1
    y,x=np.nonzero(cv2.dilate(stamp,np.ones((7,7),'u1'))-stamp)
    first,second,third=out[y,x].astype('d').T
    marked=(first>64)&(second>.34*first)&(second<.805*first)&(third<.77*first)
    out[y[marked],x[marked]]=np.rint(1.21*base).astype('u1')
    return out

def concept_ribbon(path):
    """Find a single small red tie in the top centre of an upright source."""
    import cv2
    if not path.is_file():return
    ref=cv2.imread(str(path),cv2.IMREAD_UNCHANGED)
    if ref is None or ref.ndim!=3 or ref.shape[2]!=4:return
    h,w=ref.shape[:2]
    y,x=np.nonzero(ref[...,3]>201)
    if not len(y):return
    height=y.max()-y.min()
    if height<200:return
    rgb=ref[y,x,:3][:,::-1].astype(float)
    r,g,b=rgb.T
    mask=(y<y.min()+.19*height)&(r>60)&(2.6*g<r)&(1.65*b<r)
    if mask.sum()<.000028*height**2:return
    left,right=np.quantile(x[mask],[.01,.99])
    top,base=np.quantile(y[mask],[.01,.99])
    if abs((left+right)*.5/w-.5)>.034:return
    width=(right-left)/height
    thickness=(base-top)/height
    if not .017<width<.064 or not .002<thickness<.013 or width<2.4*thickness:return
    return dict(color=np.quantile(rgb[mask],.95,axis=0),width=width,thickness=thickness)


def ribbon(a,source):
    """Fit a soft rolled elastic to a tie present in the drawing but lost in the bake."""
    from pathlib import Path
    from pack import textures
    fit=getattr(a,'_updo',None)
    if fit is None:return
    concept=Path('Art/Concepts')/(source.stem+'.png')
    if not concept.is_file():return
    art=concept_ribbon(concept)
    if art is None:return
    rgb,surface=textures(a,source)
    if 'discoloration' not in fit:return
    # Take the original highlight hue from the drawing. Use a texel
    # surrounded by that fabric colour so all atlas UVs remain untouched.
    import cv2
    r,g,b=rgb.astype('f').transpose(2,0,1)
    target=art['color']
    swatch=(r>122)&(g<r*.36)&(b<r*.39)
    if not swatch.any():return
    interior=cv2.distanceTransform(swatch.astype('u1'),cv2.DIST_L2,5)
    rows,cols=np.nonzero(interior>=max(5.,np.amax(interior)*.55))
    if not len(rows):return
    dist=np.linalg.norm(rgb[rows,cols]-target,axis=1)
    idx=np.argmin(dist)
    if dist[idx]>83:return
    row,col=rows[idx],cols[idx]
    material=[(col+.5)/rgb.shape[1],(row+.5)/rgb.shape[0]]
    m=a.surface()
    axis,forward,origin,scale=(fit[k]for k in ('axis','normal','origin','scale'))
    side=np.array([0.,1.,0.])
    u,t,d=fit['discoloration']
    if abs(u)>.031 or not .466<t<.569 or d<.187:return
    t+=.005
    p=(m['v']-origin)/scale
    band=(abs(p[:,1])<.055)&(abs(p@axis-t)<.024)
    if band.sum()<11:return
    depth=np.quantile((p@forward)[band],.975)
    if not .21<depth<.42:return
    # Match the cap's existing weights at the top of the collar so the
    # elastic cannot slip when the character whips her head around.
    v,w=48,12
    a0,a1=np.meshgrid(np.arange(v)*2*np.pi/v,np.arange(w)*2*np.pi/w,indexing='ij')
    ct,st=np.cos(a0.ravel())[:,None],np.sin(a0.ravel())[:,None]
    cb,sb=np.cos(a1.ravel())[:,None],np.sin(a1.ravel())[:,None]
    major=np.clip(.702*art['width']*a.h,.068*scale,.125*scale)
    minor=np.clip(.65*art['thickness']*a.h,.011*scale,.023*scale)
    # Tilt the loop so its front follows the slope of the hairline
    # and its sides run into the hair. Compress stray scan fragments
    # into the collar before adding the continuous cloth edge.
    pitch=.515
    radial=forward*np.cos(pitch)+axis*np.sin(pitch)
    height=axis*np.cos(pitch)-forward*np.sin(pitch)
    center=origin+axis*(t+.020)*scale+forward*(depth*scale-.043*scale-.83*minor)-radial*major
    radius=radial*ct+side*st
    n=radius*cb+height*sb
    points=center+major*radius+n*minor
    tangent=side*ct-radial*st
    smooth=lambda x:np.square(np.clip(x,0.,1.))*(3.-2.*np.clip(x,0.,1.))
    s,z=p@axis,p@forward
    near=smooth((s-.378)/.059)*smooth((.608-s)/.041)*smooth((.169-np.abs(p[:,1]))/.052)
    wedge=np.maximum(0.,z-(.321-.86*(s-.476)-1.49*p[:,1]**2))
    m['v']-=((near*wedge*.99*scale)[:,None]*forward).astype(m['v'].dtype)
    # Soften the broken edge of the printed band. Solve only in the
    # sliver between the swept hair and the curls. Share a displacement
    # across texture corners so the strip cannot open a crack.
    from scipy.sparse import coo_matrix
    _,base,weld=np.unique(m['v'].round(4),axis=0,return_index=True,return_inverse=True)
    weld=weld.ravel()
    mobile=(near*smooth((z-.148)/.068))[base]
    vertices=m['v'][base].astype(float)
    triangles=weld[m['f']]
    graph=coo_matrix((np.ones(triangles.size),(triangles.ravel(),np.roll(triangles,1,axis=1).ravel())),
                      shape=(len(base),len(base))).tocsr()
    graph=graph+graph.T
    rows=np.flatnonzero(mobile>0.)
    link=graph[rows]
    average=link.multiply(1./np.maximum(1.,np.asarray(link.sum(1)))).tocsr()
    for _ in range(2):
        vertices[rows]+=.61*mobile[rows,None]*(average@vertices-vertices[rows])
    m['v']+=(vertices-m['v'][base])[weld].astype(m['v'].dtype)
    i=np.arange(v*w).reshape(v,w)
    j=np.roll(i,-1,axis=0)
    quads=np.column_stack([x.ravel()for x in (i,j,np.roll(j,-1,1),np.roll(i,-1,1))])
    faces=quads[:,[[0,1,2],[2,3,0]]].reshape(-1,3)
    first=len(m['v'])
    joint=a.index['tuft0_0']
    s=np.interp((t-fit['tie'])*scale/fit['span'],[.05,.267,.563,.935],[0.,1.,2.,3.])
    weights=np.maximum(1.-np.abs(s-np.arange(4)),0.)
    weights=weights**2*(3.-2.*weights)
    order=np.argsort(-weights)
    mass=int(np.rint(weights[0]*255.))
    values=dict(v=points,n=n,tan=np.c_[tangent,np.ones(v*w)],uv=np.tile(material,(v*w,1)),
        joints=np.tile(np.array([a.index['head'],joint,joint+1,joint+2])[order],(v*w,1)),
        weights=np.tile(weights[order],(v*w,1)),bind_vital=np.full(v*w,mass),f=faces+first)
    for field,value in values.items():
        if field in m:m[field]=np.concatenate([m[field],value.astype(m[field].dtype)])
    # Remove only detached shards inside the replaced patch. UV splits
    # along the main shell are never detached geometry.
    from scipy.sparse import coo_matrix,csgraph
    _,index=np.unique(m['v'].round(4),axis=0,return_inverse=True)
    index=index.ravel()
    tri=index[m['f']]
    edges=coo_matrix((np.ones(tri.size,'u1'),(tri.ravel(),np.roll(tri,1,axis=1).ravel())),
                     shape=(index.max()+1,index.max()+1)).tocsr()
    count,labels=csgraph.connected_components(edges,directed=False)
    inside=(np.abs(p[:,1])<.126)&(s>.38)&(s<.592)&(z>.149)
    inside=np.r_[inside,np.zeros(v*w,bool)]
    component=labels[index]
    sizes=np.bincount(component)
    crumbs=(np.bincount(component,inside)==sizes)&(sizes<52)
    if crumbs.any():
        keep=~crumbs[component]
        remap=np.cumsum(keep)-1
        faces=m['f']
        m['f']=remap[faces[keep[faces].all(1)]].astype(faces.dtype)
        for k in values:
            if k in m and k!='f':m[k]=m[k][keep]
    return dict(color=rgb[row,col].tolist(),fragments=int(crumbs.sum()),radius_cm=round(float(major),4),
                thickness_cm=round(float(2*minor),4),vertices=v*w)
