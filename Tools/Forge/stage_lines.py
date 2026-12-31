"""Keep fast, wide animals in both orthographic views."""
import numpy as np

MOVES={
    'walk':'Four slow marching cycles in place. Lift one diagonal group of feet, reach, set them down gently and press back, then change groups. Keep the body level.',
    'run':'Six quick alternating cycles of running in place. A small wave of lift travels down the legs from front to back. Each planted foot sweeps back as the opposite pad recovers. Low, springy shell.',
    'sprint':'Sprint in place, fast and low. Strong rapid alternating lifts, trailing feet kick up and recover. Keep the same distance from the camera.',
    'left':'Perform a leftward side-step cycle in place. The feet on its left reach outward and plant. The other feet follow and gather. Repeat four times, with a slight left lean.',
    'right':'Perform a rightward side-step cycle in place. The feet on its right reach outward and plant. The other feet follow and gather. Repeat four times, with a slight right lean.',
    'reverse':'March backwards in place. Rear feet reach back, plant then sweep toward the head. Alternate left and right. Four distinct cycles.'
}


def paired(actor,name):
    aux=actor.get('aux',{})
    return (name in MOVES and actor['spec']['rig']=='crawler' and
            aux.get('pairs') in (2,3,4,5) and len(aux.get('claws',{}).get('sockets',[]))==2)


def sprint(actor):
    """First four-step free sprint only, for the two tested pad counts.

    A strong forward lean took the beetle to the edge of its side view.
    Keep the cameras in place and let the feet supply the running speed.
    """
    aux=actor.get('aux',{})
    pairs=aux.get('pairs')
    if (actor['spec']['rig']!='crawler' or 'claws' in aux or pairs not in (3,4)
            or len(aux.get('feet',()))!=2*pairs):
        return None
    return ('Locked wide studio shot. Two fixed cameras show the same small creature exactly as pictured. '
            'Left panel sees the front, right panel sees the side facing screen right. '
            'The two actions stay in sync. '+MOVES['sprint']+
            ' The body stays over the original mark. Each foot lifts, reaches forward, presses down and sweeps back.'
            ' Preserve all '+str(2*pairs)+' distinct color-marked feet and every marking. '
            'In each panel the body stays centered at its original size with empty space all around it. '
            'The floor line, grey wall and black divider stay perfectly still. Keep the first framing to the last frame.')


def direction(actor,name,ruled=False):
    """Keep lens language separate from the character's gait."""
    count=actor['aux']['pairs']*2
    if count not in (4,6,8,10) or not actor['aux'].get('claws',{}).get('sockets'):
        raise ValueError('Requires two measured pincer sockets')
    backdrop=('The thin measurement lines and floor markers are stationary. ' if ruled else
              'The grey floor edge and narrow black divider are stationary. ')
    animal='praying mantis' if count==4 else 'crab'
    return (f'Locked-off long shot. Two fixed orthographic cameras record one colorful {animal} on a treadmill. '
            'Left panel looks straight at its face, right panel shows its side facing screen right. '
            'Both views stay wide and show the whole animal at its original small size, with empty space on all sides. '+
            backdrop+'The two views move in precise sync. '+MOVES[name]+' '+
            'All '+str(count)+' color-marked walking feet are distinct and touch the floor. '
            'Keep both pincers raised in front, swaying slightly in time. '
            'The center of the shell stays above its original floor mark. '
            'Keep the framing identical from first frame to last.')


def backdrop(cfg,scale=2):
    """Neutral field with fixed orthographic rulers. Made before rasterizing the actor."""
    import cv2
    cut=cfg['layout']['W_FRONT']
    ground=cfg['layout']['GROUND_V']
    image=np.full((720*scale,1280*scale,3),[128,130,134],dtype=np.uint8)
    image[ground*scale:]=[152,154,158]
    def line(x,y,w,h,level,n):
        color=(level,level+2,level+4)
        cv2.line(image,(x*scale,y*scale),((x+w)*scale,(y+h)*scale),color,n*scale,cv2.LINE_AA)
    for left,right in ((0,cut),(cut,1280)):
        for i in range(1,12):
            y=ground-i*40
            if y<16:break
            if i%2==0:line(left+2,y,right-left-4,0,114,1)
            for x,sign in ((left+12,1),(right-12,-1)):
                line(x,y,sign*(21 if i%2==0 else 12),0,88,2)
        mid=(left+right)//2
        line(left+3,ground,right-left-6,0,94,2)
        line(mid-13,ground+27,26,0,110,3)
        line(mid,ground+21,0,14,110,3)
        for j in (-1,1):
            x=mid+j*((right-left)//2-32)
            line(x,ground+32,0,24,110,3)
            line(x,ground+56,-j*37,0,110,3)
    return image


def mark_plate(rgb,cfg):
    """Draw camera marks on the exact flat colours of the original set.

    Old actors can have updated rig weights after the first shoot. Reusing
    the archived plate keeps all subject pixels and antialiasing identical.
    """
    import cv2
    if rgb.shape!=(720,1280,3) or rgb.dtype!=np.uint8:
        raise ValueError("Expected the original uncompressed reference")
    field=np.empty_like(rgb)
    field[:]=[128,130,134]
    field[int(cfg['layout']['GROUND_V']):]=[152,154,158]
    flat=(rgb==field).all(2)
    # Protect all pixels that touch a silhouette, including the divider.
    clear=cv2.erode(flat.astype(np.uint8),np.ones((3,3),np.uint8))!=0
    if not .35<clear.mean()<.992:raise ValueError("Missing subject or stage")
    grid=cv2.resize(backdrop(cfg),(1280,720),interpolation=cv2.INTER_AREA)
    return np.where(clear[:,:,None],grid,rgb)


def ensure_plate(folder,cfg):
    """Create this job's stationary ruler plate once, checking it on retries."""
    import cv2
    src=cv2.imread(str(folder/'ref.png'))
    if src is None:raise ValueError("Missing reference actor")
    rgb=mark_plate(src[:,:,::-1],cfg)
    dest=folder/'ruled.png'
    if dest.exists():
        if not np.array_equal(cv2.imread(str(dest)),rgb[:,:,::-1]):
            raise ValueError("Changed ruler plate")
    else:
        part=folder/'ruled.tmp.png'
        if not cv2.imwrite(str(part),rgb[:,:,::-1]):raise OSError("Cannot write ruler plate")
        part.replace(dest)


def reference(a,cfg):
    import camera,pose,cv2
    a.shape_grip=False
    p=pose.sample(a,.03,g=-1,aim=.73)
    images,_=camera.pair(a,p,cfg,scale=2,power=.68)
    rgba=np.hstack(images)
    out=np.where(rgba[:,:,3:]!=0,rgba[:,:,:3],backdrop(cfg))
    x=cfg['layout']['W_FRONT']*2
    out[:,x-4:x+4]=[34,34,38]
    return cv2.resize(out,(1280,720),interpolation=cv2.INTER_AREA)
