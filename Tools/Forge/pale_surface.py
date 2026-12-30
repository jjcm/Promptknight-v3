"""Protect light fur, fabric and faces on clean white character sheets.

A high colour threshold can make a mask pass the foot counter by punching a
hole through a body. Test against the uncut RGB image before counting feet.
Only a connected, bounded region distinct from the measured studio surround
can be added. Never change RGB values or fill an actual background opening.
"""
import cv2
import numpy as np


def repair(d,white,mask,threshold):
    if min(white)<225 or threshold<15 or min(d.shape)<64:return mask,None
    h,w=d.shape
    band=max(2,min(h,w)//100)
    rim=np.concatenate([d[:band].ravel(),d[-band:].ravel(),d[:,:band].ravel(),d[:,-band:].ravel()])
    limit=max(5.,float(np.quantile(rim,.998))+3.)
    if limit>min(threshold*.7,17.):return mask,None
    kernel=np.ones((3,3),np.uint8)
    lo=cv2.morphologyEx((d>limit).astype('uint8'),cv2.MORPH_CLOSE,kernel)
    n,l,stats,_=cv2.connectedComponentsWithStats(lo,8)
    if n<=1:return mask,None
    counts=np.bincount(l[mask!=0],minlength=n)
    ref=1+int(counts[1:].argmax())
    base=int(mask.sum())
    if not base or counts[ref]<base*.97:return mask,None
    x,y,s,t,area=map(int,stats[ref])
    if area<base*1.008:return mask,None
    _,y0,_,t0=cv2.boundingRect(mask)
    # If a brighter cutout touches the image borders, it could be a
    # background ramp. Do not follow it. Reject severe discrepancies on
    # a clean sheet, for example when only an eye or hat survives.
    if min(x,y,w-x-s,h-y-t)<band//2 or area>lo.size*.90:return mask,None
    candidate=l==ref
    add=candidate & (mask==0)
    # Ignore tiny extra rims and colour fringes. Look for wide missing
    # regions, including saturated eyes that were discarded as islands.
    radius=max(2,round(.003*min(s,t)))
    core=cv2.erode(add.astype('uint8'),np.ones((2*radius+1,)*2,'u1'))
    # An external grey patch near the floor is often a cast shadow.
    foot=y0+int(.89*t0)
    core[foot:]=0
    count=int(core.sum())
    if count<max(32,base*.003):return mask,None
    # Extend only above the soles. A secondary silhouette leaking to the
    # ground cannot bridge two separate feet or merge a painted shadow.
    add[foot:]=False
    if int(add.sum())>base*.75 or t0*.74<max(0,y0-y):
        raise ValueError('Weak object boundary disagrees with the main silhouette')
    # Do not revive an isolated shadow or a separate object that only
    # touches the support region under the feet.
    joined=(mask | add.astype('uint8'))
    _,l,stats,_=cv2.connectedComponentsWithStats(joined,8)
    joined=(l==1+np.argmax(stats[1:,4])).astype('uint8')
    added=int(joined.sum())-base
    if added<=0:return mask,None
    return joined,dict(pixels=added,core=count,threshold=round(limit,2),
                       original=base,restored=int(joined.sum()))
