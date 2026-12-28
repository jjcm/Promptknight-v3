"""Measure colored irises between a dark pupil and a white outer ring."""
import numpy as np
from scipy import ndimage as ndi


def sample(image,band):
    from eyelids import sample as pixels
    x,t,b=band.T
    width=np.ptp(x)
    if width<32:return
    center=np.array([x.mean(),.5*(t.min()+b.max())])
    y0,x0=np.mgrid[-.46:.46:119j,-.46:.46:119j]
    patch=center+np.stack((x0,y0),-1)*width
    marks=pixels(image,patch)
    dark=(marks.max(2)<67.)&(np.hypot(x0,y0)<.325)
    domain=(patch[:,:,1]>np.interp(patch[:,:,0],x,t))&(patch[:,:,1]<np.interp(patch[:,:,0],x,b))
    groups,n=ndi.label(dark&domain)
    if not n:return
    pupil=groups==1+np.argmax(np.bincount(groups.ravel())[1:])
    origin=patch[pupil].mean(0)
    inner=np.sqrt(pupil.mean()/np.pi)*.92
    if not .066<inner<.281 or np.linalg.norm(origin-center)>.194*width:return
    theta=np.linspace(0.,2*np.pi,96,endpoint=False)
    radius=np.linspace(.029,.55,132)
    spokes=origin+np.stack([np.cos(theta),np.sin(theta)],-1)[:,None,:]*radius[None,:,None]*width
    grid=pixels(image,spokes)
    low=grid.min(2)
    high=grid.max(2)
    chroma=high-low
    u,v=spokes.transpose(2,0,1)
    inside=(v>np.interp(u,x,t))&(v<np.interp(u,x,b))&(u>x.min())&(u<x.max())
    white=inside&(low>146.)&(chroma<59.)&(radius[None,:]>inner+.055)
    outer=np.where(white,radius,2.).min(1)
    # Require spokes all around the opening, including the border
    # opposite the specular highlight. Reject bright helmet/emblem trim.
    good=inside&(chroma>42.)&(high>69.)&(radius[None,:]<outer[:,None])
    step=np.where(good,radius,1.).min(1)
    follow=np.where(good,radius,0.).max(1)
    used=(outer<.504)&(outer<inner*3.84)&(outer>.162)&(outer-follow<.102)
    used&=(step>inner*.61)&(step<inner*1.63)&(good.sum(1)>7)
    if used.sum()<23 or np.linalg.norm(np.mean(np.exp(1j*theta[used])))>.81:return
    outer_ring=float(np.median(outer[used]))
    if np.std(outer[used])>.079:return
    ring=grid[used[:,None]&good]
    spread=np.ptp(ring,axis=1)
    pigment=np.median(ring[spread>=np.quantile(spread,.64)],axis=0)
    if np.ptp(pigment)<67:return
    return dict(rgb=pigment.astype(float).tolist(),radius=round(outer_ring,4),
                pupil=round(float(inner/outer_ring),4),rays=int(used.sum()))


def apply(profile,both):
    if len(both)!=2 or not all(both):return False
    shades=np.array([x['rgb'] for x in both],float)
    pure=shades-shades.mean(1,keepdims=True)
    pure/=np.maximum(1.e-5,np.linalg.norm(pure,axis=1,keepdims=True))
    if pure[0]@pure[1]<.875:return False
    radii=[x['radius'] for x in both]
    if abs(radii[0]-radii[1])>.074:return False
    profile[:3]=np.clip(.96*shades.mean(0),18.,222.)
    profile[3:6]=np.clip(profile[3:6],196.,250.)
    profile[6]=np.clip(np.mean(radii),.257,.422)
    profile[7]=np.clip(np.mean([x['pupil'] for x in both]),.486,.74)
    return True
