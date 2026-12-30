"""Recover a biped's shoulders and legs when a garment hides the hip seam."""
import re

import numpy as np

GARMENT=re.compile(r'\b(?:robes?|gowns?|skirts?|cassocks?|kimonos?|vestments?|kaftans?|'
                   r'(?:floor[ -]length|ankle[ -]length|long)\s+(?:\w+\s+){0,4}dress)\b',re.I)


def measure(spec,y,z,crotch,hand,socket):
    """Find an intact sleeve ridge above a broad, low, connected hem.

    All input coordinates here have already been divided by standing height.
    Ordinary trousers, open coats, exposed legs and a loose caption alone
    should continue to use the standard landmarks.
    """
    if not GARMENT.search(spec.get('original','')+' '+spec.get('prompt','')):return
    lateral=np.abs(y)
    outer=lateral.max()
    if not (.285<outer<.58 and crotch<.355 and .365<hand<.62):return
    skirt=(z>crotch-.042)&(z<crotch+.07)
    if (skirt.sum()<96 or (skirt&(lateral<.036)).sum()<32 or
            np.quantile(lateral[skirt],.94)<.115):return
    stations=np.linspace(.49,.83,11)*outer
    heights=[]
    for station in stations:
        band=abs(lateral-station)<.011
        if any((band&(sign*y>0)).sum()<8 for sign in (-1.,1.)):return
        heights.append(np.quantile(z[band],.92))
    ridge=np.polyfit(stations,heights,1)
    residual=np.max(np.abs(np.polyval(ridge,stations)-heights))
    shoulder=np.polyval(ridge,socket)-.048
    if (residual>.055 or not -1.9<ridge[0]<-.19 or
            not max(.625,hand+.093)<shoulder<.79):return
    return dict(shoulder=float(shoulder),hip=float(max(crotch+.048,shoulder*.627)),
                sleeve_error=float(residual))


def long_sleeves(spec,y,z,crotch,hand,socket,outline,height):
    """Distinguish the ends of bell sleeves from the sides of a broad chest.

    A continuous opening between the sleeve and its fringe can look like
    an arm opening. It puts both pivots out near the cuffs. Require a full
    hem, two matching sleeve ridges and a much lower, wider proposed joint
    before preferring the garment fit. All measurements are scale-free.
    """
    if not outline or not height>0:return
    broad=outline['socket']/height
    if not (broad>.19 and broad>1.6*socket and broad>.56*np.max(np.abs(y))):return
    cloth=measure(spec,y,z,crotch,hand,socket)
    if not cloth or cloth['shoulder']-outline['shoulder']/height<.035:return
    # Ridges that climb at different slopes can be a bag or loose hair
    # rather than sleeves. Require independent support on both sides.
    lateral=np.abs(y)
    stations=np.linspace(.49,.83,11)*lateral.max()
    for sign in (-1.,1.):
        heights=[np.quantile(z[abs(sign*y-s)<.011],.92) for s in stations]
        ridge=np.polyfit(stations,heights,1)
        if not -1.9<ridge[0]<-.19:return
        if np.max(np.abs(heights-np.polyval(ridge,stations)))>.055:return
        if abs(np.polyval(ridge,socket)-.048-cloth['shoulder'])>.043:return
    return cloth


def weights(rig,pos,w):
    """Spread opposing leg pulls across the whole hem and protect the collar."""
    _,y,z=pos.T/rig.size[2]
    hip=rig.aux['drape']['hip']
    shoulder=rig.aux['drape']['shoulder']

    def ease(t):
        t=np.clip(t,0.,1.)
        return t*t*(3.-2.*t)

    # A robe has a continuous front and back. Assign the left and right
    # legs by lateral position, preserving independent boots below the hem.
    layer=np.zeros_like(w)
    right=ease((y+.136)/.272)
    knee=1.-ease((z-hip*.545+.064)/.174)
    pelvis=ease((z-hip+.117)/.178)
    waist=ease((z-hip-.015)/.153)
    for side,share in [('R',right),('L',1.-right)]:
        layer[:,rig.names.index('knee'+side)]=share*knee
        layer[:,rig.names.index('hip'+side)]=share*(1.-knee)*(1.-pelvis)
    layer[:,rig.names.index('pelvis')]=(1.-knee)*pelvis*(1.-waist)
    layer[:,rig.names.index('waist')]=(1.-knee)*pelvis*waist
    hem=ease((z-.075)/.097)*ease((hip+.121-z)/.083)
    center=1.-ease((z-.365)/.084)*ease((np.abs(y)-.14)/.075)
    w=w+(layer-w)*(hem*center)[:,None]

    # Limit the amount of hair, beard and collar pulled by a moving arm.
    # The outside of each sleeve retains its original arm weights.
    neck=ease((z-shoulder+.04)/.116)
    yoke=np.zeros_like(w)
    yoke[:,rig.names.index('head')]=neck
    yoke[:,rig.names.index('chest')]=.68*(1.-neck)
    yoke[:,rig.names.index('neck')]=.32*(1.-neck)
    band=ease((z-shoulder+.092)/.147)*ease((.217-np.abs(y))/.111)
    return w+(yoke-w)*band[:,None]


def crease(a):
    """Find a conservative fold through the back of an uninterrupted hem.

    Two layers of cloth meet at a bent knee. A broad horizontal weight
    gradient can squeeze the rear seam into one line. Slant part of the
    seam toward the foot behind each knee. Keep the same leg shares,
    attached boots, waistband, torso, material and all existing actions.
    """
    if a.kind!='biped' or 'drape' not in a.aux:return
    h=a.h
    hip=a.aux['drape']['hip']
    if h<=0 or not .392<hip<.51:return
    m=a.surface()
    x,_,z=m['v'].T/h
    bones=np.array([a.index[k+s] for s in 'RL' for k in ('hip','knee')])
    ids=np.flatnonzero((z>.148)&(z<.362)&(x<.065))
    if len(ids)<200:return
    j=m['joints'][ids]
    w=m['weights'][ids]
    valid=(np.isin(j,bones)|(w==0.)).all(1)
    ids=ids[valid]
    if len(ids)<200:return
    j,w=j[valid],w[valid]
    z,x=z[ids],x[ids]
    def ease(q):
        v=np.clip(q,0.,1.)
        return v*v*(3.-2.*v)
    reach=.68*ease((.06-x)/.09)*ease((z-.148)/.051)*ease((.362-z)/.064)
    mass=1.-ease(.5+(z-hip*.635-.84*x)/.076)
    layers=np.stack([(w*(j==i)).sum(1) for i in bones],axis=1)
    for l,r in [(0,1),(2,3)]:
        diff=(mass*(layers[:,l]+layers[:,r])-layers[:,r])*reach
        layers[:,l]-=diff
        layers[:,r]+=diff
    if layers.min()<-1.e-7 or not np.allclose(layers.sum(1),1.,atol=1.e-5):return
    order=np.argsort(-layers,axis=1)
    altered=dict(m,joints=m['joints'].copy(),weights=m['weights'].copy())
    altered['joints'][ids]=bones[order]
    altered['weights'][ids]=np.take_along_axis(np.maximum(layers,0.),order,axis=1)
    return altered,len(ids)


def improved(first,after):
    """An adjustment may clear one compressed fold only with no new warnings."""
    if (first['blockers'] or first['warnings']!=['crouch'] or after['blockers'] or after['warnings']
            or set(first['tracks'])!=set(after['tracks']) or first['samples']!=after['samples']
            or first['edges']!=after['edges']):return False
    if after['tracks']['crouch']['p01']<first['tracks']['crouch']['p01']+.034:return False
    for name,earlier in first['tracks'].items():
        now=after['tracks'][name]
        if not (now['p01']>=earlier['p01']-.06 and now['p99']<=earlier['p99']*1.03
                and now['worst']<=earlier['worst']+.025):return False
    return True


def install(a,clips,quantize):
    """Apply a fold only after testing it against the entire original library."""
    if len(clips)!=51:return
    change=crease(a)
    if change is None:return
    from copy import copy
    import inspect_motion
    first=inspect_motion.packet_review(a,clips,quantize)
    if first['blockers'] or first['warnings']!=['crouch']:return
    candidate=copy(a)
    candidate.m,rows=change
    after=inspect_motion.packet_review(candidate,clips,quantize)
    if not improved(first,after):return
    a.m=candidate.m
    return dict(final_vertices=len(a.m['v']),hem=rows,original=first,package=after)
