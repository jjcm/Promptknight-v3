"""Estimate the aperture on the textured 3D reconstruction, in head space.
Qwen proposes a region. Only a locally supported edge loop is accepted.
"""
import json,math,argparse
from pathlib import Path
import cv2
import numpy as np
from scipy import ndimage as ndi
from scipy.interpolate import PchipInterpolator
import studio,faceview,facecues

def sample(grid,where):
    u,v=np.moveaxis(where,-1,0)
    if grid.ndim>2:return np.stack([sample(plane,where) for plane in np.moveaxis(grid,-1,0)],-1)
    return ndi.map_coordinates(grid.astype('f',copy=False),[v,u],order=1,mode='nearest',prefilter=False)

def render(a,folder):
    cam=json.loads((folder/'portrait.json').read_text())
    source=json.loads((folder/'boxes.json').read_text())
    pair=facecues.boxes(source)
    if pair is None:return
    n=cam['size']*2
    step=cam['step']*.5
    axis,mid=np.array(cam['axes']),np.array(cam['mid'])
    surface,depth=studio.project(a.surface(),n,n,axis,step,n*.5,mid,flat=True)
    image=surface[:,:,:3].copy()
    image[surface[:,:,3]==0,:3]=[61,78,97]
    return image,depth,axis,mid,pair*n,step

def contour(image,box):
    mid=(box[:2]+box[2:])*.5
    rx,ry=(box[2:]-box[:2])*.5
    # A bank of oriented edge probes. Normalize axes independently to handle
    # strongly noncircular human eyes as well as spherical animal eyes.
    tile=mid+np.mgrid[-1.71:1.71:276j,-1.71:1.71:276j][::-1].transpose(1,2,0)*[rx,ry]
    raw=cv2.remap(image,tile.astype('f'),None,cv2.INTER_LINEAR,borderMode=cv2.BORDER_REPLICATE)
    rgb=cv2.cvtColor(raw,cv2.COLOR_RGB2LAB).astype('f')
    angles=2*np.pi*np.arange(192)/192
    direction=np.stack([np.cos(angles),np.sin(angles)],1)
    radius=np.linspace(.33,1.46,93)
    def color(shift=0,spread=1.4):
        pos=(direction[:,None]*(radius+shift)[None,:,None]/1.71+1.)*137.5
        return sample(cv2.GaussianBlur(rgb,(0,0),spread),pos)
    fine=np.linalg.norm(color(-.037)-color(.037),axis=2)
    wide=np.linalg.norm(color(-.129,3.25)-color(.129,3.25),axis=2)
    strength=.58*np.tanh(fine/36.)+.42*np.tanh(wide/66.)
    # Strong edges far inside the proposal are often the iris itself.
    cost=-strength+.27*((radius-.89)/.415)**2
    cost=ndi.gaussian_filter1d(cost,1.18,axis=0,mode='wrap')
    penalty=19.*(radius[:,None]-radius[None,:])**2
    layer=cost[0].copy()
    links=[]
    for line in np.vstack([cost[1:],cost,cost[:73]]):
        table=layer[:,None]+penalty
        links.append(np.argmin(table,axis=0))
        layer=np.min(table,axis=0)+line
    path=[int(np.argmin(layer))]
    for choice in links[::-1]:path.append(int(choice[path[-1]]))
    selected=path[::-1][192:384]
    r=ndi.gaussian_filter1d(radius[selected],2.55,mode='wrap')
    scores=strength[np.arange(len(selected)),selected]
    xy=mid+direction*r[:,None]*[rx,ry]
    return xy,float(scores.mean())

def aperture(curve,columns=49):
    """Reparameterize the detected outer loop as two arcs for lid motion."""
    x,y=curve.T
    samples=np.cos(np.linspace(np.pi,0.,columns))
    a,b=np.argmin(x),np.argmax(x)
    def section(i,j):
        index=np.arange(i,j+1 if j>i else j+1+len(x))%len(x)
        order=np.argsort(x[index],kind='stable')
        return index[order]
    width=x.max()-x.min()
    center=(x.min()+x.max())*.5
    X=center+.5*width*samples
    halves=np.stack([np.interp(X,x[k],y[k]) for k in [section(a,b),section(b,a)]])
    top,bottom=ndi.gaussian_filter1d(np.sort(halves,axis=0),.86,axis=1)
    # Barely overlap the surrounding rim. A small bias toward extra coverage
    # prevents a sliver of cornea from peeking through the closed edge.
    Y=.5*(top+bottom)
    scale=max(np.ptp(y),.65*width)
    rim=scale*.052*np.sqrt(np.maximum(0.,1.-samples*samples))
    half=.5*(bottom-top)+rim
    half[[0,-1]]=0.
    xcoords=center+samples*.523*width
    return np.stack((xcoords,Y-half,Y+half),axis=1)

def inspect(a,folder):
    scene=render(a,folder)
    if not scene:return
    image,z,cam,center,pair,step=scene
    chips=[]
    stats=[]
    for box in pair:
        e,s=contour(image,box)
        lid=aperture(e)
        stats.append(round(s,4))
        lo,hi=np.floor(box[:2]).astype(int),np.ceil(box[2:]).astype(int)
        mid=(lo+hi)//2
        r=int(np.ceil(np.max(hi-lo)*.91))
        loc=mid+np.mgrid[-1.:1.:303j,-1.:1.:303j][::-1].transpose(1,2,0)*r
        chip=cv2.remap(image,loc.astype('f'),None,cv2.INTER_LINEAR)
        def screen(xy):return np.rint((xy-mid)*151/r+151).astype('i4')
        cv2.rectangle(chip,screen(lo),screen(hi),(181,98,255),1,cv2.LINE_AA)
        cv2.polylines(chip,[screen(e)],True,(215,254,72),1,cv2.LINE_AA)
        for k in (1,2):
            cv2.polylines(chip,[screen(lid[:,[0,k]])],False,(55,252,242),2,cv2.LINE_AA)
        chips.append(chip)
    cv2.imwrite(str(folder/'rim.jpg'),np.hstack(chips)[:,:,::-1])
    print(folder.name,stats,flush=True)

if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('keys',nargs='+')
    pp=ap.parse_args()
    for key in pp.keys:
        folder=Path('Expressions')/key
        if (folder/'boxes.json').is_file():inspect(faceview.actor(key),folder)
