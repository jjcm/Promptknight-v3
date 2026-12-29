"""Color recovery on a verified reconstruction with a matching front drawing.

Project the original source through the posed skin at its measured scale.
A damaged eye must be confirmed by the concept camera and again by a fresh
portrait of the finished surface before a close camera is allowed on set.
"""
import argparse,json
from pathlib import Path
import numpy as np
import cv2
from scipy import ndimage as ndi
from scipy.optimize import least_squares
import studio,faceview,pose,facecues

def read(p):return json.loads(p.read_text())

def ramp(x):
    t=np.minimum(1.,np.maximum(0.,x))
    return t*t*(3.-2.*t)

class View:
    def __init__(self,actor,cam):
        self.n=cam['size']
        self.step=cam['step']
        self.w=int(self.n*1.25)
        self.h=int(self.n*1.32)
        self.c=np.array(cam['mid'])
        self.origin=np.array([self.w*.5,self.n*.5])
        self.basis=studio.camera(0,0)
        m=actor.surface()
        self.xyz=(m['v']-self.c)@self.basis
        self.xyz[:,:2]=self.xyz[:,:2]/self.step+self.origin
        self.face,self.z=studio.project(m,self.w,self.h,self.basis,self.step,self.n*.5,self.c,flat=True)
        self.valid=np.isfinite(self.z)
        self.face[~self.valid]=[76,83,107,0]
        self.y,self.x=np.mgrid[:self.h,:self.w].astype('f')

    def drawing(self,path):
        source=cv2.imread(str(path),cv2.IMREAD_UNCHANGED)
        if source is None or source.ndim!=3 or source.shape[2]!=4:raise ValueError('Missing cutout')
        y,x=np.where(source[:,:,3]>145)
        lo,hi=self.xyz[:,:2].min(0),self.xyz[:,:2].max(0)
        scale=np.ptp(y)/(hi[1]-lo[1])
        if not .938<np.ptp(x)/((hi[0]-lo[0])*scale)<1.074:
            raise ValueError('Drawing and model outlines differ')
        a,b=(x.max()+x.min())*.5-scale*(hi[0]+lo[0])*.5,y.min()-scale*lo[1]
        rgba=source[:,:,[2,1,0,3]]
        q=cv2.warpAffine(rgba,np.array([[scale,0,a],[0,scale,b]],'d'),(self.w,self.h),
                         flags=cv2.WARP_INVERSE_MAP|cv2.INTER_CUBIC)
        q[q[:,:,3]<94]=[76,83,107,0]
        self.original=q
        return q,rgba,scale,a,b

    def landmark_alignment(self,landmarks):
        """Use two independently detected pairs when a reconstructed face
        still has large gaps in its texture. A wide collar cannot supply
        edges. Require local contrast agreement at the eyes and nose, as
        well as the usual full-image silhouette and the new 3D inspection.
        """
        if not landmarks or not (landmarks/'boxes.json').is_file():return
        reference=read(landmarks/'target.json')
        observed=read(landmarks/'boxes.json')
        if any(r.get('type')!='human' for r in (reference,observed)):return
        target=facecues.boxes(reference)
        source=facecues.boxes(observed)
        if source is None or target is None:return
        cam=read(landmarks/'camera.json')
        if abs(cam['yaw'])>1.85:return
        old=((target[:,:2]+target[:,2:])*.5-.5)*cam['size']*cam['step']
        center=(np.asarray(cam['mid'])-self.c)@self.basis
        existing=(old+center[None,:2])/self.step+self.origin
        proposed=((source[:,:2]+source[:,2:])*.5)*self.n+[(self.w-self.n)*.5,0.]
        left,right=proposed
        base,tip=existing
        span=tip[0]-base[0]
        if not .136*self.n<span<.412*self.n:return
        zoom=(right[0]-left[0])/span
        delta=proposed.mean(0)-existing.mean(0)
        tilt=(right[1]-left[1]-zoom*(tip[1]-base[1]))/span
        if not (.872<zoom<1.135 and np.linalg.norm(delta)<.063*self.n and abs(tilt)<.062):return
        x,y=existing.mean(0)
        uv=np.stack([zoom*(self.x-x)-tilt*(self.y-y),tilt*(self.x-x)+zoom*(self.y-y)],-1)
        uv+=proposed.mean(0)
        photo=cv2.remap(self.original,uv.astype('f'),None,cv2.INTER_CUBIC)
        seen=self.valid&(photo[:,:,3]>204)
        region=(np.abs(self.x-x)<1.07*span)&(np.abs(self.y-y)<.68*span)
        keep=seen&region
        eyes=keep&(np.abs(self.y-y)<.334*span)
        if keep.sum()<.67*region.sum() or eyes.sum()<128:return
        def detail(img):
            luma=cv2.cvtColor(img[:,:,:3],cv2.COLOR_RGB2GRAY).astype('f')
            def blur(sigma):return cv2.GaussianBlur(luma,(0,0),sigma*span)
            return blur(.057)-blur(.183)
        a,b=map(detail,(self.face,photo))
        def corr(area):
            x,y=a[area],b[area]
            if x.std()<2.5 or y.std()<2.5:return 0.
            return float(np.corrcoef(x,y)[0,1])
        overall,around=corr(keep),corr(eyes)
        if not (overall>.288 and around>.326):return
        return uv,dict(correlation=round(overall,4),periocular=round(around,4),
            zoom=round(float(zoom),5),tilt=round(float(tilt),5),shift=delta.round(3).tolist())

    def align(self,path,landmarks=None):
        q,rgba,scale,a,b=self.drawing(path)
        # Use the head and jacket independently. The drawing can be made
        # with a long lens where the face is closer than the lapels.
        top,score=self.refine(q,.042,.759,.41)
        if score['correlation']<.445:
            alternate=self.landmark_alignment(landmarks)
            if alternate is not None and alternate[1]['correlation']>score['correlation']:
                top,score=alternate
        base,score2=self.refine(q,.748,1.24,.955)
        s=ramp((self.y/self.n-.697)/.123)
        target=top+(base-top)*s[:,:,None]
        # The second registration can sample below the collar crop.
        # Map back to the full drawing and resample once. Resampling the
        # cropped working view used to cut an artificial transparent strip
        # across a jacket and reject a well-registered pair of eyes.
        source_uv=target*scale+np.array([a,b])
        self.color=cv2.remap(rgba,np.ascontiguousarray(source_uv,'f'),None,cv2.INTER_CUBIC)
        self.color[self.color[:,:,3]<94]=[76,83,107,0]
        a=self.color[:,:,3]>136
        union=np.sum(a|self.valid)
        overlap=np.sum(a&self.valid)/union
        self.detect=dict(grade=[score,score2],iou=float(overlap),scale=float(scale))
        print('Camera alignment',self.detect,flush=True)
        if not (overlap>=.89 and score['correlation']>=.26 and np.isfinite(score2['correlation'])):
            raise ValueError('Ambiguous plate registration')

    def refine(self,q,low,high,cy):
        n=self.n
        center=np.array([self.w*.5,n*cy])
        y,x=np.mgrid[round(low*n):round(high*n):6,4:self.w-4:6]
        xy=np.array([x.ravel(),y.ravel()]).T
        frame=self.face.astype('f')[:,:,:3]
        source=q.astype('f')[:,:,:3]
        mask=ndi.distance_transform_edt(self.valid)
        go=mask[xy[:,1],xy[:,0]]>n*.008
        pts=xy[go]
        if len(pts)<160:raise ValueError('Not enough visible material')
        edge=(mask<=1.41)&self.valid&(self.y>low*n+2)&(self.y<high*n-2)
        boundary=np.column_stack(np.nonzero(edge)[::-1])
        ex,ey=(boundary[::2]-center).T
        alpha=q[:,:,3]>127
        signed=(ndi.distance_transform_edt(alpha)-ndi.distance_transform_edt(~alpha)).astype('f')/(n*.014)
        X,Y=(pts-center).T
        def sample(a,pos):
            return cv2.remap(a,np.ascontiguousarray(pos[:,None,:],'f'),None,cv2.INTER_LINEAR,
                             borderMode=cv2.BORDER_REPLICATE).reshape(len(pos),-1).astype('d')
        def chart(a,b,cfg):
            u,v,s,t,k=cfg
            return np.stack((a+a*s-k*b+center[0]+u*n,b+b*t+k*a+center[1]+v*n),-1)
        p=np.zeros(5)
        for sigma in (.019,.008):
            blur=lambda a:cv2.GaussianBlur(a,(0,0),sigma*n)
            # Normalized local contrast reduces the effects of soft lighting.
            def detail(a):
                base=blur(a)
                mean=cv2.GaussianBlur(a,(0,0),.054*n)
                return np.concatenate([(base-mean)/31.,base/81.],2)
            desired=sample(detail(frame),pts)
            plate=detail(source)
            def residual(par):
                uv=chart(X,Y,par)
                delta=sample(plate,uv)-desired
                # A broad shoulder line can fill the whole lower camera.
                # In this case the jacket has no visible silhouette edge.
                # Let color and the regularizer alone drive that section.
                border=sample(signed,chart(ex,ey,par))-.082 if len(ex) else np.empty(0)
                reg=par*[6.2,5.5,1.37,1.49,2.48]
                return np.r_[delta.ravel(),border.ravel()*1.25,np.tile(reg,len(X)//3)]
            def gradient(par):
                # Derivatives over a pixel, well above the resampler's
                # discretization and below the registration bandwidth.
                J=[]
                for h in np.eye(5)/n:J.append((residual(par+h)-residual(par-h))*(n/2.))
                return np.stack(J,1)
            bound=np.array([.068,.058,.12,.117,.062])
            p=least_squares(residual,p,jac=gradient,loss='soft_l1',f_scale=.55,
                            bounds=(-bound,bound),max_nfev=12,ftol=1.e-5).x
        b=sample(plate,chart(X,Y,p))
        corr=float(np.corrcoef(desired[:,:3].ravel(),b[:,:3].ravel())[0,1])
        return chart(self.x-center[0],self.y-center[1],p),dict(correlation=round(corr,4),fit=p.round(5).tolist())

def reference(actor,folder,photo):
    """Independently photograph the original drawing at the new camera scale."""
    live=Path('Expressions')/actor.key
    cam=faceview.look(actor,folder/'fitted')
    if not cam:raise ValueError('Missing portrait view')
    scene=View(actor,cam)
    scene.drawing(photo)
    offset=(scene.w-scene.n)//2
    crop=scene.original[:scene.n,offset:offset+scene.n,:3]
    assert cv2.imwrite(str(folder/'portrait.png'),crop[:,:,::-1])
    faceview.write(folder/'target.json',read(live/'boxes.json'))
    faceview.write(folder/'camera.json',read(live/'portrait.json'))

def prepare(a,source,dest):
    if a.kind!='biped':raise ValueError('Requires a front drawing')
    cam=faceview.look(a,dest/'original')
    if not cam or abs(cam['yaw'])>14.:raise ValueError('Unclear forward direction')
    scene=View(a,cam)
    scene.align(source,dest.parent/'Landmark')
    n=scene.n
    crop=(scene.w-n)//2
    img=scene.color[:n,crop:crop+n,:3]
    assert cv2.imwrite(str(dest/'portrait.png'),img[:,:,::-1])
    faceview.write(dest/'camera.json',cam)
    faceview.write(dest/'solve.json',scene.detect)
    return scene

def texels(m,scene):
    size=len(m['tex'])
    if size!=2048:raise ValueError('Expected a standard player atlas')
    data=np.column_stack([m['uv']*size-.5,scene.xyz,m['n']@scene.basis,
                          m['tan'][:,:3]@scene.basis,m['tan'][:,3]])
    if not np.isfinite(data).all():raise ValueError('Invalid material coordinates')
    verts=np.ascontiguousarray(data,'f')
    # Strip unused pixels from the result before the larger filtering steps.
    face=np.ascontiguousarray(m['f'],'i4')
    count=verts.shape[1]-2
    record=np.empty((size,size,count),'f')
    used=np.zeros((size,size),'u1')
    fn=studio.raster('attributes')
    fn(used.ctypes.data,record.ctypes.data,size,size,verts.ctypes.data,face.ctypes.data,
       len(face),None,verts.shape[1],count)
    active=(used!=0)&(record[:,:,0]>2)&(record[:,:,0]<scene.w-3)&(record[:,:,1]>2)&(record[:,:,1]<scene.h-3)
    row,col=np.nonzero(active)
    return row,col,record[row,col],used

def sample(f,xy):
    return ndi.map_coordinates(f.astype('f',copy=False),xy[:,[1,0]].T,order=1,mode='nearest',prefilter=False)

def damage(a,scene):
    """Locate openings that received new triangles in the first pass.
    A bright decoration alone is insufficient reason to change the jacket.
    """
    holes=np.zeros((scene.h,scene.w),'f')
    record=a.folder/'undercoat.json'
    if not record.exists():return holes
    n=read(record).get('stitch',{}).get('triangles',0)
    raw=a.surface()
    if not 0<n<len(raw['f']):return holes
    def project(skin):
        return studio.project(skin,scene.w,scene.h,scene.basis,scene.step,scene.n*.5,scene.c,flat=True)[1]
    full=project(raw)
    added=project(dict(raw,f=raw['f'][-n:]))
    sewn=np.isfinite(added)&(added>=full-.042)
    holes[sewn]=1.
    return holes

def cover_zones(sewn,valid,mid):
    """Count visible repairs once, in units of the distance between eyes."""
    n=float(mid[1,0]-mid[0,0])
    if n<16. or not np.isfinite(mid).all():raise ValueError('Uncertain eye scale')
    y,x=np.mgrid[:valid.shape[0],:valid.shape[1]]
    left,high=mid.mean(0)
    x,y=(x-left)/n,(y-high)/n
    def portion(inside):
        observed=valid&inside
        if observed.sum()<.68*inside.sum() or observed.sum()<30:return 0.
        return round(float(np.mean(sewn[observed])),5)
    eyes=np.hypot((abs(x)-.5)*.73,y)<.245
    regions=dict(left=portion(eyes&(x<0)),right=portion(eyes&(x>=0)),
                 mouth=portion((abs(x)<.71)&(abs(y-.724)<.261)),
                 front=portion((abs(x)<.94)&(y>-.69)&(y<1.022)))
    severe=(max(regions['left'],regions['right'])>.103 or
            (regions['mouth']>.108 and regions['front']>.034) or regions['front']>.165)
    return dict(severe=bool(severe),fraction=regions)

def coverage(actor,home):
    """Eye controls can pass with a smooth patch over a missing iris."""
    cam=read(home/'portrait.json')
    pair=facecues.boxes(read(home/'boxes.json'))
    if pair is None or cam is None or abs(cam['yaw'])>14.:
        return dict(severe=False)
    view=View(actor,cam)
    mid=(pair[:,:2]+pair[:,2:])*.5*view.n+[(view.w-view.n)*.5,0]
    report=cover_zones(damage(actor,view)>0,view.valid,mid)
    if not report['severe'] and actor.kind=='biped':
        # Two usable eyes can hide large gaps in a beard, collar and coat.
        # Only spend a contour pass when the affected surface is visible.
        import surface_gaps
        openings=surface_gaps.score(actor.surface(),actor.h,screen=True)
        if surface_gaps.widespread(openings):
            report.update(severe=True,rebuild_surface=True,openings=openings)
    return report

def soften_strands(a,scene,x,y,depth,rgb,skin,maps,gap):
    """Remove a projection of the ponytail below the ears.

    A folded hairstyle can leave the same flat dark strip on both sides
    of the neck, separated in space from the real hairline. Only touch
    paired strips surrounded by matching cheek colors. Keep jewelry,
    intentional markings and connected locks.
    """
    from scipy.spatial import cKDTree
    import re
    prompt=a.spec.get('prompt','').lower()
    if not re.search(r'ponytail|topknot|hair bun|updo',prompt):return 0
    if re.search(r'earring|pierc|stud\b|tattoo|jewel|marking|tendril|ribbon|beard|lock[s ]',prompt):return 0
    p=np.column_stack((-x,y,depth/(gap*scene.step)))
    side=(abs(x)<1.49)&(abs(x)>.28)&(y>-.55)&(y<1.7)&(p[:,2]>-.54)&(p[:,2]<1.83)
    tone=np.median(rgb[skin],axis=0)
    if tone.max()<101 or side.sum()<360:return 0
    dark=side&(rgb.max(-1)<min(76.,tone.max()*.53))
    if dark.sum()<40:return 0
    # All distances here are fractions of the measured interocular span.
    bins=((p[dark]+2.06)/.026).astype('i')
    q=np.zeros((166,)*3,bool)
    q[tuple(bins.T)]=True
    labels,_=ndi.label(ndi.maximum_filter(q,size=3),structure=np.ones((3,)*3))
    region=labels[tuple(bins.T)]
    paired=[]
    for j in np.where(np.bincount(region)>=24)[0]:
        ids=np.where(dark)[0][region==j]
        region_points=p[ids]
        mid=region_points.mean(0)
        span=np.ptp(region_points,axis=0)
        if not (.76<abs(mid[0])<1.27 and .39<mid[1]<.96 and .24<mid[2]<1.29):continue
        if span.max()>.645 or span[1]<.155 or span[0]>.375 or span[2]>.43:continue
        if np.median(maps[ids,3])>92:continue
        paired.append((ids,mid))
    if len(paired)!=2 or np.linalg.norm(paired[0][1]*[-1.,1.,1.]-paired[1][1])>.123:return 0
    seeds=np.concatenate([j[0] for j in paired])
    side_ids=np.where(side)[0]
    sites=p[side_ids]
    distance=cKDTree(p[seeds]).query(sites)[0]
    col=rgb[side_ids].astype('f')
    match=np.linalg.norm((col+7.)/(tone+7.)-1.,axis=1)<.643
    ring=(distance>.068)&(distance<.174)
    if ring.sum()<42 or match[ring].mean()<.77:return 0
    good=match&(distance>.063)&(distance<.237)
    use=distance<.085
    d,near=cKDTree(sites[good]).query(sites[use],32)
    if np.max(d[:,0])>.345:return 0
    weights=1./(d+.029)**1.38
    weights/=weights.sum(1,keepdims=True)
    ink=np.einsum('ij,ijk->ik',weights,col[good][near])
    t=ramp((.085-distance[use])/.055)[:,None]
    ids=side_ids[use]
    rgb[ids]=np.rint(col[use]+t*(ink-col[use])).clip(0,255).astype('u1')
    ref=maps[ids].astype('f')
    maps[ids]=np.rint(ref+t*([128.,128.,189.,0]-ref)).clip(0,255).astype('u1')
    return int(len(ids))

def repair(a,scene,boxes,maps,torn):
    m=a.surface()
    row,col,info,used=texels(m,scene)
    xyz=info[:,:3]
    xy=xyz[:,:2]
    depth=sample(scene.z,xy)
    n=studio.normalize(info[:,3:6])
    old=m['tex'][row,col].astype('f')
    ref=scene.color[:,:,:3].astype('f')
    high=ref-cv2.GaussianBlur(ref,(0,0),3.6)
    plate=ref+high*.28
    desired=np.stack([sample(channel,xy) for channel in np.moveaxis(plate,-1,0)],axis=1)
    mask=ndi.distance_transform_edt(scene.color[:,:,3]>210)
    margin=sample(mask,xy)
    # Retain the unobserved side of the head. Do not wrap an iris around
    # the far cheek, paint the hair through the head or color a hidden tooth.
    visible=ramp((margin-3.)/20.)*ramp((n[:,2]-.02)/.32)*ramp(1.-np.abs(depth-xyz[:,2])/.37)
    visible[~np.isfinite(visible)]=0.
    material=(row>=len(m['tex'])-331)
    eyes=(boxes[:,:2]+boxes[:,2:])*.5*scene.n+[(scene.w-scene.n)//2,0]
    gap=eyes[1,0]-eyes[0,0]
    if not .135*scene.n<gap<.48*scene.n:raise ValueError('Uncertain facial scale')
    x,y=((xy-eyes.mean(0))/gap).T
    # Match broad skin value using the cheeks and forehead. Preserve color
    # contrasts within brows, eyelids, the whites of eyes and lip highlights.
    skin=(abs(x)<.72)&(((y>-.67)&(y<-.46))|((y>.21)&(y<.46)))&(visible>.88)
    if skin.sum()<170:raise ValueError('Insufficient overlap for facial color')
    tone=lambda c:np.median(c[skin],axis=0)
    ratio=np.clip((tone(old)+10.)/(tone(desired)+10.),.59,1.57)
    dye=desired*(.68*ratio+.32)
    # A smooth transition at the temples and chin keeps profile views
    # continuous even when the camera was a few degrees off center.
    cheek=ramp((.956-abs(x))/.18)*ramp((y+.79)/.42)*ramp((1.125-y)/.304)
    eyeskin=np.maximum.reduce([ramp((1.244-np.hypot((x-u)*2.43,y*2.83))/.291) for u in (-.5,.5)])
    # The frontal chart was already admitted by an independent normal
    # and depth check at the face level. At the lip of a repaired socket
    # the interpolated normal can point into the cavity. It must not cut
    # black slivers out of an otherwise continuous projected eyelid.
    # Empty sockets also leave narrow, nearly backwards triangles. A
    # narrow depth band catches their inner edge as the face turns, while
    # keeping the eyes from printing through the sides of the head.
    contact=ramp((.916-np.abs(depth-xyz[:,2]))/.346)
    contact[~np.isfinite(contact)]=0.
    lid=np.maximum(material,contact)*eyeskin*ramp((margin-3.)/20.)
    visible=np.maximum(visible,lid)
    lips=ramp((.57-np.hypot(x,1.68*(y-.806)))/.21)
    face=np.maximum(cheek*.68,np.maximum(eyeskin,lips*.826))
    # A replayed contour contains the base color of the high resolution
    # surface. Blend the observed hairline in the same camera, including
    # detail on a short beard. Use the luminance of actual hair in this
    # character's material instead of tinting it the color of the cheeks.
    whiskers=0.
    if (a.folder/'felt.json').is_file() and read(a.folder/'felt.json').get('field'):
        forehead=ramp((.969-abs(x))/.241)*ramp((y+1.65)/.48)*ramp((-.255-y)/.228)
        fringe=ramp((1.353-abs(x))/.324)*ramp((y+1.93)/.447)*ramp((.426-y)/.374)
        chin=ramp((1.088-abs(x))/.26)*ramp((y-.87)/.315)*ramp((1.71-y)/.359)
        # Match the brighter, low-chroma fibres of gray or white hair.
        def silver(rgb):
            return ramp((np.min(rgb,axis=1)-79.)/55.)*ramp((51.-np.ptp(rgb,axis=1))/29.)
        pale=silver(old)
        refhair=silver(desired)
        strand=np.maximum(chin,fringe)*pale
        # Keep eyebrow folds, the bridge and the nose entirely in the face treatment.
        strand*=np.maximum(ramp((abs(x)-.766)/.219),np.maximum(chin,ramp((-.318-y)/.241)))
        center=(np.maximum(chin,fringe)>.45)&(pale>.71)&(refhair>.68)
        if np.sum(center)>143:
            tint=np.clip(np.median(old[center],0)/(np.median(desired[center],0)+2.),.64,1.29)
            dye+=((desired*tint)-dye)*(np.maximum(forehead,strand)*refhair)[:,None]
            dye+=(old-dye)*((1.-refhair)*strand*(1.-forehead)*.741)[:,None]
            face=np.maximum(face,.766*strand)
            whiskers=ramp((1.03-abs(x))/.31)*ramp((1.86-y)/.39)*np.maximum(pale,refhair)
        face=np.maximum(face,.981*forehead)
    # Restore cloth and badges only in the connected neighborhood of
    # significant holes observed below the chin in the original camera.
    tears=cv2.GaussianBlur(torn,(0,0),.036*scene.n)
    tear=sample(tears,xy)
    jacket=(1.-whiskers)*ramp((y-1.12)/.29)*ramp((3.21-y)/.44)*ramp((tear-.003)/.014)
    # At the shoulder a gap can reach the outline, above the projected
    # cloth in the photograph. Extend the nearby dye to the damaged rim.
    # The uppermost specular pixels are excluded from this estimate.
    near=ndi.distance_transform_edt(mask<.028*scene.n,return_distances=False,return_indices=True)
    boundary=cv2.GaussianBlur(ref,(0,0),5.1)[tuple(near)]
    hue=np.column_stack([sample(c,xy) for c in np.moveaxis(boundary,-1,0)])
    rim=ramp((.027*scene.n-margin)/(.013*scene.n))
    cloth=desired+(hue-desired)*rim[:,None]
    restore=ramp((tear-.017)/.09)*ramp((y-1.13)/.25)*ramp((3.19-y)/.36)
    front=ramp((n[:,2]+.17)/.35)*ramp((.86-np.abs(depth-xyz[:,2]))/.61)
    front[~np.isfinite(front)]=0.
    visible=np.maximum(visible,restore*front)
    garment=cloth*np.clip((tone(old)+14.)/(tone(desired)+14.),.84,1.09)
    total=visible*np.maximum(face,jacket)
    select=total>1.e-4
    weight=total[select,None]
    cloth=(jacket[select]>face[select])[:,None]
    pigment=np.where(cloth,garment[select],dye[select])
    pr,pc=row[select],col[select]
    m['tex'][pr,pc]=np.clip(old[select]+weight*(pigment-old[select])+.5,0,255).astype('u1')
    # Build subtle relief in the actual tangent frame. Suppress relief
    # inherited from the cavity. Avoid giving a painted pupil a raised rim.
    luma=ref@[.31,.54,.15]
    shade=cv2.GaussianBlur(luma,(0,0),1.89)
    dy,dx=np.gradient(shade)
    grad=np.column_stack([sample(plane,xy[select]) for plane in (dx,dy)]+[np.zeros(len(pr))])
    tangent=studio.normalize(info[select,6:9])
    cross=np.cross(n[select],tangent)*info[select,9:10]
    offset=np.stack([np.sum(grad*b,axis=1) for b in (tangent,cross)],1)
    gain=np.where(cloth,.83,.35*(1.-eyeskin[select,None]))
    relief=128.-np.clip(offset,-22.,22.)*gain
    pbr=maps[pr,pc].astype('f')
    rough=np.where(cloth,179.,187.)
    metal=pbr[:,3:4]*.23
    gold='gold' in a.spec.get('prompt','').lower()
    if gold:
        # Trim exposed by the source camera gets a different reflectance
        # from cloth. Ignore unobserved material and skin highlights.
        R,G,B=pigment.T
        gleam=ramp((R-B-21.)/47.)*ramp((G-B-8.)/21.)*ramp((R-78.)/54.)
        gleam*=ramp((R-G+3.)/13.)*cloth[:,0]
        metal+=gleam[:,None]*142.
        rough-=gleam[:,None]*77.
    fresh=np.hstack((relief,rough,metal))
    maps[pr,pc]=np.rint(pbr+weight*(fresh-pbr)).clip(0,255).astype('u1')
    # Fill the gutters from their nearest *occupied* UV, including a
    # neighboring unchanged chart. This prevents bleeding in lower mips.
    albedo=m['tex'][row,col]
    finish=maps[row,col]
    patches=soften_strands(a,scene,x,y,xyz[:,2],albedo,skin,finish,gap)
    if patches:
        m['tex'][row,col]=albedo
        maps[row,col]=finish
    gapmap=ndi.distance_transform_edt(used==0,return_distances=False,return_indices=True)
    for img in (m['tex'],maps):
        img[:]=img[tuple(gapmap)]
    quality=dict(strand_pixels=patches,luma_ratio=ratio.round(3).tolist(),face_pixels=int(np.sum((face*visible)>.5)),
                 jacket_pixels=int(np.sum((jacket*visible)>.5)),replaced=int(select.sum()),
                 eye_front=[round(float(np.mean(visible[(abs(x-u)<.17)&(abs(y)<.063)&material])),4) for u in (-.5,.5)])
    if quality['face_pixels']<2800 or not all(z>.91 for z in quality['eye_front']):
        raise ValueError('Insufficient front coverage')
    return quality

def transfer(a,base,dest,source,plan):
    import shutil,fitcheck
    vision=read(plan/'boxes.json')
    pair=facecues.boxes(vision)
    if pair is None or vision.get('type')!='human':
        raise ValueError('The drawing has no confirmed pair of human eyes')
    cam=read(plan/'camera.json')
    scene=View(a,cam)
    scene.align(source,plan.parent/'Landmark')
    if scene.detect!=read(plan/'solve.json'):raise ValueError('Camera changed before application')
    maps=np.load(a.folder/'felt.npy')
    torn=damage(base,scene)
    maps=chart(a,scene,pair,maps,torn)
    scene.xyz=(a.surface()['v']-scene.c)@scene.basis
    scene.xyz[:,:2]=scene.xyz[:,:2]/scene.step+scene.origin
    result=repair(a,scene,pair,maps,torn)
    report=read(a.folder/'felt.json')
    # Only a physically damaged, visible human face with two confirmed
    # front-facing eyes reaches this step. Preserve healthy eyebrows and
    # facial relief. A double shell can extend past the eyelid by >1 cm.
    import visage
    contour=visage.finish_profile(a.surface(),scene,pair,result.get('strand_pixels',0)>0)
    if contour['brow_depth_cm']>.54:
        visage.orbits(a,maps,contour)
    print('Surface repair',contour['ear_tips'],contour['brow_depth_cm'],
          contour.get('new_orbit_vertices',0),flush=True)
    report.update(source_transfer=dict(**result,**scene.detect),contour=contour)
    if dest.resolve() in [a.folder.resolve(),base.folder.resolve()]:raise ValueError('Use a separate bind')
    dest.mkdir(exist_ok=True,parents=True)
    shutil.copyfile(a.folder/'rig.json',dest/'rig.json')
    np.save(dest/'felt.npy',maps)
    np.savez(dest/'surface.npz',**a.surface())
    faceview.write(dest/'felt.json',report)
    if not fitcheck.probe(a.key,dest):raise ValueError('Projection lost the bind')
    print('Reprinted',result,flush=True)
    return pose.Actor(dest)

def chart(a,scene,pair,maps,torn):
    """Continuous high resolution islands over the two visible regions.

    The dense contour can have thousands of individual UV islands. On a
    cheek, very small slivers can be narrower than a texel. Unwrap only the
    verified front facing triangles into one chart per connected region.
    """
    import finish
    m=a.surface()
    size=len(m['tex'])
    rows=331
    pad=9
    tex=m.pop('tex')
    tri=m.pop('f').astype('i4')
    m['uv'][:,1]*=(size-rows)/size
    eye=((pair[0,:2]+pair[0,2:])*.5+(pair[1,:2]+pair[1,2:])*.5)*.5*scene.n
    eye[0]+=(scene.w-scene.n)//2
    span=((pair[1,0]+pair[1,2])-(pair[0,0]+pair[0,2]))*.5*scene.n
    boxes=[
        (eye[0]-span*1.16,eye[1]-.78*span,eye[0]+span*1.16,eye[1]+1.18*span),
        (6,eye[1]+1.18*span,scene.w-6,min(scene.h-6,eye[1]+3.45*span))]
    xyz=scene.xyz[tri]
    mid=xyz.mean(1)
    front=np.abs(mid[:,2]-sample(scene.z,mid[:,:2]))
    normal=studio.normalize(np.cross(xyz[:,2]-xyz[:,0],xyz[:,1]-xyz[:,0]))
    # Both the studio and engine are left-handed. The camera's sampling
    # plane has +Y down, with Z toward the viewer.
    ok=(front<.184)&(normal[:,2]>.054)
    canvas=np.zeros((rows,size,3),'u1')
    fill=scene.face[:,:,:3].copy()
    med=cv2.medianBlur(fill,7)
    dot=np.linalg.norm(fill.astype('f')-med,axis=-1)>15
    fill[dot]=med[dot]
    nearby=ndi.distance_transform_edt(~scene.valid,return_distances=False,return_indices=True)
    fill=fill[tuple(nearby)]
    offset=pad
    projected=[]
    touched=np.zeros(len(tri),bool)
    # A centroid can be on a lapel while its corners lie several cm
    # behind the lapel. Keep the original chart at that depth boundary.
    depth=sample(scene.z,scene.xyz[:,:2])
    present=np.abs(scene.xyz[:,2]-depth)<.274
    complete=present[tri].all(1)
    for patch,(left,top,right,bottom) in enumerate(boxes):
        i=ok&~touched&(mid[:,0]>left)&(mid[:,0]<right)&(mid[:,1]>=top)&(mid[:,1]<bottom)
        if patch:
            # Keep intact collars in their native chart. Otherwise skin
            # behind a folded edge can pick up the dye of the collar.
            extent=ndi.distance_transform_edt(torn<.5)
            i&=complete&(sample(extent,mid[:,:2])<.058*scene.n)
        else:i&=complete|((abs(mid[:,0]-eye[0])<.934*span)&(abs(mid[:,1]-eye[1])<.443*span))
        if np.sum(i)<15:continue
        candidate=np.nonzero(i)[0]
        xyz_t=xyz[candidate,:,:2]
        lo=xyz_t.min((0,1))
        hi=xyz_t.max((0,1))
        h=rows-2*pad
        w=int(h*(hi[0]-lo[0])/(hi[1]-lo[1]))
        w=min(w,size-offset-pad)
        if w<136:raise ValueError('Insufficient chart space')
        # Leave gutters for bilinear filtering even where islands abut.
        r,c=np.mgrid[:h,:w].astype('f')
        position=lo+(hi-lo)*np.stack((c/(w-1),r/(h-1)),-1)
        # A triangle can cross the edge of the reference frame. The outer
        # corners of shoulder patches need the dye at that edge as well.
        sub=cv2.remap(fill,np.ascontiguousarray(position,'f'),None,cv2.INTER_LINEAR,
                      borderMode=cv2.BORDER_REPLICATE)
        canvas[pad:pad+h,offset:offset+w]=sub
        touched[candidate]=True
        ids,inverse=np.unique(tri[candidate],return_inverse=True)
        faces=inverse.reshape(-1,3)+len(m['v'])
        at=np.stack(((scene.xyz[ids,0]-lo[0])/(hi[0]-lo[0])*(w-1)+offset+.5,
                     (scene.xyz[ids,1]-lo[1])/(hi[1]-lo[1])*(h-1)+size-rows+pad+.5),1)
        for k in list(m):m[k]=np.concatenate([m[k],at/size if k=='uv' else m[k][ids]],0)
        projected.append(faces)
        offset+=w+2*pad
    if not projected:raise ValueError('Empty frontal charts')
    ids,new=np.unique(np.vstack([tri[~touched]]+projected),return_inverse=True)
    for k in list(m):m[k]=m[k][ids]
    m.update(f=new.reshape(-1,3).astype('i4'),
             tex=np.vstack((cv2.resize(tex,(size,size-rows),interpolation=cv2.INTER_AREA),canvas)))
    a.m=finish.shading(m)
    result=np.vstack((cv2.resize(maps,(size,size-rows),interpolation=cv2.INTER_AREA),
                      np.full((rows,size,4),[128,128,182,0],'u1')))
    print('Recharted',list(map(len,projected)),flush=True)
    return result

def check_camera(a,folder,plan):
    """The final boxes come from a separate photograph of the new 3D face."""
    import ocular
    proposal=read(plan/'boxes.json')
    actual=read(folder/'boxes.json')
    p,t=map(facecues.boxes,[proposal,actual])
    if p is None or t is None or actual.get('type')!='human':
        raise ValueError('Restored eyes could not be seen from the portrait camera')
    midpoint=lambda b:(b[:,:2]+b[:,2:])*.5
    shift=np.linalg.norm(midpoint(p)-midpoint(t),axis=1).max()
    if shift>np.diff(midpoint(p)[:,0])[0]*.182:raise ValueError('Portrait landmarks shifted')
    fit=ocular.save(a,folder)
    if not fit or any(e['coverage']<.956 for e in fit[1]['eyes']):
        raise ValueError('Incomplete moving lid coverage')

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('task',choices=['coverage','reference','prepare','apply','verify'])
    parser.add_argument('bind',type=Path)
    parser.add_argument('source',type=Path)
    parser.add_argument('stage',type=Path)
    parser.add_argument('--atlas',choices=['Contour','Ink'],default='Contour')
    args=parser.parse_args()
    new=args.stage/args.atlas
    plan=args.stage/'Calibration'
    replacement=args.stage/'Skin'
    face=args.stage/'Portrait'
    if args.task=='coverage':
        original=pose.Actor(args.bind)
        report=coverage(original,Path('Expressions')/original.key)
        faceview.write(args.stage/'coverage.json',report)
        print('Visible restoration',report,flush=True)
    elif args.task=='reference':
        reference(pose.Actor(new),args.stage/'Landmark',args.source)
    elif args.task=='prepare':
        prepare(pose.Actor(new),args.source,plan)
    elif args.task=='apply':
        actor=transfer(pose.Actor(new),pose.Actor(args.bind),replacement,args.source,plan)
        audit=args.stage/'coverage.json'
        if audit.is_file():
            import surface_gaps
            report=surface_gaps.validate(read(audit),actor)
            if report:faceview.write(args.stage/'closed.json',report)
        if not faceview.look(actor,face):raise ValueError('Invalid portrait rig')
    else:check_camera(pose.Actor(replacement),face,plan)
