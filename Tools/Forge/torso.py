"""Estimate the upper torso of broad characters from their detached sleeves.

Scale along the up axis before measuring. Work on both sides independently,
then require a plausible shared shape. A backpack or plume alone is insufficient
to change how the shoulders pivot.
"""
import re
import numpy as np

def outline(v,h,hip,shoulder):
    x,y,z=v.T/h
    def width(a):return np.ptp(np.quantile(a,[.027,.973]))
    central=(np.abs(y)<.12)&(z>hip+.04)&(z<shoulder-.02)
    if central.sum()<40 or width(x[central])<.224:return None
    # Follow the open space from the waist up the side. Reject isolated
    # notches on a belt, loose material outside a sleeve and gaps near the hands.
    seams=[]
    for s in [-1,1]:
        picked=[]
        for level in np.arange(hip+.006,shoulder-.044,.006):
            r=(np.abs(z-level)<.012)&(s*y>0)
            u=np.sort(s*y[r])
            if len(u)<26:continue
            gaps=np.diff(u)
            valid=(u[:-1]>.089)&(u[:-1]<.293)&(gaps>.022)&(u[1:]<u[-1]-.027)
            if not valid.any():continue
            k=int(np.argmax(gaps*valid))
            picked.append([level,u[k],u[k+1]])
        if len(picked)<7:return None
        seams.append(np.asarray(picked))
    side,armpit,tip=np.mean([np.r_[np.quantile(a[:,1],.64),np.median(a[-3:,0]),np.mean(a[-3:,1:].mean(1))] for a in seams],axis=0)
    if side<.149 or side>.286 or np.ptp([np.quantile(a[:,1],.64) for a in seams])>.05:return None
    # At the seam the shoulder cap and the chest are fused. Follow it to
    # its top, leaving clearance for the sleeve outside that contour.
    joins=np.clip(tip*.63+side*.37,side-.035,side+.02)
    limit=min(np.max(y),np.max(-y))
    if limit<side+.127:return None
    sy=min(limit*.64,joins+.058)
    sleeve=(np.abs(np.abs(y)-sy)<.025)&(z>armpit-.021)
    if np.sum(sleeve)<32:return None
    high=np.quantile(z[sleeve],.989)
    if high-armpit<.103:return None
    spot=np.clip(high-(high-armpit)*.38,shoulder-.097,shoulder+.051)
    # Locate the narrow section after the two shoulder caps end. Use
    # breadth and depth together to distinguish it from helmet decorations.
    radii=[]
    for level in np.arange(max(spot+.025,high-.045),min(.944,high+.102),.003):
        part=np.abs(z-level)<.0055
        if part.sum()>=13:radii.append([level,width(y[part]),width(x[part])])
    if len(radii)<6:return None
    levels=np.asarray(radii)
    below=levels[:,0]>high-.004
    fit=below&(levels[:,1]<min(side*.91,.232))&(levels[:,2]<side*1.19)
    neck=levels[np.where(fit)[0][0],0] if np.sum(fit)>=3 else max(spot+.066,high+.01)
    neck=np.clip(neck,spot+.041,.923)
    if neck<armpit+.08:return None
    return dict(shoulder=float(spot*h),socket=float(sy*h),collar=float(neck*h),
                pit=float(armpit*h),seam=float(joins*h),width=float(side*h),
                depth=float(width(x[central])*h),cap=float(high*h))

def cabinet(spec,v,h,shape):
    """Identify a face on a rigid appliance, with no narrowing at the neck."""
    name=r'\b(?:fridge|refrigerator|freezer|vending machine|arcade cabinet)\b'
    if ('hinges' in shape or not all(re.search(name,spec.get(key,''),re.I)
                                    for key in ('prompt','original'))):
        return
    x,y,z=v.T/h
    side=shape['width']/h
    if shape['depth']<.241*h:return
    top=(z>.909)&(z<.957)
    middle=(z>.42)&(z<.75)&(np.abs(y)<.90*side)
    if min(top.sum(),middle.sum())<55:return
    for sign in (-1,1):
        if abs(np.quantile(sign*y[top],.962)-side)>.028:return
    if np.ptp(np.quantile(x[top],[.035,.965]))<.76*shape['depth']/h:return
    front=np.quantile(x[middle],.975)
    # The broad plate extends above and below the eyes. The stock must
    # clear it along with the palms when the shoulder reaches forward.
    shape['case']=float(np.clip(front+.196,.345,.394)*h)
    # A raised decoration behind a sleeve is part of the cabinet. Require
    # a clear depth gap on BOTH sides before separating these two pieces.
    splits=[]
    for sign in (-1,1):
        region=(np.abs(sign*y-side-.063)<.031)&(np.abs(z-shape['shoulder']/h+.045)<.089)
        a=np.sort(x[region])
        if len(a)<98:return
        gap=np.diff(a)
        k=int(np.argmax(gap))
        if min(k,len(a)-k)<27 or gap[k]<.028 or a[k]>-.056:return
        splits.append([a[k],a[k+1]])
    lo,hi=np.max(np.array(splits)[:,0]),np.min(np.array(splits)[:,1])
    if hi-lo>.023:shape['back_gap']=[float(lo*h),float(hi*h)]

def coat(rig,points,w,neighbors):
    # Smoothly separate the sleeve, shell and head. Shape the join through
    # the original topology so opposite sides of the armpit never share weights.
    d=rig.aux['torso']
    x,y,z=points.T
    h=rig.size[2]
    def ease(t):
        u=np.clip(t,0.,1.)
        return u*u*(3.-2.*u)
    def matrix(data):
        a=np.zeros_like(w)
        for n,q in data.items():a[:,rig.names.index(n)]=q
        return a
    def mix(a,b,q):return a+(b-a)*q[:,None]
    high=d['shoulder']
    side=d['width']
    hip=rig.aux['hipZ']
    pivot=d['seam']
    under=d['pit']
    breadth=np.abs(y)
    controlled=ease((z-hip+.065*h)/(.124*h))
    # The lateral crease is slightly closer to centre at the shoulder.
    edge=np.interp(z,[hip,under,high,d['cap']],[side+.07*h,pivot,pivot-.013*h,pivot-.024*h])
    # A feather fan folds over the entire side of a round breast.
    ribbon=(.17 if 'wing_mount' in d else .051)*h
    sleeve=ease((breadth-edge)/ribbon+.5)
    if 'case' in d:
        sleeve=ease((breadth-side-.007*h)/(.077*h))
        if 'back_gap' in d:
            left,right=d['back_gap']
            fixed=(1.-ease((x-left)/(right-left)))*(1.-ease((breadth-side-.095*h)/(.06*h)))
            sleeve*=(1.-fixed)
    if 'hinges' in d:
        import armour
        hard=armour.separate(points,d['hinges'])
        gate=ease((z-under+.043*h)/(.069*h))
        sleeve+=gate*(hard-sleeve)
    arm=(1.-controlled)*ease((breadth-side-.021*h)/(.055*h))+controlled*sleeve
    fore=ease((z-hip+.066*h)/(.139*h))
    shell=matrix({'pelvis':.69*(1.-fore),'waist':.31-.18*fore,'chest':.87*fore})
    # Follow the raised face. Keep the broad top plate flat as it looks around.
    cap=ease((z-d['collar']+.021*h)/(.038*h))
    if 'case' in d:
        # No articulated neck. Spread its turn below the eyes instead
        # of stretching a very narrow strip across the door.
        cap=ease((z-d['collar']+.193*h)/(.186*h))
    head=matrix({'head':1.})
    core=mix(shell,head,cap)
    middle=mix(w,core,controlled)
    for name,s in [('R',1.),('L',-1.)]:
        elbow=rig.p['elbow'+name]
        base=rig.p['shoulder'+name]
        axis=elbow-base
        # Project down each sleeve. Blend toward the elbow only near
        # the hinge so the outer edge of the armband keeps its volume.
        t=(points-base)@axis/(axis@axis)
        hinge=ease((t-.68)/.64)
        hand=matrix({'shoulder'+name:1.-hinge,'elbow'+name:hinge})
        upper=1.-ease((t-1.15)/.39)
        sleeve=mix(w,hand,upper)
        middle=mix(middle,sleeve,(s*y>0)*arm)
    # Keep a soft seam where both bones move, even on machined surfaces.
    for _ in range(5):
        middle=.40*middle+.60*(neighbors@middle)
    return middle

def silhouette(v,f,count=84000):
    """Sample in proportion to triangle area, independent of UV islands.

    The face of a stylized character can have thousands of times more
    vertices per centimetre than the sleeves. A count of the original
    vertices would treat both eyes as hands and the hairline as shoulders.
    A fixed sequence also keeps a replay of a production deterministic.
    """
    tri=v[f]
    area=np.linalg.norm(np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]),axis=1)
    total=np.cumsum(area.astype('d'))
    if len(total)==0 or not np.isfinite(total[-1]) or total[-1]<=0.:
        raise ValueError('Empty body surface')
    rng=np.random.default_rng(412)
    ids=np.searchsorted(total,(np.arange(count)+.5)*(total[-1]/count))
    t,q=rng.random((2,count,1))
    t=np.sqrt(t)
    a,b,c=tri[ids].transpose(1,0,2)
    return (1.-t)*a+t*(q*b+(1.-q)*c)


def stalk_legs(cloud,h):
    """Find two short, separate legs that join a thick central stem."""
    _,y,z=cloud.T/h
    open_rows=[]
    joined=0
    for level in np.arange(.035,.225,.005):
        row=y[(np.abs(z-level)<.004)&(np.abs(y)<.175)]
        if len(row)<40:return
        inner,outer=np.quantile(np.abs(row),[.02,.98])
        if inner<.011:
            joined+=1
            if joined==3:break
        elif joined or min((row<0).sum(),(row>0).sum())<.27*len(row):
            return
        else:
            open_rows.append((level,outer-inner))
    if joined!=3 or len(open_rows)<9:return
    end=open_rows[-1][0]
    width=np.median([r[1] for r in open_rows[-6:]])
    if not (.075<end<.18 and .052<width<.138):return
    # Retain a knee near the leg opening, then rotate the hidden upper
    # leg about a point inside the stalk instead of the middle of the belly.
    hip=np.clip(end+width,.185,.265)
    return dict(opening=float(end*h),hip=float(hip*h))


def oversized(v,f,h,hip,estimate,spec=None):
    """Require two open sleeve gaps plus a large cap in both views."""
    if hip>.541:return None
    cloud=silhouette(v,f)
    result=collar(cloud,h,hip,estimate,wide=True)
    if result is None and spec and spec.get('rig')=='biped' and not spec.get('landmarks'):
        text=spec.get('original') or ''
        if (re.search(r'\b(?:mushroom|toadstool|fungus)\b',text,re.I)
                and not re.search(r'\b(?:hat|helmet|costume|hood)\b',text,re.I)):
            stalk=stalk_legs(cloud,h)
            if stalk:
                result=collar(cloud,h,hip,estimate,wide=True,stalk=True)
                # A round belly can hide the seam from the vertex-based
                # hip estimate. Retry the sleeve search from the measured
                # hip instead of starting above the armpits.
                hip=stalk['hip']/h
                if not result:result=collar(cloud,h,hip,estimate,wide=True,stalk=True)
                if result:result['stalk']=stalk
    if result is None:return None
    base=result["base"]/h
    # A large cuff can mimic one detached sleeve. Require two extremities
    # beyond the ribcage below the inferred clavicle and a clear neck.
    x,y,z=cloud.T/h
    level=result["shoulder"]/h
    reach=np.abs(y[(z<level-.025)&(z>hip-.12)])
    if len(reach)<60 or np.quantile(reach,.99)<.178:return None
    if base>.76 or estimate<level-.03:return None
    result['area_fit']=True
    return result


def collar(v,h,hip,estimate,wide=False,stalk=False):
    """Detect a narrow neck below a large head on a slender biped.

    The outline across the wrists is usually also where we look for a
    sleeve. A wide jaw or ears can occupy that same lateral range.
    Accept the extra constraint only when both views narrow at the neck,
    then widen again into a much larger skull.
    """
    x,y,z=v.T/h
    lateral=np.abs(y)
    lines=[]
    for a in np.arange(max(.43,hip+.114),min(.799,estimate+.082),.003):
        sl=np.abs(z-a)<.005
        if np.sum(sl)<25:continue
        width=np.ptp(np.quantile(y[sl],[.008,.992]))
        depth=np.ptp(np.quantile(x[sl],[.015,.985]))
        lines.append((a,width,depth))
    if not lines:return None
    stop,w,d=min(lines,key=lambda row:row[1]+row[2])
    if stalk:
        if not wide or min(w,d)<.135 or max(w,d)>.225:return None
    elif w>(.212 if wide else .15) or d>.137 or w<.018 or d<.02:return None
    cap=(z>stop+.05)&(z<min(stop+.181,.97))
    if np.sum(cap)<250:return None
    breadth=np.ptp(np.quantile(y[cap],[.014,.986]))
    depth=np.ptp(np.quantile(x[cap],[.02,.98]))
    if breadth<max(1.65*w,.19) or depth<max(d*1.59,.157):return None
    if wide and min(breadth,depth)<.228:return None
    if stalk and (min(breadth,depth)<max(.36,2.*max(w,d),.79*max(breadth,depth))
                  or stop>.66):return None
    # Locate the armpits where each open gap between sleeve and ribs
    # terminates. Ignore the gap beneath a wide glove.
    shoulders=[]
    for sign in (-1.,1.):
        u=y*sign
        peak=np.quantile(u[z<stop],.999)
        if peak<.18:return None
        seam=[]
        for level in np.arange(hip-.025,stop-.02,.006):
            q=np.sort(u[(u>.018)&(np.abs(z-level)<.009)])
            if len(q)<12:continue
            span=np.diff(q)
            valid=(q[:-1]>.029)&(span>.014)&(q[:-1]<.154)&(q[1:]<q[-1]-.018)
            if not np.any(valid):continue
            k=np.argmax(valid*span)
            seam.append([level,q[k],q[k+1]])
        if len(seam)<5:return None
        pit,edge,sleeve=np.median(seam[-3:],axis=0)
        socket=np.clip(.69*edge+.31*sleeve+.011,.043,.13)
        section=(np.abs(u-socket)<.014)&(z>pit-.024)&(z<stop-.008)
        if np.sum(section)<11:return None
        mount=np.clip(np.quantile(z[section],.59),pit+.018,stop-.024)
        shoulders.append((mount,socket,pit))
    if np.any(np.ptp(shoulders,axis=0)>[.059,.043,.05]):return None
    shoulder,socket,pit=np.mean(shoulders,axis=0)
    if shoulder<hip+.094 or shoulder<.412 or stop-shoulder>(.16 if stalk else .125):return None
    if estimate<shoulder+.025 and estimate+.068<stop+.035:return None
    return dict(shoulder=float(shoulder*h),socket=float(socket*h),pit=float(pit*h),
                base=float(stop*h),diameter=float(breadth*h),depth=float(depth*h))

def cap_weights(rig,v,w,neighbors):
    # Preserve face, eyes, ears and cheeks as one volume through both
    # two-handed aiming and the more extreme crouching poses.
    start=rig.aux['collar']['base']
    z=v[:,2]
    height=rig.size[2]
    slope=np.clip((z-start+.021*height)/(.036*height),0,1)
    gain=slope*slope*(3-2*slope)
    skull=rig.names.index('head')
    w*=1.-gain[:,None]
    w[:,skull]+=gain
    for _ in range(3):
        w=.36*w+.64*(neighbors@w)
    return w
