"""Estimate the eye line and mantle shape on an isolated octopus concept.

Guides art selection and the weapon reference. The eyelid fit uses
calibrated renders of the reconstructed head, not these coordinates.
"""
import cv2
import numpy as np


def describe(image):
    y,x=np.where(image[:,:,3]>143)
    if not len(x):return {}
    x0,x1=x.min(),x.max()+1
    y0,y1=y.min(),y.max()+1
    # Work in normalized image coordinates, independent of prompt size.
    h=int(y1-y0)
    w=round((x1-x0)*320./h)
    if w<180 or w>1240:return {}
    a=cv2.resize(image[y0:y1,x0:x1],(w,320),interpolation=cv2.INTER_AREA)
    mask=a[:,:,3]>128
    # Use the median midline above the web. The outer tips may be asymmetric.
    centers=[]
    width=[]
    for row in mask[51:128]:
        col=np.flatnonzero(row)
        if len(col):
            # Upper tips can occupy a separate interval on each side.
            runs=np.split(col,np.flatnonzero(np.diff(col)>1)+1)
            middle=min(runs,key=lambda u:abs((u[-1]+u[0])*.5-w*.5))
            if len(middle)<9:continue
            centers.append((middle[-1]+middle[0])*.5)
            width.append(len(middle))
    if not centers:return {}
    center=int(round(np.median(centers)))
    if center<93 or center>w-94:return {}
    # Distinct bright sclerae and colored irises, or two dark beads,
    # have contrast in both axes. Uniform patches of skin, a brim or
    # a single tiny badge are weaker evidence even if symmetrical.
    body=a[:213,center-92:center+93]
    inside=(body[:,:,3]>159).astype('uint8')
    depth=cv2.distanceTransform(inside,cv2.DIST_L2,5)
    bgr=body[:,:,:3].astype('f')
    def blur(v,s):return cv2.GaussianBlur(v,(0,0),s)
    def score(scale):
        v=blur(bgr,.17*scale)
        vs=blur(v*v,scale)
        diff=np.sqrt(np.maximum(0,vs-blur(v,scale)**2).mean(2))
        texture=np.linalg.norm(v-blur(v,scale),axis=2)*np.clip((depth-1.)/scale,0.,1.)
        return blur(texture,scale)*np.sqrt(diff)*np.clip((depth-2.)/scale,0.,1.)
    evidence=score(4.)+.64*score(7.)
    side=evidence[:,93:]
    other=evidence[:,:92][:,::-1].copy()
    paired=np.sqrt(cv2.dilate(other,np.ones((7,11),'uint8'))*side)
    # A collar or a band at the base of the arms may also be
    # reflective. Prefer isolated features above the bottom third.
    yy,xx=np.indices(side.shape)
    paired*=1.-.6*np.clip((yy-150)/39.,0.,1.)
    paired*=np.clip(np.minimum(xx-8.,69.-xx)/9.,0.,1.)*np.clip(np.minimum(yy-29.,201.-yy)/15.,0.,1.)
    j,k=np.unravel_index(np.argmax(paired),paired.shape)
    top_width=float(np.median(width)/320)
    return dict(eye=round(float(j)/320.,4),span=round(float(k+1)/160.,4),
                strength=round(float(paired[j,k]),1),dome=round(top_width,4))


def adjustment(measurement):
    if not measurement:return 0.
    # A high camera is useful to see all eight tips, but a pair of
    # eyes in the top fifth of the mantle will often be pointing at
    # the sky when we take the front portrait. Leave low-contrast art
    # to the language/vision review, including eyeless designs.
    trust=np.clip((measurement['strength']-193.)/331.,0.,1.)
    eye=measurement['eye']
    dome=measurement['dome']
    penalty=1.27*np.clip((.306-eye)/.108,0.,1.)
    bonus=.52*np.clip((eye-.279)/.15,0.,1.)
    frame=.26*np.clip((dome-.343)/.172,0.,1.)
    return round(float(trust*(bonus+frame-penalty)),4)


def rank(image,record):
    data=describe(image)
    bias=adjustment(data)
    record['layout']=data
    record['placement']=bias
    return record['score']+bias


def grip_bias(measured):
    """Displace the filmed grip to let the support arm pass below the eyes."""
    if not measured:return [0.,0.,0.]
    confidence=np.clip((measured['strength']-194.)/266.,0.,1.)
    drop=confidence*np.clip(measured['eye']-.361,0.,.205)
    side=np.clip(.5*measured['span']+.132-.204,.026,.132)
    return [round(float(x),5) for x in (drop*.485,side*drop/.205,-drop*.968)]


def sightline(surface,h):
    # Use the projected 3D head. The camera tilt in a drawing can be very
    # different from that of the finished character on level ground.
    import studio
    image=studio.project(surface,1024,422,studio.camera(0),h/372.,211.,[0.,0.,h*.5])[0]
    result=describe(image[:,:,[2,1,0,3]])
    return dict(measurement=result,offset=grip_bias(result))

