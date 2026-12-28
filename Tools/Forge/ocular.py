"""Fit two independent, articulated eye sockets to a reconstructed face on Sabin.

Coordinates are centimetres in the rig's bind space. A robust upper surface
bridges accidental voids in a noisy reconstruction of a glossy eye. The same
patch gives the paths for two lids and the matching surface for the cornea.
"""
import io,struct,json,hashlib,argparse
from pathlib import Path
import numpy as np
import cv2
from scipy import ndimage as ndi
from scipy.spatial import cKDTree
import eyelids,faceview

C,R=49,25
def smooth(t):
    t=np.clip(t,0.,1.)
    return t*t*(3-2*t)
def include_white(edge,box,image):
    # A very dark iris sometimes gives a clearer edge than the adjacent
    # sclera. Test outside the detected loop, also in both corners.
    mid=.5*(box[:2]+box[2:])
    ray=edge-mid
    scales=np.linspace(.75,1.56,113)
    projected=mid+ray[:,None,:]*scales[None,:,None]
    rgb=eyelids.sample(image,projected)
    spread=rgb.max(2)-rgb.min(2)
    color=(spread<81.)&(rgb.min(2)>119.)&(rgb.max(2)>154.)
    white=ndi.gaussian_filter(color.astype('f'),(.89,1.82),mode=('wrap','nearest'))>.51
    # Reject sparse specular points, background, and the unrelated highlights
    # on a pilot's headgear. Preserve the original center and surface cant.
    valid=white&(scales[None,:]<=1.51)
    cutoff=(np.linalg.norm((projected-mid)/(.5*(box[2:]-box[:2])),axis=-1)<1.161)
    far=np.max((cutoff&valid)*scales[None,:],axis=1)
    if np.mean(far>.93)<.05:return edge
    lift=np.clip(far+.068,1.,1.51)
    lift=ndi.gaussian_filter1d(ndi.maximum_filter1d(lift,7,mode='wrap'),3.,mode='wrap')
    return mid+ray*lift[:,None]

def columns(box,image,mode):
    edge,score=eyelids.contour(image,box)
    if mode!='animal':edge=include_white(edge,box,image)
    band=eyelids.aperture(edge,C)
    # Ease local sharp bends, but keep the arc, cant and radii unique.
    u=(1.-np.cos(np.linspace(0,np.pi,C)))*.5
    x,t,b=band.T
    w=np.ptp(x)
    height=b-t
    s=np.sin(u*np.pi)**.56
    basis=np.stack([u*0+1,u,u**2,u**3],1)
    mid=(b+t)*.5
    width=s*(basis@np.linalg.lstsq(basis*s[:,None],height,rcond=None)[0])
    h=.48*height+.52*width
    m=.55*mid+.45*(basis@np.linalg.lstsq(basis,mid,rcond=None)[0])
    h=np.maximum(h,.255*w*s)
    h[[0,-1]]=0
    return np.column_stack((x,m-h*.5,m+h*.5)),score

def band_color(image,columns,mode):
    x,t,b=columns.T
    w=np.ptp(x)
    offsets=w*np.linspace(.072,.256,17)[:,None]
    def tone(y,s):
        pix=eyelids.sample(image,np.stack(np.broadcast_arrays(x,y[None,:]+s*offsets),axis=-1))
        # The darker border is usually an eyelash, while the brightest
        # flecks can belong to a frame or brow marking.
        middle=pix[:,5:-5].reshape(-1,3)
        typical=np.quantile(middle,.55,axis=0)
        distance=np.linalg.norm(pix-typical,axis=-1)
        weights=np.exp(-np.minimum(18,(distance/39)**2))[:,:,None]
        avg=(pix*weights).sum(0)/weights.sum(0)
        return .35*typical+.65*ndi.gaussian_filter1d(avg,4.,axis=0)
    top,low=tone(t,-1),tone(b,1)
    return np.stack((top,low),axis=1)

def eyelid_fur(image, columns, baseline):
    """Keep the hair around a recovered animal eye on the moving lid.

    Wide samples above small eyes can pick up eyebrows or a white blaze.
    Use a narrow strip on both sides of the aperture and cap the effect of
    those markings using the local coat. Leave low-contrast fur alone.
    """
    x, top, bottom = columns.T
    padding = np.ptp(x)*np.linspace(.036, .125, 13)[:, None]
    strips = []
    for y, sign in ((top, -1), (bottom, 1)):
        uv = np.stack(np.broadcast_arrays(x, y[None, :]+sign*padding), axis=-1)
        strips.append(eyelids.sample(image, uv))
    fur = np.stack(strips, axis=2)
    interior = fur[:, 5:-5].reshape(-1, 3)
    mid = np.quantile(interior, .5, axis=0)
    spread = np.ptp(np.quantile(interior.mean(1), [.14, .86]))
    amount = smooth((spread-36.)/64.)
    # Select a representative hue on each side. Average in a small
    # neighborhood along the eyelid so glints cannot form sharp bars.
    diff = np.linalg.norm(fur-mid, axis=-1, keepdims=True)
    weight = 1./(1.+(diff/68.)**2)
    tone = (weight*fur).sum(0)/weight.sum(0)
    tone = ndi.gaussian_filter1d(tone, 3., axis=0)
    tone = mid + np.tanh((tone-mid)/48.)*29.
    return baseline + amount*(tone-baseline)


def depth_field(z,step,columns,side_view=False,paired=False):
    x,t,b=columns.T
    width=np.ptp(x)
    mid=np.array([x.mean(),.5*(t.min()+b.max())])
    W=149
    grid=np.mgrid[-.82:.82:complex(W),-.82:.82:complex(W)][::-1].transpose(1,2,0)
    pos=grid*width+mid
    raw=eyelids.sample(z,pos)
    cm=step*width
    if not (1.<cm<48.):raise ValueError('width')
    hole=~np.isfinite(raw)
    if hole.any():
        if side_view:
            # A gap in the far corner of this square is usually the sky.
            # Require actual mesh coverage across the aperture and its hem.
            ty=np.interp(pos[:,:,0],x,t)
            by=np.interp(pos[:,:,0],x,b)
            patch=(pos[:,:,1]>ty)&(pos[:,:,1]<by)
            if hole.mean()>.216 or hole[ndi.binary_dilation(patch,iterations=5)].any():
                raise ValueError('missing outer edge')
        elif np.mean(hole)>.08:raise ValueError('open depth')
        raw[hole]=raw[tuple(ndi.distance_transform_edt(hole,return_indices=True,return_distances=False))][hole]
    a,beta=grid.transpose(2,0,1)
    tx=np.interp(pos[:,:,0],x,t)
    bx=np.interp(pos[:,:,0],x,b)
    inside=(pos[:,:,1]>tx)&(pos[:,:,1]<bx)
    if inside.sum()<700:raise ValueError('area')
    center=float(np.median(raw[inside]))
    depth=(raw-center)/cm
    def regress(mask):
        A=np.stack([a*0+1,a,beta,a*a,beta*beta,a*beta],axis=2)
        F=A[mask]
        resp=depth[mask]
        q=np.linalg.lstsq(F,resp,rcond=None)[0]
        for _ in range(7):
            dist=resp-F@q
            weight=1./(1.+(dist/.091)**2)
            q=np.linalg.lstsq(F*weight[:,None],resp*weight,rcond=None)[0]
        return A@q
    predicted=regress(inside)
    actual=ndi.median_filter(depth,3)
    err=actual-predicted
    cut=inside&(err<-.112)
    if np.mean(err[inside]>.21)>.104 or np.std(err[inside])>.42:raise ValueError('depth')
    # Patch any deep holes with a continuation of the intact rim. The
    # outermost vertices must tuck under the solid face, including in profile.
    coat=ndi.gaussian_filter(np.maximum(actual,predicted-.021),3.8)
    coat+=ndi.maximum_filter(np.clip(actual-coat,0.,.065),5)*.63
    coat=ndi.gaussian_filter(coat,1.81)
    v=np.linspace(0.,1.,R)[None,:]
    px=np.stack(np.broadcast_arrays(x[:,None],t[:,None]*(1.-v)+b[:,None]*v),-1)
    xy=(px-mid)/width
    uv=(xy+.82)*(W-1)/1.64
    def at(k):return eyelids.sample(k,uv)
    falloff=(4*v*(1-v))*np.sin(np.linspace(0,np.pi,C))[:,None]**2
    weight=smooth(falloff/.19)
    hem=at(ndi.gaussian_filter(actual,.96))
    field=at(coat)
    # Preserve the rounded eyeball under the lids. A very thin return
    # inside the edges prevents a detached strip at oblique camera angles.
    root=np.maximum(hem,field-.11)
    front=root*(1.-weight)+weight*field
    front+=.019*weight+.012*falloff-.012*(1.-weight)
    front=np.maximum(front,hem+.012*weight-.012*(1.-weight))
    front=ndi.gaussian_filter(front,(.83,.66),mode='nearest')
    if paired:
        import palpebral
        front=palpebral.cornea(xy,hem)
    zmap=center+cm*front
    scaled=np.stack([xy[:,0,1],xy[:,-1,1]],1)
    if np.ptp(front)>1.3 or np.ptp(scaled)>1.48:raise ValueError('slope')
    return px,zmap,scaled,dict(width=round(cm,3),depth=round(float(np.ptp(zmap)),3),
             repaired=round(float(cut[inside].mean()),5),coverage=round(float(np.mean((front>=hem)[falloff>=.15])),5))

def support(a,grid):
    m=a.surface()
    head=a.index['head']
    d,idx=cKDTree(m['v']).query(grid.reshape(-1,3),k=8)
    w=np.squeeze(m['weights'][idx])
    sw=1/(d+.091)**2
    coef=w*(sw/sw.sum(1)[:,None])[:,:,None]
    result=np.zeros((C*R,len(a.names)))
    np.add.at(result,(np.arange(C*R)[:,None,None],m['joints'][idx]),coef)
    h=result[:,head]
    if h.mean()<.53 or np.quantile(h,.09)<.325:raise ValueError('unrelated bone')
    if h.min()>.9:
        return np.zeros((C,R),dtype=np.uint8)+head,np.zeros((C,R)),float(h.mean())
    remaining=result.copy()
    remaining[:,head]=0.
    which=np.argmax(remaining,1).astype(np.uint8)
    influence=ndi.gaussian_filter(1.-h.reshape(C,R),(1.25,1.1))
    return which.reshape(C,R),np.clip(influence,0.,1.),float(h.mean())

def profile(colors,style):
    pix=np.vstack(colors)
    mid=np.median(pix,axis=0)
    light=np.quantile(pix,.91,axis=0)
    white=np.clip(light*1.1,133.,255)
    vals=pix[pix.mean(1)<min(144,np.quantile(pix.mean(1),.62))]
    if len(vals)<20:vals=pix
    iris=np.quantile(vals,.88,axis=0)
    # Parameterize the new iris by the source color family. Extraocular
    # skin and iris can have entirely different hues.
    if style=='animal':
        iris=np.maximum([96,60,31],np.minimum(iris,[189,143,123]))
        white=np.maximum(iris*.83,light*.42)
        radius,pupil=.388,.67
    elif style=='human':
        iris=np.maximum([56,35,22],np.minimum(iris,[166,140,131]))
        white=np.clip(.69*white+.31*np.array([245,235,222]),181,254)
        radius,pupil=.335,.607
    elif light.mean()<120:
        radius,pupil=.506,.815
        white=np.maximum(51.,light*.62)
        iris=np.maximum([35,38,55],iris)
    elif light[2]>light[0]+36 or mid[2]>mid[0]+39:
        radius,pupil=.405,.542
        white=np.maximum(white,[171,216,236])
        iris=np.maximum(mid*.82,.64*light)
    else:
        radius,pupil=.378,.74
        iris=np.clip(iris,27.,126.)
    return np.array([*iris,*white,radius,pupil],float)

def oblique(a,scene,side,angle):
    """Align with a lateral eye using a second independent color and depth pass."""
    image,z,cam,center,pair,step=scene
    box=pair[side]
    edge,_=eyelids.contour(image,box)
    middle=(box[:2]+box[2:])*.5
    inner=middle+.815*(edge-middle)
    at=eyelids.sample(z,inner)
    select=np.isfinite(at)
    if select.sum()<110:raise ValueError('missing rim')
    field=center+np.column_stack([(inner[select]-len(z)*.5)*step,at[select]])@cam.T
    import studio
    theta=np.degrees(np.arctan2(cam[1,2],cam[0,2]))
    next_cam=studio.camera(theta+(1.-side*2)*angle,2.)
    c=np.median(field,axis=0)
    pts=(field-c)@next_cam
    lo,hi=np.quantile(pts[:,:2],[.048,.952],axis=0)
    c+=next_cam[:,:2]@((lo+hi)*.5)
    span=np.maximum((hi-lo)*1.35,(box[2:]-box[:2])*.85*step)
    n=672
    pitch=3.05*span.max()/n
    canvas,depth=studio.project(a.surface(),n,n,next_cam,pitch,n*.5,c,flat=True)
    img=canvas[:,:,:3].copy()
    bounds=np.r_[-.5*span,.5*span]/pitch+n*.5
    return img,depth,next_cam,c,bounds,pitch

def lateral(image,z,box):
    """Recover the part of a lateral eye hidden from the front camera.

    The front estimate is a seed inside the near half. Grow in *both*
    directions in an oblique photograph. Keep only a contiguous color
    island bounded by a real rim. The final contour still comes from
    oriented edges in this view, never from the flood mask.
    """
    lo,hi=box[:2],box[2:]
    mid=(lo+hi)/2
    w,h=hi-lo
    lab=cv2.cvtColor(cv2.GaussianBlur(image,(0,0),1.6),cv2.COLOR_RGB2LAB).astype('f')
    y,x=np.mgrid[:len(z),:len(z)]
    radius=((x-mid[0])/w)**2+((y-mid[1])/h)**2
    seed=(radius<.21**2)&np.isfinite(z)
    if seed.sum()<64:raise ValueError('unseen iris')
    sample=np.median(lab[seed],axis=0)
    delta=lab-sample
    delta[:,:,0]*=.72
    distance=np.sqrt(np.sum(delta**2,axis=2))
    cutoff=np.clip(np.quantile(distance[seed],.96)+24.,39.,78.)
    mask=(distance<cutoff)&np.isfinite(z)
    mask=ndi.binary_fill_holes(mask)
    labels,count=ndi.label(mask)
    if not count:raise ValueError('no pattern')
    support=np.bincount(labels[seed],minlength=count+1)
    part=np.argmax(support[1:])+1
    if support[part]<.69*seed.sum():raise ValueError('broken pattern')
    region=labels==part
    y,x=np.nonzero(region)
    lo=np.array([x.min(),y.min()])
    hi=np.array([x.max(),y.max()])
    span=hi-lo
    if ((lo<11).any() or (hi>=len(z)-11).any() or span.min()<40 or
        abs((lo[1]+hi[1])*.5-mid[1])>.28*h or not .69*h<span[1]<1.29*h or
        not .53<span[0]/span[1]<1.56 or not .521<len(x)/np.prod(span)<.91):
        raise ValueError('unbounded pattern')
    return np.r_[lo-.051*span,hi+.051*span]

def socket(a,scene,style,side,angle,side_view=False,paired=None,fur=False):
    original,depth,axis,pivot,pair,pitch=scene
    image,z,cam,center,box,step=(oblique(a,scene,side,angle) if angle else
                                (original,depth,axis,pivot,pair[side],pitch))
    if side_view:box=lateral(image,z,box)
    if paired is not None:
        band=paired[0][side]
        score=.5+float(paired[1][side].mean())*.5
    else:band,score=columns(box,image,style)
    if side_view and score<.70:raise ValueError('low edge support')
    if score<.489:raise ValueError('no contrast')
    tone=band_color(image,band,style)
    if fur:tone=eyelid_fur(image,band,tone)
    px,Z,tb,metrics=depth_field(z,step,band,side_view,paired is not None)
    if side_view:
        if metrics['depth']>.719*metrics['width'] or metrics['repaired']>.025:
            raise ValueError('broken rim')
        metrics['side_view']=True
    xyz=np.concatenate([(px-len(z)*.5)*step,Z[:,:,None]],-1)@cam.T+center
    index,w,rigid=support(a,xyz)
    colors=eyelids.sample(image,px[8:-8,3:-3]).reshape(-1,3)
    report=dict(metrics,contrast=round(float(score),4),rigid=round(rigid,4),angle=angle)
    if style=='creature' and not side_view:
        import iris
        ring=iris.sample(image,band)
        if ring:report['annulus']=ring
    source=(((xyz-pivot)@axis)[:,:,:2]/pitch)+len(depth)*.5
    return dict(pts=xyz-a.at('head'),tone=tone,tb=tb,idx=index,w=w,source=source,forward=cam[:,2]),report,colors

def fit(a,folder):
    scene=eyelids.render(a,folder)
    if not scene:return
    image,z,cam,center,pair,step=scene
    style=json.loads((folder/'boxes.json').read_text())['type']
    summary=dict(type=style,eyes=[])
    arrays={}
    colors=[]
    reason=[]
    span=pair[:,2:]-pair[:,:2]
    thin=np.any(span[:,0]<span[:,1]*.6)
    obliques=() if thin else (0,29,43,18)
    far=(74,61,48,82) if style in ('animal','creature') and np.max(span[:,0]/span[:,1])<.92 else ()
    paired=None
    repair=a.folder/'felt.json'
    fur=(style in ('animal','creature') and repair.is_file() and
         'facial_transfer' in json.loads(repair.read_text()))
    if style=='human' and repair.is_file() and 'source_transfer' in json.loads(repair.read_text()):
        import palpebral
        paired=palpebral.fit(image,pair,C)
        if paired is None:raise ValueError('No reliable lid margins in recovered portrait')
        summary['lid_contrast']=paired[1].round(4).tolist()
        obliques=(0,)
    for angle in obliques+far:
        try:
            views=[socket(a,scene,style,i,angle,angle in far,paired,fur) for i in range(2)]
            widths=[item[1]['width'] for item in views]
            if max(widths)>min(widths)*1.42:raise ValueError('asymmetric')
            # A plausible 2D contour can still lie behind a fold or float
            # in front of fur. Try the remaining measured angles first.
            import eye_visibility
            eye_visibility.visible(a,views)
        except ValueError as exc:
            reason.append(str(exc))
            continue
        break
    else:raise ValueError(', '.join(reason))
    for i,(data,metrics,color) in enumerate(views):
        colors.append(color)
        summary['eyes'].append(metrics)
        for name,value in data.items():
            arrays[name+str(i)]=value
    p=profile(colors,style)
    if style=='creature':
        import iris
        if iris.apply(p,[v.get('annulus') for v in summary['eyes']]):summary['sampled_iris']=True
    if paired is not None:
        # The dark eyelash band is part of the opening on a repaired
        # socket. Seat the eye under it, with a little ambient occlusion.
        p[6:]=[.289,.552]
        p[3:6]*=[.861,.842,.832]
        summary['gaze_range']=[.093,.063]
    elif style=='human':
        ambient(p,summary)
    if summary['eyes'][0].get('side_view') and style=='creature':
        # From head on, a side pupil otherwise occludes almost the
        # entire iris. Keep some of the measured hue in the near rim.
        p[6]=min(p[6],.47)
        p[7]=min(p[7],.581)
        if p[:3].max()>55. and np.ptp(p[:3])>24.:
            p[:3]*=np.clip(184./p[:3].max(),1.,1.45)
    summary['style']=np.round(p,3).tolist()
    arrays.update(profile=p,cam=cam)
    widths=[entry['width'] for entry in summary['eyes']]
    if max(widths)>min(widths)*1.42:raise ValueError('asymmetric')
    return arrays,summary

def ambient(profile,summary):
    if summary.get('type')!='human' or 'gaze_range' in summary:return
    # Seat broad, bright eyes below the lid edge. The photographed
    # sclera includes studio lighting and will be lit again at runtime.
    profile[3:6]*=[.885,.879,.871]
    profile[6:]=[.362,.588]
    summary['gaze_range']=[.138,.089]
    summary['style']=np.round(profile,3).tolist()

def relight(folder):
    report=json.loads((folder/'socket.json').read_text())
    with np.load(folder/'sockets.npz',allow_pickle=False) as f:arrays=dict(f)
    ambient(arrays['profile'],report)
    np.savez_compressed(folder/'sockets.npz',**arrays)
    faceview.write(folder/'socket.json',report)

def save(a,folder):
    result=None
    report=dict(enabled=False)
    try:result=fit(a,folder)
    except ValueError as err:report['reason']=str(err)
    if result:
        arrays,stats=result
        np.savez_compressed(folder/'sockets.npz',**arrays)
        report.update(stats,enabled=True)
    faceview.write(folder/'socket.json',report)
    print(folder.name,report,flush=True)
    return result

if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('keys',nargs='+')
    ap.add_argument('--preview',type=Path)
    args=ap.parse_args()
    if args.preview and (len(args.keys)!=1 or not args.preview.is_dir()):
        ap.error('One portrait and an existing temporary directory required')
    for key in args.keys:
        folder=Path('Expressions')/key
        if not (folder/'boxes.json').is_file():continue
        if save(faceview.actor(key),folder) is not None and args.preview:
            import acting
            acting.photo(key,preview=args.preview/'acting.png')

def performance(folder):
    track=folder/'performance.npy'
    if not track.is_file():return np.zeros((0,3))
    samples=np.load(track,allow_pickle=False)
    limits=json.loads((folder/'socket.json').read_text()).get('gaze_range')
    if limits is not None:
        # The wider aperture of an open close-up is not the entire sclera.
        a=np.array(limits)
        if a.shape!=(2,) or not ((a>0)&(a<=.19)).all():raise ValueError('Invalid gaze range')
        samples[:,1:]=a*np.tanh(samples[:,1:]/a)
    return samples

def packet(folder,allow_unfilmed=False,clips=None,actor=None):
    manifest=folder/'socket.json'
    if not manifest.is_file() or not json.loads(manifest.read_text())['enabled']:return b''
    report=json.loads(manifest.read_text())
    data=np.load(folder/'sockets.npz',allow_pickle=False)
    track=folder/'performance.npy'
    layers={}
    edits=folder/'shutter.npz'
    if edits.exists() and clips:
        with np.load(edits,allow_pickle=False) as recorded:
            for key in sorted(set(recorded.files)&set(clips)):
                close=recorded[key]
                if close.shape!=(len(clips[key]['poses']),) or not np.isfinite(close).all():
                    raise ValueError('Wrong shutter duration for '+key)
                layers[key]=close
    from expression_bake import lids
    layers={k:np.rint(np.clip(v,0.,1.)*65535).astype('<u2')
            for k,v in lids(actor,layers,clips or {}).items()}
    if not track.is_file() and not allow_unfilmed and not layers:return b''
    samples=performance(folder)
    if samples.shape!=(len(samples),3) or not np.isfinite(samples).all():raise ValueError('track')
    if not 0<=len(samples)<=2400:raise ValueError('duration')
    f=io.BytesIO()
    def write(arr,kind='<f4'):
        value=np.array(arr,dtype=kind)
        assert np.isfinite(value).all()
        f.write(value.tobytes())
    def rgb(arr):
        write(np.rint(np.clip(arr,0,255)),'u1')
    f.write(b'EYE2' if layers else b'EYE1')
    import led
    prof=data['profile'].copy()
    if led.panel(actor):prof[:3]=led.color(actor,prof)
    rgb(prof[:6])
    write(prof[6:])
    write(len(samples),'<i4')
    for i in range(2):
        k=str(i)
        write(report['eyes'][i]['width'])
        write(data['forward'+k] if 'forward'+k in data else data['cam'][:,2])
        write(data['tb'+k])
        rgb(data['tone'+k])
        write(data['pts'+k])
        write(data['idx'+k],'u1')
        rgb(data['w'+k]*255)
    write(np.rint(np.clip(samples,[0,-.19,-.19],[1,.19,.19])*32767),'<i2')
    assert f.tell()==22+2*(16+14*C+14*C*R)+len(samples)*6
    if layers:
        write(len(layers),'<i4')
        for name,values in layers.items():
            label=name.encode('ascii')
            write(len(label),'<i4')
            f.write(label)
            write(len(values),'<i4')
            write(values,'<u2')
    return f.getvalue()
