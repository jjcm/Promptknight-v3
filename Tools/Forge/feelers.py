"""Recover broken pairs of thin insect antennae from the final TRELLIS.2 surface.

Require both a compatible design and actual disconnected head-bound samples
on two matching arcs. Keep complete sculpts, speculative shapes and asymmetric
crowns intact. Work in bind-space centimetres after the camera solve so a
repair doesn't invalidate the tracked silhouette or the actor's face plates.
"""
import re
import numpy as np
from scipy.sparse import coo_matrix, csgraph
from scipy.spatial import cKDTree

FIELDS=("v","n","uv","tan","weights","joints","bind_vital")

def unit(x):
    return x/np.maximum(1.e-10,np.linalg.norm(x,axis=-1,keepdims=True))

def palette(m,ids):
    image=m['tex']
    xy=np.minimum(np.maximum(m['uv'][ids]*image.shape[0],0),image.shape[0]-1).astype(int)
    return image[xy[:,1],xy[:,0]].astype(float)

def graph(a):
    m=a.surface()
    v,first,reverse=np.unique(m['v'].round(3),axis=0,return_index=True,return_inverse=True)
    reverse=reverse.ravel()
    f=reverse[m['f']]
    adj=coo_matrix((np.ones(f.size),(f.ravel(),np.roll(f,1,axis=1).ravel())),shape=(len(v),)*2)
    n,group=csgraph.connected_components(adj,directed=False)
    neck=(m['joints'][first]==a.index['head'])
    share=np.sum(m['weights'][first]*neck,axis=1)
    labels=np.arange(n)
    sizes=np.bincount(group)
    hero=int(np.bincount(group,weights=share).argmax())
    head=(group==hero)&(share>.98)
    if head.sum()<160:return
    # Only isolated chips that follow the head throughout the motion.
    chips=(labels!=hero)&(sizes<=800)&(np.bincount(group,weights=(share<.995))==0)
    return v.astype(float),first,reverse,group,head,chips

def trace(p,shell,side,h):
    """Fit a tapering arc through independent fragments, in anatomical space."""
    if len(p)<20:return
    low=p[:,2].min()
    extent=np.ptp(p[:,2])
    if not .135*h<extent<.62*h:return
    v=(p[:,2]-low)/extent
    # Equal influence per height bin so a densely sampled tip cannot
    # pull a long, sparse shank away from its natural course.
    bins=np.minimum((v*12).astype(int),11)
    if len(np.unique(bins))<4:return
    weight=1/np.sqrt(np.bincount(bins)[bins])
    coeff=np.polyfit(v,p[:,:2],2,w=weight)
    def axis(t):
        return np.column_stack([np.polyval(c,t) for c in coeff.T]+[low+extent*t])
    dist=np.linalg.norm(axis(v)-p,axis=1)
    if np.quantile(dist,.96)>.016*h:return
    base=axis(np.array([0]))[0]
    tip=axis(np.array([1]))[0]
    if (tip[1]-base[1])*side<.025*h or abs(tip[1])>.38*h:return
    # Root the curve in solid, rigid head geometry on its own side.
    allowed=shell[(shell[:,1]*side>=.021*h)&(shell[:,2]<low)]
    if not len(allowed):return
    forward=unit(base-axis(np.array([.06]))[0])
    off=allowed-base
    score=np.linalg.norm(off,axis=1)+.88*np.linalg.norm(off-(off@forward)[:,None]*forward,axis=1)
    at=allowed[score.argmin()]
    distance=np.linalg.norm(at-base)
    if distance>.185*h:return
    centre=shell.mean(0)
    inward=unit(centre-at)
    root=at+.016*h*inward
    if abs(root[1])<.012*h:return
    # Extend the polynomial a little below the lowest broken sample, then
    # blend to the skull without kinks. A tiny sweep gives the socket girth.
    y=(root[2]-low)/extent
    if not -.65<y<-.01:return
    x=np.linspace(y,1.,41)
    curve=axis(x)
    u=np.clip((.28-x)/(.28-y),0,1)
    curve+=(root-curve[0])*u[:,None]**2
    if np.any(curve[:,1]*side<.008*h):return
    tangent=unit(np.diff(curve,axis=0))
    if (tangent[1:]*tangent[:-1]).sum(1).min()<.964:return
    if np.max(np.linalg.norm(np.diff(curve,axis=0),axis=1))>.032*h:return
    errors=cKDTree(curve).query(p)[0]
    if np.quantile(errors,.9)>.022*h:return
    return curve,float(np.quantile(dist,.55)),float(distance),float(np.quantile(errors,.95))

def strands(a,parts):
    v,first,reverse,group,head,chips=parts
    h=a.h
    shell=v[head]
    height=np.quantile(shell[:,2],.994)
    median=np.median(shell,axis=0)
    # Tall intact antennae already raise the top of the head component.
    if v[:,2].max()-height<.108*h:return
    good=(v[:,2]>height-.032*h)&(v[:,0]>median[0]-.045*h)
    usable=chips & (np.bincount(group,weights=~good)==0)
    # Do not pick up surface wrinkles split by a UV seam.
    candidates=np.flatnonzero(usable[group])
    if len(candidates)<40:return
    anchored=np.unique(group[candidates[cKDTree(shell).query(v[candidates])[0]<.009*h]])
    usable[anchored]=False
    axes=[]
    for side in (-1,1):
        keep=usable&(np.bincount(group,weights=v[:,1]*side<=.004*h)==0)
        pieces=keep[group]
        if not 2<=keep.sum()<=42 or pieces.sum()>910:return
        fit=trace(v[pieces],shell,side,h)
        if fit is None:return
        axes.append((fit,keep))
    negative,positive=[data[0][0] for data in axes]
    apart=np.linalg.norm(negative*[1.,-1.,1.]-positive,axis=1)
    if np.quantile(apart,.88)>.042*h:return
    chosen=axes[0][1]|axes[1][1]
    used=chosen[group]
    colors=palette(a.surface(),first[used])
    color=np.median(colors,axis=0)
    # Estimate the section from reconstructed chips subject to a minimum
    # projected width, so the shank survives ordinary gameplay distances.
    radius=np.clip(np.mean([t[0][1] for t in axes])*1.42,h*.0078,h*.012)
    stats=dict(components=int(chosen.sum()),samples=int(used.sum()),radius_cm=round(float(radius),3),
               roots=[c[0].round(3).tolist() for c in (negative,positive)],
               tips=[c[-1].round(3).tolist() for c in (negative,positive)],
               p95_fit_cm=round(max(x[0][-1] for x in axes),4))
    return [negative,positive],radius,color,used[reverse],stats


def tie(a,parts):
    """Seat a detached scarf end in the matching cloth, with its original UVs."""
    spec=a.spec.get("prompt","")
    if not re.search(r"\b(?:neckerchief|kerchief|bandana|scarf|bowtie|bow tie)\b",spec,re.I):return
    m=a.surface()
    v,first,reverse,group,head,chips=parts
    h=a.h
    anchor=a.at("head")
    chosen=[]
    sizes=np.bincount(group)
    for component in np.flatnonzero(chips & (sizes>50) & (sizes<600)):
        rows=group==component
        p=v[rows]
        width=np.ptp(p,axis=0)
        centre=p.mean(0)
        if not (50<len(p)<600 and .037*h<width[2]<.17*h and
                .023*h<width[1]<.15*h and abs(centre[1])<.022*h and
                .06*h<anchor[2]-centre[2]<.26*h and centre[0]>anchor[0]):continue
        nearby=(~rows)&(np.linalg.norm(v-centre,axis=1)<.4*h)
        if not nearby.any():continue
        d=cKDTree(v[nearby]).query(p)[0]
        if not .023*h<d.min()<.103*h:continue
        cloth=np.median(palette(m,first[rows]),axis=0)
        surface=head&(v[:,2]>=p[:,2].max())&(np.abs(v[:,1])<.06*h)
        if not surface.any():continue
        color=palette(m,first[surface])
        match=v[surface][np.linalg.norm(color-cloth,axis=1)<75]
        if len(match)<18:continue
        end=p[p[:,2]>p[:,2].max()-.18*width[2]].mean(0)
        match=match[np.argsort(np.linalg.norm(match-end,axis=1))[:12]]
        seam=match.mean(0)
        gap=np.linalg.norm(seam-end)
        if gap>.11*h or gap>1.6*d.min():continue
        shift=seam-end+unit(seam-end)*.006*h
        shifted=p+shift
        after=cKDTree(v[head]).query(shifted)[0]
        if np.min(after)>.007*h:continue
        chosen.append((rows[reverse],shift,dict(before_cm=round(float(d.min()),3),after_cm=round(float(after.min()),3))))
    if len(chosen)==1:
        rows,shift,detail=chosen[0]
        m["v"][rows]+=shift
        return detail

def tube(curve,radius,head,rows,width):
    """Parallel-transport a round section with a small socket and rounded tip."""
    n=14
    theta=2*np.pi*np.arange(n)/n
    along=np.linspace(0.,1.,len(curve))
    forward=unit(np.gradient(curve,axis=0))
    pole=np.array([0.,1.,0.])
    up=[]
    for direction in forward:
        pole=unit(pole-(direction@pole)*direction)
        up.append(pole)
    up=np.asarray(up)
    across=np.cross(forward,up)
    scale=np.interp(along,[0,.075,.11,.18,.70,.89,.955,1.],[1.33,1.33,1.05,.94,.77,.68,.94,.44])
    normal=up[:,None,:]*np.cos(theta)[None,:,None]+across[:,None,:]*np.sin(theta)[None,:,None]
    ring=curve[:,None,:]+radius*scale[:,None,None]*normal
    verts=np.vstack([ring.reshape(-1,3),curve[0]-.18*radius*forward[0],curve[-1]+.26*radius*forward[-1]])
    outer=np.vstack([normal.reshape(-1,3),-forward[0],forward[-1]])
    tangent=unit(np.cross(outer,np.eye(3)[np.abs(outer).argmin(1)]))
    station=np.r_[np.repeat(along,n),0.,1.]
    around=np.r_[np.tile(np.cos(theta),len(curve)),0.,0.]
    uv=np.column_stack([.08+.84*station,1.-rows*(.51+.22*around)/width])
    faces=[]
    for j in range(n):
        nxt=(j+1)%n
        for i in range(len(curve)-1):
            lo=i*n+j
            hi=i*n+nxt
            # Unreal uses clockwise triangles. Match the source index buffer.
            faces.extend(((lo,lo+n,hi),(hi,lo+n,hi+n)))
        off=(len(curve)-1)*n
        faces.extend(((len(verts)-2,j,nxt),(len(verts)-1,off+nxt,off+j)))
    return dict(v=verts,f=np.asarray(faces),n=outer,uv=uv,tan=np.column_stack([tangent,np.ones(len(verts))]),
                joints=np.tile([head,0,0,0],(len(verts),1)),weights=np.tile([1,0,0,0],(len(verts),1)),
                bind_vital=np.full(len(verts),255))

def repair(a,maps):
    if a.kind!="crawler":return
    design=a.spec.get("prompt","")+" "+a.spec.get("original","")
    if not re.search(r"\b(?:antenn(?:a|ae|as)|feelers?|crickets?|grasshoppers?|katydids?|locusts?)\b",design,re.I):return
    if re.search(r"\b(?:floating|detached|orbiting|disconnected|broken|levitating)\b",design,re.I):return
    if re.search(r"\b(?:no|without)\s+(?:antenn(?:a|ae|as)|feelers?)\b",design,re.I):return
    parts=graph(a)
    if parts is None:return
    result=strands(a,parts)
    if result is None:return
    curves,radius,color,remove,stats=result
    m=a.surface()
    if len(m['v'])>155000 or len(m['f'])>143000:return
    rgb,surface=maps()
    height,width=rgb.shape[:2]
    assert height==width and surface.shape==(height,width,4)
    scarf=tie(a,parts)
    if scarf:stats['scarf']=scarf
    # Remove only the disconnected chips. Existing wrap islands, positions
    # and the 4-weight classification of every other vertex stay unchanged.
    faces=m['f'][~remove[m['f']].any(1)]
    keep,ids=np.unique(faces,return_inverse=True)
    m['f']=ids.reshape(-1,3).astype(faces.dtype)
    for field in FIELDS:
        if field in m:m[field]=m[field][keep]
    rows=max(16,round(height*.015625))
    m['uv'][:,1]*=1.-rows/height
    x=(np.arange(width)/width-.08)/.84
    # Subtle cross rings and a shinier bulb. Pick the local material from
    # the recovered tips so a pale antenna stays pale on the new mesh.
    tint=np.clip(color,10,238)[None,:]
    t=np.clip(x,0,1)
    grain=np.maximum(0,np.cos(t*2.*np.pi*13.))**6
    level=1.09-.35*t-.10*grain+.22*np.exp(-((t-.955)/.043)**2)
    strip=np.clip(tint*level[:,None]+[3,5,6],0,255)
    rough=132.+23.*grain-33.*np.exp(-((t-.955)/.057)**2)
    coating=np.column_stack([np.full((width,2),128),rough,np.full(width,21)])
    def extend(image,patch):
        import cv2
        return np.vstack([cv2.resize(image,(width,height-rows),interpolation=cv2.INTER_AREA),
                           np.tile(patch.astype('u1'),(rows,1,1))])
    m['tex']=extend(rgb,strip)
    a._ornament=(m['tex'],extend(surface,coating))
    sections=[]
    for curve in curves:
        piece=tube(curve,radius,a.index['head'],rows,width)
        start=len(m['v'])
        m['f']=np.vstack([m['f'],(piece['f']+start).astype(m['f'].dtype)])
        for field in FIELDS:
            if field in m:m[field]=np.concatenate([m[field],piece[field].astype(m[field].dtype)])
        sections.append((curve,np.arange(start,len(m['v']))))
    stats['new_faces']=len(m['f'])-len(faces)
    stats['head_bound']=True
    return stats,sections

def install(a,source):
    from pack import textures
    result=repair(a,lambda:textures(a,source))
    if result:return result[0]
