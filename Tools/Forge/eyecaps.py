"""Reconcile two embossed dark lobes on a single eye stalk.

The mirrored input must show this defect on BOTH stalks. Preserve the
actual eye size, shell colour, atlas, vertex identities and bind weights.
Do not invent extra sockets on an obscured face.
"""
import re
import numpy as np

INTENT=re.compile(r'\b(?:four|many|4|multi|double|twin|multiple|several|extra|two pairs of|faceted|compound|split)[ -]*(?:(?:little|tiny|dark|blue|black|stalked)[ -]+)*(?:eye|pupil|lens)|\b(?:eyepatch|monocle|goggles|glasses|sunglasses|binoculars?|eyeless|cyclops)\b',re.I)


def ease(x):
    q=np.clip(x,0.,1.)
    return q*q*(3.-2.*q)


def measure(points,colour,tip,floor):
    # Keep just a compact terminal bead. Reject the edges of a large hat,
    # neighbouring armour, one very dark mark or unpaired highlights.
    span=np.abs(points-tip)
    near=(span[:,0]<.061)&(span[:,1]<.059)&(points[:,2]>floor)&(points[:,2]<tip[2]+.034)
    q=points[near]
    if len(q)<90:return
    extent=np.ptp(q,0)
    radius=.5*extent[1]
    if not .022<radius<.068 or not 1.34*radius<extent[0]<3.1*radius:return
    center=(q.min(0)+q.max(0))*.5
    center[2]=q[:,2].max()-radius
    forward,u,v=((q-center)/radius).T
    face=(forward>.47)&(abs(v)<.425)
    bands=[face&(u<-.245),face&(abs(u)<.158),face&(u>.245)]
    if min(np.count_nonzero(b)for b in bands)<6:return
    left,mid,right=[forward[b].max()for b in bands]
    split=min(left,right)-mid
    if not .068<split<.288 or abs(left-right)>.114:return
    tones=colour[near]
    if any(np.median(tones[b].max(1))>70 for b in bands):return
    shell=tones[(abs(v)>.42)&(tones.max(1)>68)]
    if len(shell)<12:return
    # Recover an iris from existing pigment, ignoring the darkest
    # occlusion and the baked glints.
    rim=np.percentile(shell,65,axis=0)
    if rim.max()<88 or min(left,right)<.79 or max(left,right)>1.4:return
    center[0]+=radius*((right+left)*.5-1.)
    return center,radius,rim


def locate(a):
    if a.kind!='crawler' or not a.aux.get('claws',{}).get('raised'):return []
    tips=a.aux['claws'].get('stalks')
    if tips is None or len(tips)!=2 or INTENT.search(a.spec.get('original')or a.spec['prompt']):return []
    m=a.surface()
    p=m['v']/a.h
    tex=m['tex']
    h,w=tex.shape[:2]
    col,row=np.clip(m['uv']*[w,h],0,[w-1,h-1]).astype(int).T
    caps=[]
    for tip in np.array(tips)/a.h:
        cap=measure(p,tex[row,col,:3],tip,tip[2]-.068)
        if cap is None:return []
        center,r,ink=cap
        caps.append((center*a.h,r*a.h,ink))
    (l,r1,c1),(r,r2,c2)=caps
    if np.linalg.norm(l*[1,-1,1]-r)>.036*a.h or abs(r1-r2)>.18*min(r1,r2):return []
    return [(at,rad,(c1+c2)*.5) for at,rad,tone in caps]


def round_caps(m,caps):
    if not caps:return
    # A welded chart boundary must see exactly the same displacement.
    p=m['v'].copy()
    for origin,r,_ in caps:
        rel=(p-origin)/r
        d=np.linalg.norm(rel,axis=1)
        mask=(d>.51)&(d<1.46)&(rel[:,0]>.04)
        w=ease((rel[mask,0]-.04)/.51)*ease((1.46-d[mask])/.23)*ease((d[mask]-.51)/.22)
        p[mask]+=rel[mask]*(w*r*np.clip(1.076/d[mask]-1.,-.19,.23))[:,None]
    m['v']=p


def pad(row,col,p,shape):
    # Preserve texel owners at cuts. Nearest and bilinear filtering can
    # sample both sides of a UV boundary, including its unused apron.
    used=np.zeros(shape,'u1')
    used[row,col]=1
    import cv2
    ptr=np.full(shape,-1,'i4')
    for _ in range(3):
        y,x=np.nonzero(cv2.dilate(used,np.ones((3,3),'u1'))>used)
        if not len(y):break
        i=np.array([0,1,-1,0,1,-1,1,-1])
        j=np.array([1,0,0,-1,1,-1,-1,1])
        yy=np.clip(y[:,None]+i,0,shape[0]-1)
        xx=np.clip(x[:,None]+j,0,shape[1]-1)
        k=used[yy,xx].argmax(1)
        ptr[row,col]=np.arange(len(row))
        ix=np.arange(len(y))
        src=ptr[yy[ix,k],xx[ix,k]]
        row=np.r_[row,y]
        col=np.r_[col,x]
        p=np.vstack([p,p[src]])
        used[y,x]=1
    return row,col,p


def shade(a,rgb,surface=None):
    caps=getattr(a,'_caps',None)
    if not caps:return rgb
    from orbitshade import coordinates
    # Both domes share one studio key light. Map it in object space so
    # the reflection stays continuous across a UV boundary.
    tone=rgb.copy()
    angle=np.radians(14.)
    axis=np.array([np.cos(angle),0,np.sin(angle)])
    base=np.column_stack(([0.,1.,0.],np.cross(axis,[0.,1.,0.]),axis))
    for origin,r,rim in caps:
        hit=coordinates(a.surface(),rgb,base,origin+.74*r*axis,3.15*r)
        if hit is None:continue
        row,col,p=pad(*hit,rgb.shape[:2])
        u,v,d=(3.15*p).T
        d+=.74
        dist=np.hypot(u,v)
        t=ease((d+.151)/.36)*ease((1.36-np.hypot(dist,d))/.21)
        iris=1.-ease((dist-.736)/.133)
        glint=np.exp(-((u+.246)**2+(v-.293)**2)/.032)+.37*np.exp(-((u-.247)**2+(v+.327)**2)/.006)
        edge=np.exp(-((dist-.676)/.119)**2)*np.clip(.27-.84*v,0.,.87)
        outer=np.clip(rim*1.16,0,235.)[None,:]
        pupil=np.array([8.,13.,26.])+edge[:,None]*outer*.62
        pigment=outer*(1.-iris[:,None])+pupil*iris[:,None]
        pigment+=glint[:,None]*np.array([248.,252.,255.])
        strength=t[:,None]
        tone[row,col]=np.clip(tone[row,col]*(1.-strength)+pigment*strength,0,255).astype('u1')
        if surface is not None:
            surface[row,col]=np.clip(surface[row,col]*(1.-strength)+np.array([128.,128.,92.,4.])*strength,0,255).astype('u1')
    return tone
