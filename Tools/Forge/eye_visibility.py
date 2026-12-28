"""Depth-test the actor's actual fitted eye surfaces before filming and on final assembly."""
import numpy as np


def camera(eyes):
    front=np.mean([e['forward'] for e in eyes],axis=0)
    across=np.cross(front,[0.,0.,1.])
    if np.linalg.norm(across)<.01:raise ValueError('No horizontal eye direction')
    front/=np.linalg.norm(front)
    across/=np.linalg.norm(across)
    return np.column_stack([across,np.cross(front,across),front])


def fraction(depth,patch,width):
    inside=np.isfinite(patch)
    n=int(inside.sum())
    if n<8:raise ValueError('Eye cannot be projected onto a face camera')
    visible=(patch>depth)&inside
    separated=(patch[visible]-depth[visible])>.35*width
    return round(float(visible.sum()/n),5),round(float(separated.sum()/n),5),visible


def projection(surface,lens,widths,axis):
    import studio
    width,height=640,320
    extent=np.vstack([patch['v'] for patch in lens])@axis
    center=((extent.min(0)+extent.max(0))*.5)@axis.T
    pitch=max(np.ptp(extent[:,:2],axis=0)/[width,height])*1.42
    if not np.isfinite(pitch) or pitch<=0:raise ValueError('Collapsed eye surface')
    def photo(obj):return studio.project(obj,width,height,axis,pitch,height*.5,center)
    image,body=photo(surface)
    values,gaps=[],[]
    for patch,width_cm in zip(lens,widths):
        pix,depth=photo(patch)
        coverage,floating,visible=fraction(body,depth,width_cm)
        values.append(coverage)
        gaps.append(floating)
        image[visible]=pix[visible]
    return values,gaps,image


def visible(a,views):
    """Test the two fully open apertures against the face, ignoring color."""
    import eyeview
    axis=camera([v[0] for v in views])
    width=[v[1]['width'] for v in views]
    lens=[]
    for side,(data,_,_) in enumerate(views):
        key=str(side)
        raw={'profile':np.array([96.,116.,126.,238.,238.,238.,.35,.52]),
             'pts'+key:data['pts'],'tb'+key:data['tb']}
        lens.append(eyeview.surface(a,raw,side,res=96))
    values,gaps,_=projection(a.surface(),lens,width,axis)
    for side,(pixels,gap) in enumerate(zip(values,gaps)):
        if pixels<.50:raise ValueError('occluded aperture')
        if gap>.50:raise ValueError('detached aperture')
        views[side][1].update(visible=pixels,separated=gap)


def validate(eyes,profile,bone_count):
    if (len(eyes)!=2 or profile.shape!=(8,) or not np.isfinite(profile).all()
            or min(profile[6:])<=0.):raise ValueError('Invalid cooked eye profile')
    for e in eyes:
        if (not np.isfinite(e['width']) or not e['width']>0 or
                not .975<=np.linalg.norm(e['forward'])<=1.025 or
                not np.isfinite(e['lid']).all() or not np.isfinite(e['tb']).all() or
                np.min(e['joints'])<0 or np.max(e['joints'])>=bone_count or
                not np.isfinite(e['weights']).all() or e['weights'].min()<0. or e['weights'].max()>1.):
            raise ValueError('Invalid cooked eye geometry')


def positions(rest,p,r,points,index,weights):
    """Apply rest-space skin weights as in the game, without scale."""
    offsets=points[:,None,:]-rest[index]
    moved=p[index]+np.einsum('vkij,vkj->vki',r[index],offsets)
    return np.einsum('vki,vk->vi',moved,weights)


def playback(actor,eyes,profile,surface,rest,head,frames,*,preview=None):
    import eyeview
    validate(eyes,profile,len(rest))
    base=camera(eyes)
    patches=[]
    for side,e in enumerate(eyes):
        k=str(side)
        raw={'profile':profile,'pts'+k:e['lid'],'tb'+k:e['tb']}
        patch=eyeview.surface(actor,raw,side,res=192)
        patch['joints']=np.column_stack([np.full(len(patch['v']),head),e['joints'].ravel()])
        wt=e['weights'].ravel()
        patch['weights']=np.column_stack([1.-wt,wt])
        patches.append(patch)
    checks=[]
    for clip,frame,p,r in frames:
        def deform(mesh):
            index,wt=mesh['joints'],mesh['weights']
            pts=positions(rest,p,r,mesh['v'],index,wt)
            return dict(mesh,v=pts,n=mesh['n']@r[head].T)
        lens=[deform(patch) for patch in patches]
        axis=r[head]@base
        values,gaps,image=projection(deform(surface),lens,[e['width'] for e in eyes],axis)
        checks.append(dict(track=clip,frame=frame,visible=values,separated=gaps))
        if clip=='idle' and preview is not None:
            import cv2
            from production_checkpoint import pending
            image[image[:,:,3]==0,:3]=[48,65,92]
            success,png=cv2.imencode('.png',image[:,:,[2,1,0]])
            if not success:raise OSError('Could not encode eye panel')
            with pending(preview) as out:out.write(png.tobytes())
    # A hand or a raised coil can cover a face in one action. A cornea
    # hidden even in both static views merits holding this skin for review.
    hidden=[side for side in range(2) if max(s['visible'][side] for s in checks[:2])<.50]
    loose=[side for side in range(2) if min(s['separated'][side] for s in checks[:2])>.50]
    return dict(controls=True,minimum=min(min(s['visible']) for s in checks),checks=checks,
                hidden=hidden,detached=loose)


def sample_index(name,rot):
    n=len(rot)
    if name=='idle':return 0
    trim=n//10
    deviation=np.sum((rot[trim:n-trim]-np.eye(3))**2,axis=(1,2,3))
    return trim+int(np.argmax(deviation))


def export_review(a,clips,folder,quantize):
    """Repeat the open-eye depth check after every surface and weight edit.

    Keep a natural blink out of these probes. The exported control points,
    attachments and bone rotations use the same precision as the game.
    """
    import json
    import influences,pose
    from scipy.spatial.transform import Rotation
    info=json.loads((folder/'socket.json').read_bytes())
    if not info['enabled'] or len(info['eyes'])!=2:raise ValueError('Missing aperture measurements')
    eyes=[]
    with np.load(folder/'sockets.npz',allow_pickle=False) as data:
        profile=data['profile']
        for i,item in enumerate(info['eyes']):
            k=str(i)
            eyes.append(dict(lid=data['pts'+k].astype('<f4'),tb=data['tb'+k].astype('<f4'),
                            width=item['width'],forward=data['forward'+k] if 'forward'+k in data else data['cam'][:,2],
                            joints=data['idx'+k],weights=np.rint(data['w'+k]*255.)/255.))
    def samples():
        yield 'rest',0,a.p,np.broadcast_to(np.eye(3),(len(a.p),3,3))
        for name in ('idle','run','jump','aim_rifle'):
            frames=clips[name]['poses']
            i=sample_index(name,np.stack([p.r for p in frames]))
            local=Rotation.from_quat(quantize(frames[i].local())).as_matrix()
            p=pose.Pose(a).from_local(frames[i].p[0],local)
            yield name,i,p.p,p.r
    surface=dict(a.surface(),weights=influences.quantize(a)/255.)
    return playback(a,eyes,profile,surface,a.p,a.index['head'],samples())
