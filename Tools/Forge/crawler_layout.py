"""Prefer clear walking supports in the existing set of crawler drawings.

These are two-dimensional hints. Never add, remove or relabel a limb, or
override the actual contact test on the reconstructed surface.
"""
from pathlib import Path
import re
import cv2
import numpy as np

import crawler_brief


def runs(line,minimum):
    transition=np.diff(np.r_[0,line.astype('i'),0])
    return [(int(a),int(b)) for a,b in zip(np.flatnonzero(transition>0),np.flatnonzero(transition<0))
            if b-a>=minimum]


def raised(mask):
    # A nearly overhead illustration of a mantis usually has two supports
    # above a third, larger raptorial arm. The outer shin can be a thin
    # sliver despite obvious separation at its attachment to the thorax.
    h,w=mask.shape
    top=mask[:round(h*.63)]
    field=cv2.distanceTransform(np.pad(top,1),cv2.DIST_L2,5)[1:-1,1:-1]
    sides=[]
    for view,depth in ((top,field),(top[:,::-1],field[:,::-1])):
        start,stop=round(w*.21),round(w*.338)
        separate=0
        for col in range(start,stop):
            lines=runs(view[:,col],8)
            if len(lines)>=2 and lines[0][1]<.48*h:separate+=1
        # Median instead of the widest column. A single bright ankle or
        # spur at the tip cannot make a narrow distal segment load-bearing.
        width=2.*float(np.median(depth[:,round(.04*w):round(.14*w)].max(0)))/w
        sides.append(dict(open=round(separate/(stop-start),4),diameter=round(width,5)))
    state='uncertain'
    if all(v['open']>=.53 for v in sides):
        if all(v['diameter']>=.031 for v in sides):state='clear'
        elif all(0.<v['diameter']<.022 for v in sides):state='thin'
    return state,sides


def frontal(mask,pairs):
    # Count only an unambiguous lower fan with two broad appendages high
    # and clear of it. On oblique pictures or forward claws, counting the
    # tips in the same band as the feet would invent walking legs.
    h,w=mask.shape
    sides=[]
    for side in (mask,mask[:,::-1]):
        upper=side[:round(.28*h),:round(.26*w)]
        if upper.mean()<.10:return 'uncertain',[]
        counts=[]
        for row in side[round(.6*h):round(.95*h),:w//2]:
            tips=[(a,b) for a,b in runs(row,4) if b<.45*w]
            close=any(c-b<3 for (_,b),(c,_) in zip(tips,tips[1:]))
            counts.append(0 if close else len(tips))
        # Require several adjacent rows at a time. Claws and toes can
        # otherwise create transient extra tips around a sharp bend.
        span=max(4,round(.05*h))
        count=max((min(counts[k:k+span]) for k in range(len(counts)-span+1)),default=0)
        sides.append(dict(supports=count))
    values=[s['supports'] for s in sides]
    if min(values)>pairs:return 'surplus',sides
    if values==[pairs,pairs]:return 'clear',sides
    return 'uncertain',sides


def describe(spec,image):
    if (not crawler_brief.requested(spec) or image is None or image.ndim!=3 or
            image.shape[2]!=4 or image.dtype!=np.uint8):return {}
    alpha=(image[:,:,3]>143).astype('u1')
    x,y,w,h=cv2.boundingRect(alpha)
    if min(w,h)<96 or not .77<w/h<2.75:return {}
    if min(x,y,image.shape[1]-x-w,image.shape[0]-y-h)<2:return {}
    mask=cv2.resize(alpha[y:y+h,x:x+w],(400,round(h*400/w)),interpolation=cv2.INTER_NEAREST)
    if not .09<mask.mean()<.76:return {}
    symmetry=float((mask&mask[:,::-1]).sum()/mask.sum())
    if symmetry<(.86 if spec['pairs']==2 else .69):return {}
    if spec['pairs']==2:state,sides=raised(mask)
    else:state,sides=frontal(mask,spec['pairs'])
    return dict(state=state,symmetry=round(symmetry,4),sides=sides)


def rerank(spec,choices,ordered,folder=Path('Concepts')):
    """Run after visual selection, preserving every camera, seed and score."""
    if spec.get('rig')!='crawler' or not crawler_brief.requested(spec) or len(ordered)<2:
        return ordered
    records={}
    for i in ordered:
        if (type(i) is not int or i not in choices or i<=0):return ordered
        path=folder/(str(i)+'.png')
        if not path.is_file():return ordered
        records[i]=describe(spec,cv2.imread(str(path),cv2.IMREAD_UNCHANGED))
    for i,info in records.items():
        if info:choices[i]['supports']=info
    # Keep the ordering if the original winner is merely ambiguous, or
    # no alternative has positive evidence on both sides of the frame.
    if records[ordered[0]].get('state') not in ('thin','surplus'):return ordered
    winner=next((i for i in ordered if records[i].get('state')=='clear'),None)
    if winner is None:return ordered
    return [winner]+[i for i in ordered if i!=winner]


def shadow_candidate(spec):
    if not spec or spec.get("rig")!="crawler" or spec.get("reference"):return False
    text=spec.get('original') or ''
    if not (crawler_brief.requested(spec) and crawler_brief.shell_outfit(text)):return False
    return not re.search(r'\b(?:base|podium|plinth|platform|cloud|smoke|shadow|pedestal|standing on|wheelchair|'
                         r'white|ivory|grey|gray|silver|pearl|transparent|translucent|glass|clear|chrome|mirror)\b',text,re.I)


def suspended_shadow(m,spec):
    """Check for a neutral, planar sheet through the middle of raised legs.

    A projected shadow can survive cleanup as one UV island welded to every
    limb. Never cut through those legs. Give the next planned sculpt a turn.
    The normal floor cleanup remains responsible for bases at the feet.
    """
    if not shadow_candidate(spec):return
    v=m['v']
    span=np.ptp(v,axis=0)
    if np.min(span)<=0:return
    t=(v[m['f']]-v.min(0))/span[2]
    level=t[:,:,2].mean(1)
    normal=np.cross(t[:,1]-t[:,0],t[:,2]-t[:,0])
    flat=((level>.039)&(level<.335)&(np.ptp(t[:,:,2],axis=1)<.00095)&
          (normal[:,2]>.981*np.linalg.norm(normal,axis=1)))
    if np.count_nonzero(flat)<350:return
    # Area rather than tessellation. This also excludes narrow decorative
    # ledges, flat shoes and a handful of white shirt triangles.
    bins=np.rint(level*2200).astype(int)
    area=.5*normal[:,2]
    bands=np.bincount(bins[flat],weights=area[flat])
    peak=bands.argmax()
    row=flat&(bins==peak)
    if bands[peak]<.22 or np.count_nonzero(row)<350:return
    extent=np.ptp(t[row,:,:2].reshape(-1,2),axis=0)*span[2]/span[:2]
    if np.min(extent)<.30 or np.max(extent)<.51:return
    uv=m['uv'][m['f'][row]].mean(1)
    if not np.isfinite(uv).all() or uv.min()<0 or uv.max()>1:return
    tex=m['tex']
    x,y=np.rint(uv*(np.array(tex.shape[1::-1])-1)).astype(int).T
    rgb=tex[y,x,:3]
    neutral=(np.ptp(rgb,axis=1)<24)&(rgb.min(1)>114)
    ratio=float(area[row][neutral].sum()/bands[peak])
    if ratio<.94:return
    return dict(height=round(float(peak)/2200.,5),area_over_height2=round(float(bands[peak]),5),
                neutral=round(ratio,5),triangles=int(row.sum()))


def cut_shadow(im,mask,spec):
    """Open the visible gaps under a suited crawler on a white studio background."""
    if not shadow_candidate(spec):return mask
    x,y,w,h=cv2.boundingRect(mask)
    if min(w,h)<196 or w/h<1.16 or min(x,y,mask.shape[1]-w-x,mask.shape[0]-h-y)<4:return mask
    light=im.min(2)
    spread=np.ptp(im,axis=2)
    outer=np.concatenate([light[0],light[-1],light[:,0],light[:,-1]])
    if np.percentile(outer,1)<244:return mask
    kernel=np.ones((5,5),'u1')
    neutral=((spread<=11)&(light>=108)).astype('u1')
    labels=cv2.connectedComponents(cv2.erode(neutral,kernel),connectivity=8)[1]
    corner=labels[0,0]
    if not corner or not (labels[[0,-1]][:,[0,-1]]==corner).all():return mask
    # Flood from outside the plate after closing fine seams. Interior shirt
    # fronts, eye highlights and white emblems are protected by the suit.
    field=cv2.dilate((labels==corner).astype('u1'),kernel)
    shadow=(cv2.dilate(field,np.ones((3,3),'u1'))>0)&(spread<23)&(light>103)&(mask!=0)
    amount=np.count_nonzero(shadow)
    if not (.056<amount/mask.sum()<.375):return mask
    rows,cols=np.where(shadow)
    if np.mean(rows>y+.46*h)<.64 or min(np.mean(cols<x+.43*w),np.mean(cols>x+.57*w))<.18:return mask
    if np.median(light[shadow])<195 or np.ptp(np.percentile(light[shadow],[7,93]))<19:return mask
    if np.mean(spread[(mask!=0)&~shadow]>31)<.62:return mask
    clean=mask.copy()
    clean[shadow]=0
    n,labels,stats,_=cv2.connectedComponentsWithStats(clean,8)
    if n<2:return mask
    largest=int(stats[1:,4].argmax()+1)
    keep=labels==largest
    if np.sum((clean!=0)&~keep)>.003*clean.sum():return mask
    ox,oy,ow,oh=stats[largest,:4]
    if abs(ox-x)>.026*w or ow<.965*w or abs(oy-y)>.035*h or oh<.874*h:return mask
    return keep.astype('u1')
