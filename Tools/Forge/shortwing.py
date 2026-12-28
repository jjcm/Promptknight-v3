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
    return (1.-blend[:,None])*weights+blend[:,None]*body
