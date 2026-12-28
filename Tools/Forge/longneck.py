"""Measure a tall, narrow neck and a skull with lateral ears.

A horned quadruped can have two peaks on its crown and two ears lower
down. Driving the former as the ears flexes the eyes on every step.
All dimensions below are fractions of the standing height.
"""
import re
import numpy as np


def measure(spec,v,h,front,neck_z):
    text=spec.get('original',spec.get('prompt',''))
    if (spec.get('rig')!='quadruped' or spec.get('landmarks') or
            not re.search(r'\b(?:giraffes?|okapis?|llamas?|alpacas?|long[ -]neck(?:ed)?)\b',text,re.I)):
        return
    x,y,z=np.asarray(v,float).T/h
    if not .39<neck_z/h<.72 or np.ptp(x)>1.16:return
    # Establish a collar and two thin cross-sections below the skull.
    slices=[]
    for height in (neck_z/h,.72,.78):
        band=(abs(z-height)<.021)&(x>front/h-.194)
        if np.sum(band)<85:return
        lo,hi=np.quantile(x[band],[.04,.96])
        width=np.quantile(np.abs(y[band]),.96)
        if height>=.72 and (hi-lo>.248 or width>.094 or width<.017):return
        slices.append(((lo+hi)*.5,hi,width))
    cutoff=max(k[1] for k in slices[-2:])+.068
    muzzle=(x>cutoff)&(z>.76)&(z<.905)&(np.abs(y)<.068)
    if np.count_nonzero(muzzle)<118:return
    chin=np.quantile(z[muzzle],.027)
    if not .794<chin<.875:return
    leading=muzzle&(x>np.quantile(x[muzzle],.94))
    tip=np.array([np.median(x[leading]),0.,np.median(z[leading])])
    # Require two independently supported outer tips. Horns along the
    # centreline must stay attached to the head.
    crown=(z>chin+.044)&(x>front/h-.126)&(x<tip[0]-.04)
    if np.sum(crown)<176:return
    ears={}
    roots=[]
    span=[]
    for sign,side in ((1,'R'),(-1,'L')):
        lateral=sign*y
        edge=crown&(lateral>.064)
        if np.sum(edge)<40:return
        wide=np.quantile(lateral[edge],.958)
        if not .079<wide<.195:return
        ends=edge&(lateral>wide*.882)
        start=crown&(lateral>wide*.5)&(lateral<wide*.735)
        if min(np.sum(start),np.sum(ends))<16:return
        apex=np.array([np.median(x[ends]),np.median(y[ends]),np.median(z[ends])])
        pivot=np.array([np.median(x[start]),sign*wide*.504,np.median(z[start])])
        if np.linalg.norm(apex-pivot)<.024 or apex[2]<pivot[2]-.032:return
        roots.append(pivot)
        ears['ear'+side]=dict(base=(pivot*h).tolist(),tip=(apex*h).tolist())
        span.append(wide)
    if max(span)>1.32*min(span) or np.linalg.norm((roots[1]-roots[0])[[0,2]])>.048:return
    center=np.mean(roots,axis=0)
    root=np.array([slices[0][0],0.,neck_z/h])
    head=np.array([center[0],0.,chin+.04])
    if not (.08<tip[0]-head[0]<.255 and .145<head[2]-root[2]<.425
            and np.linalg.norm((root-head)[:2])<.19):return
    return dict(neck=(root*h).tolist(),head=(head*h).tolist(),nose=((tip-head)*h).tolist(),
                ear_half=float(np.mean(span)*h),chin=float(chin*h),**ears)


def blend(layout,v,names,h,weights):
    """Preserve the fused coat, replace only weights in the narrow neck and skull."""
    def ease(t):
        u=np.clip(t,0.,1.)
        return u*u*(3.-2.*u)
    x,y,z=np.asarray(v).T/h
    root=np.asarray(layout['neck'])/h
    skull=np.asarray(layout['head'])/h
    lower=layout['chin']/h
    collar=ease((z-root[2]+.057)/.121)
    collar*=ease((x-min(root[0],skull[0])+.224)/.102)
    jaw=ease((x-skull[0]+.01)/.081)*ease((z-lower+.066)/.053)
    upper=np.maximum(jaw,ease((z-lower+.057)/.11))
    ear=np.zeros_like(upper)
    fields=np.zeros_like(weights)
    for sign,side in ((1,'R'),(-1,'L')):
        name='ear'+side
        base=np.asarray(layout[name]['base'])/h
        amount=ease((sign*y/(layout['ear_half']/h)-.496)/.29)
        amount*=ease((z-base[2]+.02)/.03)*ease((base[0]+.065-x)/.052)
        ear+=amount
        fields[:,names.index(name)]=upper*amount
    fields[:,names.index('neck')]=1.-upper
    fields[:,names.index('head')]=upper*(1.-ear)
    return weights*(1.-collar[:,None])+fields*collar[:,None]
