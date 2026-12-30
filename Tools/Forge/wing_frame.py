"""Recover a flying bind from a vertical, fully spread pair of insect wings.

A front-on reconstruction often puts the largest extent in Y (span),
the second in Z (chord) and only the thickness of the thorax in X.
The bird fitter expects the chord to extend forward. Estimate one rigid
change of basis before fitting. The UVs, proportions and topology survive.
"""
import re

import numpy as np


def upright(points, spec):
    """Return a pitch matrix and a receipt, or leave the regular fit alone.

    Input is centred, after the ordinary yaw alignment, before scaling.
    Only consider a shape that would fail the flight depth check.
    """
    if (spec.get('rig')!='ray' or not spec.get('winged') or 'yaw' in spec
            or 'landmarks' in spec or len(points)<1200):
        return
    from brief import natural_insect
    text=spec.get('original',spec.get('prompt',''))
    if (not natural_insect(text) or
            re.search(r'\b(upright|vertical|perching|perch|hanging|pinned|flat|drawing|sticker|pin|badge|logo|kite|banner|poster)\b',text,re.I)):
        return
    if not np.isfinite(points).all():return
    depth,span,height=np.ptp(points,axis=0)
    if not (.047*span<depth<=.16*span and .255*span<height<.69*span):return
    v=(points-(points.max(0)+points.min(0))*.5)/span
    x,y,z=v.T
    core=v[np.abs(y)<.098]
    if len(core)<100 or np.ptp(core[:,2])<.62*height/span:return
    belly=np.ptp(np.quantile(core[:,0],[.02,.98]))
    if belly<.057:return

    # Measure each panel separately. A folded wing, a fragment near the
    # opposite tip or a dense, uniformly thin plaque isn't a flying fan.
    lean=[]
    for sign in (-1.,1.):
        wing=v[y*sign>.16]
        if len(wing)<max(120,.08*len(v)):return
        if (np.histogram(sign*y,bins=np.linspace(.04,.46,10))[0]<6).any():return
        chord=wing[:,[0,2]]
        lam,axes=np.linalg.eigh(np.cov(chord.T))
        if lam[1]<.00095 or lam[0]>.084*lam[1]:return
        # Thin measured normal to each panel, even if the tip turns.
        if np.ptp(np.quantile(chord@axes[:,0],[.045,.955]))>.585*belly:return
        angle=np.arctan2(axes[0,1]*np.sign(axes[1,1]),abs(axes[1,1]))
        if abs(angle)>.33:return
        lean.append(angle)
    if abs(lean[0]-lean[1])>.22:return

    # The face and lettering should still read from the front. Put the
    # fan halfway between a display pose and level flight.
    pitch=float(np.clip(np.pi/4.-np.mean(lean),np.radians(34.),np.radians(48.)))
    c,s=np.cos(pitch),np.sin(pitch)
    rotation=np.array([[c,0.,s],[0.,1.,0.],[-s,0.,c]])
    chord=np.ptp(v@rotation[0])
    if not .18<chord<.72:return
    return rotation,dict(pitch_deg=round(float(np.degrees(pitch)),3),
                         depth_span_before=round(float(depth/span),5),
                         depth_span_after=round(float(chord),5))


def features(rgba):
    """Fixed image space for the centre of a wide transparent silhouette."""
    import cv2
    if rgba is None or rgba.ndim!=3 or rgba.shape[2]!=4:return
    y,x=np.nonzero(rgba[:,:,3]>127)
    if len(x)<400:return
    crop=rgba[y.min():y.max()+1,x.min():x.max()+1]
    h,w=crop.shape[:2]
    if min(h,w)<64 or not 1.3<w/h<4.4:return
    small=cv2.resize(crop,(320,160),interpolation=cv2.INTER_AREA)
    mask=small[:,:,3]>230
    rgb=small[:,:,:3].astype('f')
    def blur(v,s):return cv2.GaussianBlur(v,(0,0),s)
    weight=blur(mask.astype('f'),6.)
    detail=rgb-blur(rgb*mask[...,None],6.)/np.maximum(.01,weight[...,None])
    valid=cv2.erode(mask.astype('uint8'),np.ones((3,3),'uint8')).astype(bool)
    return blur(detail*valid[...,None],1.4),valid


def match(source,trial):
    """Find one translation shared by both halves of the head and body."""
    if source is None or trial is None:return
    src,valid=source
    dst,mask=trial
    best=None
    for dx in range(-8,9,2):
        for dy in range(-14,15,2):
            values=[]
            for lo,hi in ((129,159),(161,191)):
                a=np.s_[16:100,lo:hi]
                b=np.s_[16+dy:100+dy,lo+dx:hi+dx]
                overlap=valid[a]&mask[b]
                if overlap.sum()<720:break
                x,y=src[a][overlap],dst[b][overlap]
                nx,ny=np.sqrt(np.mean(x*x)),np.sqrt(np.mean(y*y))
                if min(nx,ny)<=4.:break
                values.append(float(np.mean(x*y)/(nx*ny)))
            if len(values)==2:
                point=(min(values),sum(values)*.5)
                if best is None or point>best:best=point
    return best


def bearing(mesh,v,concept):
    """An ambiguous result cannot reverse a face or choose a side-on view."""
    import cv2,studio
    image=cv2.imread(str(concept),cv2.IMREAD_UNCHANGED)
    if image is None or image.ndim!=3 or image.shape[2]!=4:return
    source=features(image[:,:,[2,1,0,3]])
    if source is None:return
    # Flat lighting means this comparison uses only geometry and albedo.
    # Leave the actual normals for the one final change of basis.
    center=(v.min(0)+v.max(0))*.5
    units=np.ptp(v,0).max()/720*1.05
    def compare(az):
        view,_=studio.project(dict(mesh,v=v),720,720,studio.camera(az,0),
                              units,360,center,flat=True)
        return match(source,features(view))
    a,b=compare(0),compare(180)
    if a is None or b is None:return
    if a[0]>.5 and a[0]>b[1]+.20:return 0
    if b[0]>.5 and b[0]>a[1]+.20:return 180


def recover(mesh,v,spec,concept):
    """Choose the side before pitching. Do not guess a quarter turn."""
    if 'yaw' in spec or 'landmarks' in spec or not np.isfinite(v).all():return
    depth,span,height=np.ptp(v,axis=0)
    if span<=0 or height<=0 or .16*span<depth<1.12*span:return
    sideways=depth>=1.12*span
    turn=np.eye(3)
    if sideways:
        if concept is None or depth<4.*span or len(v)<1200:return
        # In an edge-on reconstruction the old yaw estimate may see
        # antennae instead of the tips. Use the long horizontal axis.
        axis=np.linalg.eigh(np.cov(v[:,:2].T))[1][:,-1]
        c,s=axis[1],axis[0]
        turn=np.array([[c,-s,0.],[s,c,0.],[0.,0.,1.]])
        v=v@turn.T
    result=upright(v,spec)
    if result is None:return
    choice=bearing(mesh,v,concept) if concept is not None else None
    if sideways and choice is None:return
    if choice==180:
        reverse=np.diag([-1.,-1.,1.])
        turn=reverse@turn
        result=upright(v@reverse,spec)
        if result is None:return
    pitch,record=result
    record['axis']='cross' if sideways else 'front'
    record['facing']='uncertain' if choice is None else 'matched'
    record['reversed']=bool(choice==180)
    return pitch@turn,record
