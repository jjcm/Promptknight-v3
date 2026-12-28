"""Fit a pair of canted lid margins to real sclera and lash edges.

These fits are for exposed human eyes on recovered faces. The general
creature contour still accepts round eyes, LEDs and lateral animal eyes.
"""
import numpy as np
import cv2
from scipy.optimize import minimize
from scipy import ndimage as ndi

def margins(params,u):
    # x points towards each temple. The inner corner has a small tear duct
    # and the strongest arc is usually above the center of the iris.
    x,y,width,height,tilt,sag,skew=params
    v=u*2.-1.
    arc=np.maximum(0.,1.-v*v)
    center=y-tilt*v+sag*v*v
    span=height*(1.+skew*v)
    top=center-span*.51*arc**.94
    lower=center+span*.49*arc**.77
    return np.stack((x+.5*width*v,top,lower),-1)

def image_band(box,side):
    mid=(box[:2]+box[2:])*.5
    w=box[2]-box[0]
    return mid,w,-1. if side==0 else 1.

def evaluate(image,box,side,*,pigment=False):
    mid,w,sign=image_band(box,side)
    xy=np.mgrid[-.55:.55:222j,-.74:.74:296j][::-1].transpose(1,2,0)
    colors=cv2.remap(image,np.ascontiguousarray(mid+xy*[sign*w,w],'f'),None,
                     cv2.INTER_LINEAR,borderMode=cv2.BORDER_REPLICATE).astype('d')
    luma=colors@[.32,.52,.16]
    if pigment:
        # For a pale lower lid the brightness rises toward the skin.
        # A warmer skin tone than the sclera still separates the two.
        r,g,b=np.moveaxis(colors,-1,0)
        saturation=(r-.28*g-.72*b)/np.maximum(70.,luma)
        shade=ndi.gaussian_filter(saturation,2.57)
        lo,hi=np.quantile(shade[62:-62,58:-59],[.035,.937])
        if hi-lo<.119:raise ValueError('No chromatic lower rim')
        return np.clip((hi-shade)/(hi-lo),-.39,1.27)
    # A pale sclera is less saturated than a highlighted cheek. Preserve
    # the pupil and liner's shared dark outer border at each corner.
    g=.51*luma+.49*colors.min(2)
    lo,hi=np.quantile(g[56:-55,45:-45],[.095,.94])
    if hi-lo<26:raise ValueError('Low eyelid contrast')
    key=ndi.gaussian_filter((g-lo)/(hi-lo),2.9)
    return np.clip(key,-.41,1.52)

def fit(image,pair,count):
    pair_fit=search(image,pair,count)
    if pair_fit is not None:return pair_fit
    return search(image,pair,count,pigment=True)

def search(image,pair,count,pigment=False):
    w=pair[:,2]-pair[:,0]
    h=pair[:,3]-pair[:,1]
    if w.max()/w.min()>1.24 or (h/w).mean()>.72:return
    try:keys=np.stack([evaluate(image,box,i) for i,box in enumerate(pair)])
    except ValueError:return
    colors=None
    if pigment:
        try:colors=np.stack([evaluate(image,box,i,pigment=True) for i,box in enumerate(pair)])
        except ValueError:return
    center=np.array([-.009,-.017,.761,np.clip(np.mean(h/w)*.527,.219,.343),.042,.016,.016])
    if pigment:
        center[1:4]=[-.028,.693,.202]
    sd=np.array([.049,.055,.102,.056,.046,.045,.23])
    coeff=np.array([1.,1.,1.29,1.43,1.3,.51,.6])
    lower=np.array([-.116,-.135,.571,.142,-.056,-.063,-.34])
    upper=np.array([.113,.106,.947,.413,.139,.116,.38])
    u=np.linspace(.045,.955,49)
    # Ignore the abrupt transition through the dark pupil. The strongest
    # evidence is between the pupil's edge and the corners of the eye.
    importance=.32+.68*np.sin((u-.5)*np.pi*2.)**2
    def edges(z):
        params=center+sd*z.reshape(2,-1)
        out=[]
        for side,(q,key) in enumerate(zip(params,keys)):
            xy=margins(q,u)
            x=xy[:,0]
            y=xy[:,1:]
            offsets=np.array([.031,.014,-.008,-.029,-.054])
            take=y[:,:,None]+offsets[None,None,:]*[[-1.],[1.]]
            ij=[(take/.55+1.)*110.5,
                np.broadcast_to((x[:,None,None]/.74+1.)*147.5,take.shape)]
            val=ndi.map_coordinates(key,ij,order=1,mode='nearest',prefilter=False)
            gain=(val[:,:,3]*.40+val[:,:,4]*.35+val[:,:,2]*.25-val[:,:,0]*.41-val[:,:,1]*.59)
            dark=val[:,:,1]
            score=importance[:,None]*(gain-.157*dark)
            if pigment:
                data=ndi.map_coordinates(colors[side],[plane[:,1] for plane in ij],
                                         order=1,mode='nearest',prefilter=False)
                warm=data[:,2]*.16+data[:,3]*.52+data[:,4]*.32-data[:,0]*.5-data[:,1]*.5
                score[:,1]=importance*(.53*gain[:,1]+.94*warm)
            out.append(score.sum(0)/importance.sum())
        return np.array(out)
    def cost(z):
        q=z.reshape(2,-1)
        penalty=.012*np.mean(np.sum(q*q,1))+.020*np.sum((coeff*(q[0]-q[1]))**2)
        return penalty-edges(z).mean()
    bounds=list(zip((lower-center)/sd,(upper-center)/sd))*2
    initial=np.zeros(14)
    result=minimize(cost,initial,bounds=bounds,method='L-BFGS-B',options=dict(maxiter=57,eps=.00025,ftol=1.e-10))
    scores=edges(result.x)
    if not np.isfinite(scores).all() or scores.mean()<.194 or scores.min()<.039:return
    curves=[]
    for side,(box,q) in enumerate(zip(pair,center+sd*result.x.reshape(2,-1))):
        mid,width,sign=image_band(box,side)
        # Extend the arc onto the margin by a fraction of the lid width
        # so the original sclera disappears when the upper lid closes.
        q[2]*=1.039
        q[3]*=1.086
        # Allow a small aperture below the lower lash on a tightly fitted eyelid.
        # Most of the extra room opens downward to avoid covering the brow.
        extra=np.clip(q[2]*.351-q[3],0.,.076)
        q[3]+=extra
        q[1]+=extra*.266
        H=.5*(1.-np.cos(np.linspace(0.,np.pi,count)))
        band=margins(q,H if side else 1.-H)
        band=mid[[0,1,1]]+width*band*[sign,1.,1.]
        curves.append(band)
    widths=[np.ptp(m[:,0]) for m in curves]
    if max(widths)>min(widths)*1.189:return
    return curves,scores

def cornea(xy,raw):
    """Fit one convex lens with contact constraints through the opening.

    The rim can have a sculpted lower lash that sticks forward. Copying
    that same crease onto the iris makes the pupil fold in half in profile.
    Constrain the glass to clear the measured skin at every visible point,
    then roll the small fixed hem back underneath.
    """
    x,y=xy.transpose(2,0,1)
    H,W=x.shape
    u,v=np.mgrid[0:1:complex(H),0:1:complex(W)]
    margin=np.minimum(.5-abs(x),np.minimum(v,1.-v)*.714)
    active=margin>.032
    mask=np.clip((margin-.005)/.121,0.,1.)
    mask=mask*mask*(3.-2.*mask)
    system=np.stack((np.ones_like(x),x,y,x*x,y*y),-1)
    A=system[active]
    obs=raw[active].astype('d')+.009
    # Work in eye-width units. Bound the slope in the shorter vertical
    # direction where one projecting lash could otherwise tilt the whole eye.
    theta=np.linalg.lstsq(A,obs,rcond=None)[0]
    theta[2:]=[.045,-.794,-.907]
    theta[1]=np.clip(theta[1],-.52,.52)
    theta[0]+=np.max(obs-A@theta)
    penalty=np.array([0,0,.21,.016,.008])
    def value(z):
        delta=A@z-obs
        return np.mean(delta**2)+np.sum(penalty*(z-theta)**2)
    def jac(z):
        return 2.*(A.T@(A@z-obs))/len(A)+2.*penalty*(z-theta)
    solution=minimize(value,theta,jac=jac,method='SLSQP',
        bounds=[(-.8,.8),(-.64,.64),(-.176,.198),(-1.186,-.59),(-1.19,-.627)],
        constraints=dict(type='ineq',fun=lambda z:A@z-obs,jac=lambda z:A),options=dict(ftol=1.e-9,maxiter=77))
    if not solution.success:raise ValueError('Unable to seat cornea')
    glass=system@solution.x
    base=raw-.012
    if np.max((glass-base)[active])>.285:raise ValueError('Glass detached from face')
    top=base+(glass-base)*mask
    top=np.maximum(top,raw-.011+.019*(1.-(1.-mask)**6))
    return ndi.gaussian_filter(top,(.71,.62),mode='nearest')
