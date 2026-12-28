"""Choose the front of a floating reconstruction from its own concept.

Symmetric silhouettes give no hint whether TRELLIS.2 placed the face on
+X or -X. Compare local color details on both halves of the upper body,
ignoring the contour, light falloff and dangling appendages. Ambiguous
or artist-directed yaw stays untouched.
"""
import re
import cv2
import numpy as np


def patch(image):
    if image.ndim!=3 or image.shape[2]!=4:return
    mask=image[:,:,3]>150
    yy,xx=np.nonzero(mask)
    if len(yy)<512:return
    lo,hi=yy.min(),yy.max()+1
    left,right=xx.min(),xx.max()+1
    if min(hi-lo,right-left)<32:return
    crop=image[lo:hi,left:right]
    if not .4<crop.shape[1]/crop.shape[0]<2.5:return
    scale=(112,112)
    mask=cv2.resize(crop[:,:,3],scale,interpolation=cv2.INTER_AREA)>225
    col=cv2.resize(crop[:,:,:3],scale,interpolation=cv2.INTER_AREA).astype('f')
    def blur(arr,sigma):return cv2.GaussianBlur(arr,(0,0),sigma)
    support=mask.astype('f')
    weight=blur(support,8.)
    m=blur(col*support[...,None],8.)/np.maximum(weight,.01)[...,None]
    delta=blur((col-m)*support[...,None],1.4)
    # A uniform crown under cool lighting is not a face landmark.
    valid=cv2.erode(mask.astype('uint8'),np.ones((7,7),'uint8')).astype(bool)&(weight>.72)
    valid[:5]=False
    valid[69:]=False
    return delta,valid


def score(target,front,back):
    if target is None or front is None or back is None:return
    # Keep the same vertical offset and scale bias for the two halves.
    # A rounded brow reconstructs flatter than the shaded concept.
    def register(view):
        best=None
        for dy in range(-12,13,3):
            for dx in range(-6,7,3):
                values=[]
                for x,d in ((slice(8,55),-dx),(slice(57,104),dx)):
                    ox=slice(x.start+d,x.stop+d)
                    y=slice(max(6,6-dy),min(45,45-dy))
                    oy=slice(y.start+dy,y.stop+dy)
                    use=target[1][y,x]&view[1][oy,ox]
                    if use.sum()<570:break
                    src=target[0][y,x][use]
                    dst=view[0][oy,ox][use]
                    rms=lambda c:float(np.sqrt(np.mean(c*c)))
                    a,b=rms(src),rms(dst)
                    if not (a>=5. and b>=5.):break
                    values.append(float(np.mean(src*dst))/(a*b))
                if len(values)==2:
                    row=(min(values),sum(values)*.5,dy,dx)
                    if best is None or row>best:best=row
        if best is None:return dict(weak=0.,mean=0.,offset=[0,0])
        return dict(weak=round(best[0],4),mean=round(best[1],4),offset=list(best[2:]))
    a,b=register(front),register(back)
    turn=b['weak']>.42 and b['weak']>a['mean']+.23
    return dict(front=a,back=b,turn=turn)


def bearing(mesh,image):
    import studio
    p=mesh['v']
    c=(p.max(0)+p.min(0))*.5
    s=np.ptp(p,0).max()*1.10/300
    def project(yaw):
        return patch(studio.project(mesh,300,300,studio.camera(yaw),s,150,c,flat=True)[0])
    return score(patch(image),project(0),project(180))


def paired_eyes(spec):
    """Keep ambiguous markings and intentionally hidden faces as drawn."""
    original=spec.get('original','')
    text=(original+' '+spec.get('prompt','')).lower().replace('-',' ')
    if re.search(r'\b(?:eye ?less|face ?less|cyclops|blindfold|visor|no face|single eye|one eye)\b'
                 r'|\b(?:no|without|hidden|closed|covered|obscured)\b[^.,;]{0,24}\beyes?\b'
                 r'|\beyes?\b[^.,;]{0,15}\b(?:hidden|closed|covered|obscured|shut)\b'
                 r'|\beye ?(?:like|spots?|shaped|pattern|markings?)\b'
                 r'|\b(?:spots?|markings?|patterns?|tail)\b[^.,;]{0,25}\beyes?\b',text):
        return False
    return bool(re.search(r'\beyes\b',text))


def choose(spec,mesh,concept):
    if spec['rig']!='hover' or 'yaw' in spec or concept is None:return
    if not paired_eyes(spec):return
    image=cv2.imread(str(concept),cv2.IMREAD_UNCHANGED)
    if image is None or image.ndim!=3 or image.shape[2]!=4:return
    return bearing(mesh,image[:,:,[2,1,0,3]])
