"""Last pre-film fallback for a continuous ankle-length garment with sleeves.

The bottom of a robe is a bridge between both legs. Assigning all of each
half to its nearest bone tears that bridge in a stride. Give it a continuous
lateral blend, narrowing at exposed shoes and the belt. Each longitudinal
blend finishes before the next starts, so two limbs with two neighbouring
bones each fit in the four slots supported by the packed player.
"""
import numpy as np

import drape


def eligible(a):
    if a.kind!='biped' or a.h<=0 or any(k in a.aux for k in (
            'torso','centaur','low_tail','collar','wing_mount','stalk')):
        return False
    spec=a.meta.get('spec',{})
    if not any(drape.GARMENT.search(spec.get(k,'') or '') for k in ('original','prompt')):
        return False
    hip,shoulder,head=[a.aux[k]/a.h for k in ('hipZ','shoulderZ','headZ')]
    if not (.28<hip<.49 and max(.58,hip+.18)<shoulder<.80 and shoulder+.018<head<.88):
        return False
    v=a.surface()['v'].astype(float)/a.h
    x,y,z=v.T
    side=np.abs(y)
    if not (.285<side.max()<.58 and np.ptp(x)<.46):return False

    # Check the mesh itself. An open coat, trousers, empty space between
    # two legs, or a decorative waistband alone must not count as a robe.
    for h in (.13,.19,.24,.29):
        band=side[abs(z-h)<.022]
        if (len(band)<96 or np.sum(band<.04)<20 or
                not .083<np.quantile(band,.93)<.208):return False
    feet=v[z<.032]
    if len(feet)<32 or np.mean(np.abs(feet[:,1])<.011)>.05:return False
    for s,sign in [('R',1.),('L',-1.)]:
        # Long extended arms only. A tucked hand could be attached to the
        # torso, so require independent samples by each palm and each toe.
        sh,el,wr,pa=[sign*a.at(k+s)[1]/a.h for k in ('shoulder','elbow','wrist','palm')]
        if not (.08<sh<.16 and el>sh+.053 and wr>el+.06 and
                pa>max(wr+.009,.25) and .46<a.at('palm'+s)[2]/a.h<shoulder):return False
        for points,joint in ((feet,'toe'),(v,'palm')):
            tip=a.at(joint+s)/a.h
            if tip[1]*sign<.026:return False
            near=points[np.linalg.norm(points-tip,axis=1)<.039]
            if len(near)<12 or len(np.unique(near.round(4),axis=0))<12:return False
    return True


def smooth(x,lo,hi):
    t=np.clip((x-lo)/np.maximum(.00001,hi-lo),0,1)
    return t*t*(3.-2.*t)


def weights(a):
    m=a.surface()
    x,y,z=m['v'].astype(float).T/a.h
    hip=a.aux['hipZ']/a.h
    shoulder=a.aux['shoulderZ']/a.h
    head=a.aux['headZ']/a.h
    # Two leg chains, with the ankle-to-toe transition below the hem.
    legs=np.zeros((len(y),len(a.names)))
    spread=.038+.101*smooth(z,.03,.157)-.072*smooth(z,.16,.315)
    share=smooth(y,-spread,spread)
    pelvis=smooth(z,hip*.756,hip+.26*(shoulder-hip))
    knee=smooth(z,max(.112,hip*.545-.076),hip*.756)
    foot=smooth(z,.044,.112)
    for s,ss in [('R',share),('L',1.-share)]:
        ankle=a.at('ankle'+s)/a.h
        toe=a.at('toe'+s)/a.h
        forward=(toe-ankle)
        along=((x-ankle[0])*forward[0]+(y-ankle[1])*forward[1]+(z-ankle[2])*forward[2])/(forward@forward)
        tip=smooth(along,.25,1.14)*(1.-smooth(z,.016,.044))
        amt=ss*(1.-pelvis)
        legs[:,a.index['hip'+s]]=knee*amt
        legs[:,a.index['knee'+s]]=(1.-knee)*foot*amt
        legs[:,a.index['ankle'+s]]=(1.-knee)*(1.-foot)*(1.-tip)*amt
        legs[:,a.index['toe'+s]]=(1.-knee)*(1.-foot)*tip*amt

    # Drive the body above the belt from the original spine.
    wa=smooth(z,hip+.26*(shoulder-hip),hip+.58*(shoulder-hip))
    chest=smooth(z,hip+.58*(shoulder-hip),shoulder-.007)
    neck=smooth(z,shoulder+.003,head+.005)
    crown=smooth(z,head+.005,head+.096)
    legs[:,a.index['pelvis']]=pelvis*(1.-wa)
    legs[:,a.index['waist']]=pelvis*wa*(1.-chest)
    legs[:,a.index['chest']]=pelvis*wa*chest*(1.-neck)
    legs[:,a.index['neck']]=pelvis*wa*chest*neck*(1.-crown)
    legs[:,a.index['head']]=pelvis*wa*chest*neck*crown

    # A low hanging sleeve can approach the thigh. Keep its attachment
    # above the skirt, and keep the hood with the neck and head. At this
    # height the skirt has narrowed to one leg at the edge of a sleeve.
    arm=np.zeros_like(legs)
    for s,sign in [('R',1.),('L',-1.)]:
        sy=sign*y
        sh,el,wr,pa=[a.at(k+s)/a.h for k in ('shoulder','elbow','wrist','palm')]
        sh,el,wr,pa=sign*np.array([sh[1],el[1],wr[1],pa[1]])
        join=smooth(sy,.070,.228)*smooth(z,.315,.475)*(1.-smooth(z,head-.011,head+.051))
        hand=smooth(sy,wr-.049,wr+.013)
        palm=smooth(sy,wr+.013,pa+.03)
        elbow=smooth(sy,el-.038,min(wr-.049,el+.049))
        sleeve=smooth(sy,sh-.053,min(el-.038,sh+.077))
        arm[:,a.index['clavicle'+s]]=join*(1.-sleeve)
        arm[:,a.index['shoulder'+s]]=join*sleeve*(1.-elbow)
        arm[:,a.index['elbow'+s]]=join*sleeve*elbow*(1.-hand)
        arm[:,a.index['wrist'+s]]=join*sleeve*elbow*hand*(1.-palm)
        arm[:,a.index['palm'+s]]=join*sleeve*elbow*hand*palm
    return legs*(1.-arm.sum(1)[:,None])+arm


def rebind(a):
    if not eligible(a):return False
    w=weights(a)
    if not np.isfinite(w).all() or np.min(w)<0:return False
    ids=np.argsort(-w,axis=1,kind='stable')[:,:4]
    values=np.take_along_axis(w,ids,axis=1)
    # A truncation can change which bone wins by one vertex at a time
    # and reintroduce a row of tears. Decline instead of dropping a fifth.
    mass=values.sum(axis=1)[:,None]
    if np.any(abs(mass-1.)>1.e-7):return False
    m=a.surface()
    m['weights'][:]=values/mass
    m['joints'][:]=np.where(values>0,ids,ids[:,:1])
    return True
