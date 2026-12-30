"""Pair feather tips with narrow shoulders above a broad, low breast.

An upright bird has a lower centre of mass than a human. A torso fit can
mistake its widest belly for the start of each wing and pull the underside
towards an elbow. Require visible separation from both feather tips and
an upper taper, keeping ordinary sleeves and other body shapes unchanged.
"""
import numpy as np


def curved_tip(a):
    """Only the arched wing fit has short, fingerless, folding tips."""
    if (a.kind!='biped' or not a.aux.get('torso',{}).get('wing_mount')
            or a.aux.get('handFans')):return False
    upper,lower,tip=(a.length(name+'R') for name in ('elbow','wrist','palm'))
    return 0.<tip<.18*(upper+lower) and 0.<lower<.75*upper


def stock_reachable(a,g,scale):
    """A compact stock can put the wrist inside the minimum reach sphere."""
    if g!=1 or not curved_tip(a):return True
    minimum=abs(a.length('elbowR')-a.length('wristR'))
    return minimum<17.*scale


def feather_grip(a,side):
    """Keep the distal fan with its grip after adding the forearm links.

    A feather can extend well past the wrist, yet inherit nearly half
    of its motion from the rolling forearm. Taper that transfer on the
    original wrist/palm influences. Never retarget the arm or the torso.
    """
    if not curved_tip(a):return 0
    e,w,p=(a.index[part+side] for part in ('elbow','wrist','palm'))
    span=a.rel[w]
    if a.parent[w]!=e or span@span<7.5**2:return 0
    m=a.surface()
    joints,weights=m['joints'],m['weights']
    along=((m['v']-a.p[e])@span)/(span@span)
    distal=(joints==w)|(joints==p)
    share=np.sum(distal*weights,axis=1)
    def ease(x):
        t=np.clip(x,0.,1.)
        return t*t*(3.-2.*t)
    taper=.57*ease((along-.94)/.33)*ease((share-.21)/.39)
    ids=np.flatnonzero(taper>0.)
    if not len(ids):return 0
    v=weights[ids]
    hold=distal[ids]*v/share[ids,None]
    v=v+(hold-v)*taper[ids,None]
    order=np.argsort(-v,axis=1)
    weights[ids]=np.take_along_axis(v,order,axis=1)
    joints[ids]=np.take_along_axis(joints[ids],order,axis=1)
    a.__dict__.pop('_skin_grips',None)
    return len(ids)


def outline(spec,v,h,hip,shape):
    if (spec.get('rig')!='biped' or spec.get('landmarks') or not shape or
            'case' in shape or 'hinges' in shape or h<=0):return
    from brief import short_wings
    if not short_wings(spec.get('original','')):return
    x,y,z=np.asarray(v,float).T/h
    side=shape['width']/h
    lower=shape['pit']/h
    depth=shape['depth']/h
    if not (.24<hip<.375 and .2<side<.29 and .35<depth<.69 and hip+.074<lower<.55):return
    hand=[]
    crowns=[]
    for direction in (-1.,1.):
        lateral=y*direction
        reach=np.quantile(lateral,.998)
        if not side+.095<reach<.5:return
        tips=z[lateral>.93*reach]
        if len(tips)<72 or not .326<np.median(tips)<.495:return
        hand.append(reach)
        gaps=0
        for level in np.linspace(hip+.036,lower+.018,9):
            ring=np.sort(lateral[(abs(z-level)<.01)&(lateral>0)])
            if len(ring)<34:continue
            # A notch *inside* a finger does not count as an armpit.
            adjacent=(abs(ring[:-1]-side)<.045)&(ring[1:]>side+.014)&(ring[1:]<reach-.026)
            if (adjacent&(np.diff(ring)>.026)).any():gaps+=1
        if gaps<3:return
        upper=z[(lateral>.66*side)&(lateral<side)&(z>lower+.064)]
        if len(upper)<64:return
        crowns.append(np.quantile(upper,.975))
    if np.ptp(hand)>.043 or np.ptp(crowns)>.048:return
    cap=float(np.mean(crowns))
    if not .635<cap<.761 or cap-lower<.197:return
    head=(z>cap+.025)&(z<cap+.097)
    if head.sum()<120 or np.quantile(abs(y[head]),.961)>.69*side:return
    shoulder=cap-.065
    socket=side*.72
    if shoulder<shape['shoulder']/h+.03 or shoulder<lower+.138:return
    shape.update(shoulder=float(shoulder*h),socket=float(socket*h),
                 seam=float(.79*side*h),collar=float((cap+.042)*h),
                 cap=float(cap*h),pit=float((cap-.214)*h),breast=shape['pit'])


def raised(spec,v,h,hip):
    """Two upward-curving wing fans have a notch *above* each shoulder."""
    if spec.get('rig')!='biped' or spec.get('landmarks') or not .255<hip<.357 or h<=0:return
    from brief import short_wings
    if not short_wings(spec.get('original','')):return
    x,y,z=np.asarray(v,float).T/h
    body=(z>.2)&(z<.4)
    if body.sum()<180:return
    depth=np.ptp(np.quantile(x[body],[.025,.975]))
    if not .344<depth<.758:return
    wings=[]
    for sign in (-1.,1.):
        lateral=y*sign
        reach=np.quantile(lateral,.998)
        radius=np.quantile(lateral[body],.975)
        if not (.232<radius<.342 and radius+.054<reach<.493):return
        tip=z[lateral>.9*reach]
        if len(tip)<83 or not .498<np.median(tip)<.68:return
        notch=[]
        for t in np.arange(.494,.728,.006):
            ring=np.sort(lateral[(abs(z-t)<.009)&(lateral>.03)])
            if len(ring)<38:continue
            gap=(np.diff(ring)>.02)&(ring[:-1]>.13)&(ring[:-1]<.251)&(ring[1:]<reach-.027)
            if np.any(gap):
                j=int(np.argmax(gap))
                notch.append([t,ring[j],ring[j+1]])
        if len(notch)<6:return
        shoulder,base,end=np.median(notch[:3],axis=0)
        if np.max(np.diff(np.array(notch)[:,0]))>.021 or base+.039>=radius:return
        if abs(shoulder-np.median(tip))>.054 or end>=base+.081:return
        wings.append([shoulder,base,radius,reach,np.quantile(tip,.98)])
    if np.max(np.ptp(wings,axis=0))>.033:return
    level,base,width,reach,cap=np.mean(wings,axis=0)
    return mounts(x,y,z,h,hip,level,base,width,cap,depth)


def shelf(spec,v,h,hip):
    """Locate a pair of exposed wing roots by the change in chest thickness.

    In front view a short level wing can overlap the belly all the way
    out to its tip. Only trust the depth profile if *both* attached fans
    have a distinct shoulder, a narrowing tip and a narrower head above.
    """
    if spec.get('rig')!='biped' or spec.get('landmarks') or not .255<hip<.357 or h<=0:return
    from brief import short_wings
    if not short_wings(spec.get('original','')):return
    x,y,z=np.asarray(v,float).T/h
    body=(z>.2)&(z<.4)
    if body.sum()<180:return
    depth=np.ptp(np.quantile(x[body],[.025,.975]))
    if not .366<depth<.758:return
    wings=[]
    for sign in (-1.,1.):
        k=sign*y
        reach=np.quantile(k,.998)
        radius=np.quantile(k[body],.975)
        if not (.23<radius<.345 and radius+.05<reach<.46):return
        tips=z[k>.90*reach]
        if len(tips)<80:return
        lo,level,cap=np.quantile(tips,[.02,.50,.98])
        if not (.51<level<.655 and .046<cap-lo<.15 and lo>hip+.104):return
        apex=(z>level+.124)&(z<level+.245)
        if apex.sum()<110 or np.quantile(k[apex],.98)>.67*radius:return
        # Overlapping slices smooth over individual feather ridges. A
        # missing band is evidence of a cut or a detached accessory.
        centers=np.linspace(.115,reach-.035,29)
        cross=[]
        for r in centers:
            band=(abs(k-r)<.012)&(abs(z-level)<.086)
            if band.sum()<32:return
            cross.append(np.ptp(np.quantile(x[band],[.035,.965])))
        cross=np.asarray(cross)
        core=np.median(cross[:3])
        if not .32<core<.69:return
        light=np.flatnonzero(cross<.52*core)
        if not len(light):return
        shoulder=centers[light[0]]
        if not (.143<shoulder<radius-.038 and reach-shoulder>.105):return
        if np.max(cross[light[0]:])>.59*core or not .08<np.median(cross[-4:])/core<.34:return
        wings.append([level,shoulder,radius,reach,cap])
    if np.max(np.ptp(wings,axis=0))>.026:return
    level,base,width,reach,cap=np.mean(wings,axis=0)
    shape=mounts(x,y,z,h,hip,level,base,width,cap,depth)
    if shape:shape['wing_shelf']=True
    return shape


def feather(smooth,weights):
    """Fade a marginal joint before a fifth influence can replace it.

    Keep strong anchors. When no joint wins (e.g. five equal supports)
    preserve the incoming four rather than normalize a zero vector.
    """
    fifth=np.partition(smooth,-5,axis=1)[:,-5:-4]
    gap=np.clip((weights-fifth)/np.maximum(.012,.9*fifth),0.,1.)
    trial=weights*(gap*gap*(3.-2.*gap))
    return np.where((fifth>.004)&(trial.sum(1,keepdims=True)>.54),trial,weights)


def mounts(x,y,z,h,hip,level,base,width,cap,depth):
    shoulder=level-.046
    if shoulder-hip<.178:return
    seam=base+.023
    pit=shoulder-.088
    shelf=x[(abs(y)<.085)&(abs(z-shoulder)<.035)]
    if len(shelf)<48:return
    front=np.quantile(shelf,.958)
    if not .186<front<.335:return
    # Put the shoulder pivot inside the forward quarter of the breast.
    # Without this the fan curls into the body to reach a centered stock.
    mount=float(np.clip(front,.228,.269)*h)
    return dict(shoulder=float(shoulder*h),socket=float(base*.864*h),collar=float((cap+.064)*h),
                pit=float(pit*h),seam=float(seam*h),width=float(width*h),cap=float(cap*h),
                depth=float(depth*h),breast=float(pit*h),wing_mount=mount)


def underside(points):
    """Find the bottom of a round breast above two separate narrow shins."""
    x,y,z=points.T
    join=(np.abs(y)<.022)&(np.abs(x)<.112)&(z>.09)&(z<.215)
    if join.sum()<32:return
    floor=float(np.quantile(z[join],.016))
    if not .124<floor<.177:return
    band=(z>.076)&(z<floor-.022)
    if band.sum()<110 or np.any(np.abs(y[band])<.022):return
    # A bridging cuff, an extra foot or a long tail down here makes
    # the measured shelf unreliable. Check the whole cross section.
    if np.quantile(np.abs(x[band]),.99)>.08:return
    if np.min(np.abs(y[z<.058]),initial=0.5)<.01:return
    centers=[]
    for sign in (-1.,1.):
        leg=band&(sign*y>0.)
        foot=(z<.031)&(sign*y>0.)
        if min(leg.sum(),foot.sum())<49:return
        lo,mid,hi=np.quantile(sign*y[leg],[.025,.5,.975])
        if not (.032<lo<mid<.125 and .036<hi-lo<.10):return
        if not .118<np.ptp(np.quantile(x[foot],[.02,.98]))<.31:return
        if abs(float(np.median(sign*y[foot]))-mid)>.038:return
        centers.append([np.median(x[leg]),mid])
    if np.max(np.ptp(centers,axis=0))>.021:return
    base=(z>floor+.013)&(z<floor+.044)
    if base.sum()<300 or (base&(abs(y)<.022)).sum()<22:return
    if min(np.quantile(s*y[base],.965) for s in (1.,-1.))<.141:return
    return floor


def shins(names,points,w):
    floor=underside(points)
    if floor is None:return w
    _,y,z=points.T
    def smooth(t):
        u=np.clip(t,0.,1.)
        return u*u*(3.-2.*u)
    # The belly sits below the skeleton's knee. Fade up the visible
    # shin into the same pelvis and waist mixture as the breast above.
    body=smooth((z-.058)/(floor+.006-.058))*(1.-smooth((z-.25)/.07))
    # Leave the feather tips and their grip weights in place.
    body*=1.-smooth((abs(y)-.224)/.057)
    out=w*(1.-body[:,None])
    out[:,names.index('pelvis')]+=.81*body
    out[:,names.index('waist')]+=.19*body
    # The ankle drives the back of the foot when the toes plant.
    # Sharing the heel with the knee would push it through the floor.
    sole=1.-smooth((z-.02)/.038)
    for s,sign in (('R',1),('L',-1)):
        heel=names.index('ankle'+s)
        take=sole*(sign*y>0)
        for bone in ('knee','hip'):
            k=names.index(bone+s)
            move=take*out[:,k]
            out[:,k]-=move
            out[:,heel]+=move
    return out


def belly(rig,points,weights):
    """Keep the low central mass with the pelvis, including its rear plume."""
    shape=rig.aux['torso']
    if 'breast' not in shape:return weights
    h=rig.size[2]
    x,y,z=np.asarray(points).T/h
    def ease(t):
        u=np.clip(t,0.,1.)
        return u*u*(3.-2.*u)
    hip=rig.aux['hipZ']/h
    low=ease((z-hip+.171)/.113)
    rear=ease((-x-.111)/.071)*ease((z-.037)/.061)
    side=shape['width']/h
    pit=shape['breast']/h
    blend=np.maximum(low,rear)*ease((pit+.047-z)/.062)*ease((side+.03-abs(y))/.036)
    lift=ease((z-hip+.053)/.13)
    if 'wing_mount' in shape:
        # On this silhouette the leg is visible only below the low breast.
        # A human knee crease across the middle would fold the whole body.
        low=ease((z-.075)/.085)
        blend=np.maximum(low,rear)*ease((pit+.071-z)/.118)
        lift=.87*ease((z-hip+.123)/.239)
    body=np.zeros_like(weights)
    body[:,rig.names.index('pelvis')]=.81*(1.-lift)
    body[:,rig.names.index('waist')]=.19-.06*lift
    body[:,rig.names.index('chest')]=.87*lift
    out=(1.-blend[:,None])*weights+blend[:,None]*body
    if 'wing_mount' not in shape and .27<hip<.34:
        return shins(rig.names,np.c_[x,y,z],out)
    return out
