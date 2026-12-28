"""Back a thin flight membrane with an interior sheet fitted between its two skins.

Projection is only used at bind time. Each added vertex has four ordinary
bone weights, a rest normal, tangent and texture coordinate. Do not patch
gaps between feathers, loose accessories, deliberately torn or lace wings.
"""
import argparse,json,re,shutil
from pathlib import Path
import cv2
import numpy as np
import scipy.ndimage as ndi
from scipy.spatial import cKDTree
import pose,studio

def applicable(a):
    text=a.spec.get("original","").casefold()
    return (a.kind=="ray" and a.spec.get("winged") and
        re.search(r'\b(?:bats?|flying fox|batlike|batwing\w*|membranes?|webbing|webbed|leathery)\b',text) and
        not re.search(r'\b(?:torn|tattered|holes?|shredded|lacy|lace|feathered|ragged|ripped|skeleton|skeletal|perforated)\b',text))

def axes(v,span):
    # Average the local chord. A swept-back or cupped wing can have
    # very different pitch and sweep. Remove sweep before measuring pitch.
    across=np.abs(v[:,1]/span)
    xz=[]
    for t in np.arange(.145,.456,.018):
        part=v[np.abs(across-t)<.009][:,[0,2]]
        if len(part)>15:xz.append(part-np.median(part,0))
    if not xz:return
    cov=np.cov(np.concatenate(xz).T)
    lam,vec=np.linalg.eigh(cov)
    if lam[0]>.42*lam[1]:return
    x,z=vec[:,-1]*np.sign(vec[0,-1])
    if abs(x)<.42:return
    return np.array([[0.,x,-z],[1.,0.,0.],[0.,z,x]])

def lining(a,source,steps):
    span=a.size[1]
    v=source['v']
    cam=axes(v,span)
    if cam is None:return
    res=span/(steps*4)
    center=(v.max(0)+v.min(0))*.5
    w,h=(steps*4+32,8*int(np.ceil(np.max(abs((v-center)@cam[:,1]))/(4*res)))+32)
    if h>w:return
    upper,z=studio.project(source,w,h,cam,res,h*.5,center,flat=True)
    lower,opp=studio.project(source,w,h,cam*[1.,1.,-1.],res,h*.5,center,flat=True)
    ready=np.isfinite(z)&np.isfinite(opp)
    # Eliminate small through-holes, with a radius proportional to span.
    # Erode the outside half a grid cell to preserve the traced contour.
    window=int(round(.0134*steps*4))
    disk=cv2.getStructuringElement(cv2.MORPH_ELLIPSE,(2*window+1,2*window+1))
    closed=cv2.morphologyEx(ready.astype(np.uint8),cv2.MORPH_CLOSE,disk)
    broad=cv2.erode(closed,np.ones((7,7),'u1'))
    # Large isolated internal holes can be design features. Dilation
    # is limited even if an open boundary is completely surrounded.
    lines=np.arange(w)-w*.5
    radius=max(a.aux['wing']['radius']*1.06,span*.104)
    eligible=broad.astype(bool)&(np.abs(lines*res)>=radius)
    if not eligible.any():return
    good=ready&(np.abs(lines*res)>=radius-.015*span)
    if good.sum()<steps*steps*.41:return
    depth=np.zeros_like(z)
    depth[good]=.5*(z[good]-opp[good])
    # Fill and smooth the depth field, preserving a light bend around
    # creature-specific ribs and scallops on the trailing edge.
    smooth=lambda arr:ndi.gaussian_filter(arr,4.,mode='nearest')
    den=smooth(good.astype('f'))
    d=smooth(depth)/np.maximum(den,.00001)
    eligible&=den>.0001
    row,col=np.mgrid[0:h:4,0:w:4]
    y,x=row.flatten(),col.flatten()
    p=center+np.stack(((x-.5*w)*res,(y-.5*h)*res,d[y,x]),1)@cam.T
    grid=np.arange(len(x)).reshape(row.shape)
    aa,bb,cc,dd=[q.ravel() for q in (grid[:-1,:-1],grid[:-1,1:],grid[1:,:-1],grid[1:,1:])]
    f=np.vstack([np.stack(tri,1) for tri in [(aa,bb,cc),(bb,dd,cc)]])
    f=f[eligible[y,x][f].all(1)]
    if not len(f):return
    # Steep changes indicate a rib crossing folded skin or a second
    # object in projection. Keep the two regions independent.
    f=f[np.ptp(d[y,x][f],axis=1)<res*7.6]
    if not len(f):return
    use,rev=np.unique(f,return_inverse=True)
    f=rev.reshape(-1,3)
    x,y,p=x[use],y[use],p[use]
    # Interpolate at welded points. UV duplicates and the individual
    # faces placed by stitch should carry no extra vote.
    cloud,anchor=np.unique(np.round(v,4),axis=0,return_index=True)
    dist,near=cKDTree(cloud).query(p,k=16)
    ids=anchor[near]
    scale=np.maximum(res*2.,dist[:,4])
    kernel=np.exp(-(dist/scale[:,None])**2)
    kernel/=kernel.sum(1)[:,None]
    total=np.zeros((len(p),len(a.names)))
    np.add.at(total,(np.arange(len(p))[:,None,None],source['joints'][ids]),kernel[:,:,None]*source['weights'][ids])
    j=np.argsort(-total,axis=1)[:,:4]
    wt=np.take_along_axis(total,j,axis=1)
    wt/=wt.sum(1)[:,None]
    # Column tangent and surface normal in character space. Clockwise
    # triangle order matches the rest of the captured skin.
    dy,dx=np.gradient(d,res)
    unit=lambda vec:vec/np.linalg.norm(vec,axis=1,keepdims=True)
    n=unit(cam[:,2]-dx[y,x,None]*cam[:,0]-dy[y,x,None]*cam[:,1])
    tan=unit(cam[:,0]+dx[y,x,None]*cam[:,2])
    # With a single sheet the underside can inherit the brighter
    # lighting of the opposite side. Carry the paint and normals of
    # each side separately. Stop spreading at thick joints and ribs.
    crop=max(0,int(y.min())-14)
    end=min(h,int(y.max())+15)
    rows=116
    uv=np.stack(((x+.5)/w,(y+.5-crop)/(end-crop)),1)
    colors=[]
    for paint in (upper,lower):
        pigment=paint[:,:,:3].astype('f')*good[:,:,None]
        pigment=ndi.gaussian_filter(pigment,(3.,3.,0.))/np.maximum(ndi.gaussian_filter(good.astype('f'),3.)[:,:,None],.00001)
        colors.append(cv2.resize(pigment[crop:end],(len(source['tex']),rows),interpolation=cv2.INTER_AREA))
    tex=np.concatenate(colors)
    half=span*.0034
    tan=np.column_stack((tan,-np.ones(len(p))))
    return dict(v=np.concatenate((p+half*n,p-half*n)),f=np.concatenate((f,len(p)+f[:,::-1])),
                weights=np.tile(wt,(2,1)),joints=np.tile(j,(2,1)),
                n=np.concatenate((n,-n)),tan=np.concatenate((tan,tan*[1.,1.,1.,-1.])),
                uv=np.vstack([uv*[1.,.5],uv*[1.,.5]+[0.,.5]]),
                tex=np.uint8(np.clip(tex+.5,0,255)))

def build(a,steps=254):
    if not applicable(a):return
    src=a.surface()
    notes=a.folder/'undercoat.json'
    info=json.loads(notes.read_text()) if notes.is_file() else {}
    if 'lining' in info:return
    part=lining(a,src,steps)
    if part is None:return
    h=len(src['tex'])
    rows=len(part['tex'])
    prior=info.get('rows',0)
    if (rows+prior>.36*h or len(part['v'])+len(src['v'])>=158000 or
            len(part['f'])+len(src['f'])>=142000):return
    # Leave all original indices unchanged. The final block of duplicate
    # stitch corners must remain last for the animation-space stress test.
    ends=info.get('stitch',{}).get('triangles',0)
    idx=len(src['v'])-3*ends
    tri=len(src['f'])-ends
    if ends:assert np.array_equal(src['f'][tri:].ravel(),np.arange(idx,len(src['v'])))
    m=dict(src)
    m['uv']=src['uv']*np.array([1.,1.-rows/h])
    part['uv']=part['uv']*np.array([1.,rows/h])+[0.,1.-rows/h]
    for field in ('uv','v','weights','joints','n','tan'):
        m[field]=np.concatenate([m[field][:idx],part[field],m[field][idx:]]).astype(src[field].dtype)
    m['f']=np.vstack([src['f'][:tri],idx+part['f'],src['f'][tri:]+len(part['v'])]).astype(src['f'].dtype)
    m['tex']=np.vstack([cv2.resize(src['tex'],(h,h-rows),interpolation=cv2.INTER_AREA),part['tex']])
    import cradle
    grips=cradle.anchor(m,a)
    if grips:info['folded']=grips
    info['rows']=rows+round(prior*(h-rows)/h)
    info['lining']=dict(first=idx,points=len(part['v']),triangles=len(part['f']),steps=steps)
    return m,info

def apply(folder,dest=None,steps=254):
    a=pose.Actor(folder)
    result=build(a,steps)
    if not result:return
    m,info=result
    dest=dest or folder
    dest.mkdir(exist_ok=True,parents=True)
    if dest!=folder:shutil.copyfile(folder/'rig.json',dest/'rig.json')
    elif (folder/'anchors.npz').exists():raise ValueError("Fit membrane before pins")
    np.savez(dest/'surface.npz',**m)
    (dest/'undercoat.json').write_text(json.dumps(info,indent=2))
    print(a.key,info['lining'],flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('folder',type=Path)
    p.add_argument('dest',nargs='?',type=Path)
    p.add_argument('--steps',type=int,default=254)
    apply(**vars(p.parse_args()))
