"""Remove a fixed painted lash where a moving lash now crosses a face.

Sample the atlas through the actual 3D skin, preserving island boundaries.
Only soften the narrow high-contrast band outside a validated human socket,
leaving the sculpt, brow, skin, makeup and albedo elsewhere unmodified.
"""
import numpy as np
from pathlib import Path
import cv2,json
from scipy import ndimage as ndi
import studio

def prepare(a,folder):
    path=folder/'sockets.npz'
    if not path.exists():return False
    record=json.loads((folder/'socket.json').read_text())
    if record.get('type')!='human' or not record['enabled']:return False
    with np.load(path) as raw:a.lash=dict(raw)
    return True

def curve(x):
    y=np.clip(x,0.,1.)
    return y*y*(3.-2.*y)

def coordinates(m,px,frame,center,d):
    # Pack a local point cloud in a sparse UV render and recover world
    # coordinates per texel. The rasterizer observes the same atlas corners
    # as the game, including the new charts used on repaired regions.
    h,w=px.shape[:2]
    tri=m['f']
    p=(m['v']-center)@frame/d
    low=p[tri].min(1)
    high=p[tri].max(1)
    inside=((low<=[.62,.39,.27])&(high>=[-.62,-.49,-.27])).all(1)
    faces=tri[inside]
    index=np.unique(faces)
    if len(index)<5:return None
    x=np.column_stack((m['uv']*[w,h]-.5,p[:,2],m['uv'],np.ones(len(p)),(p+.82)*149.,np.ones(len(p))))
    flat=np.ascontiguousarray(x,'f')
    face=np.ascontiguousarray(faces,'i4')
    result=np.zeros((h,w,4),'u1')
    z=np.full((h,w),-np.inf,'f')
    white=np.zeros((1,1,3),'u1')
    studio.draw(result.ctypes.data,z.ctypes.data,w,h,flat.ctypes.data,face.ctypes.data,len(face),white.ctypes.data,1,1)
    r,c=np.nonzero(result[:,:,3])
    return r,c,(result[r,c,:3].astype('d')+.5)/149.-.82

def soften(a,image,surface=None):
    if not getattr(a,'lash',None):return image
    m=a.surface()
    raw=a.lash
    dst=image.copy()
    for k in ('0','1'):
        p=raw['pts'+k]+a.at('head')
        mid=p.mean((0,1))
        front=raw['forward'+k]
        right=studio.normalize(np.cross(np.array([0.,0.,1.]),front)*-1.)
        down=studio.normalize(np.cross(front,right))
        basis=np.stack([right,down,front],axis=1)
        width=np.ptp((p-mid)@right)
        lid=(p[:,0]-mid)@basis/width
        result=coordinates(m,image,basis,mid,width)
        if result is None:continue
        row,col,coords=result
        x,y,z=coords.T
        top=np.interp(x,lid[:,0],lid[:,1])
        height=np.interp(x,lid[:,0],lid[:,2])
        linear=(y-top)
        margin=curve((x-lid[0,0])/.11)*curve((lid[-1,0]-x)/.11)
        depth=curve((.178-abs(z-height))/.1)
        strength=margin*depth*curve((linear+.124)/.069)*curve((.114-linear)/.064)
        target=raw['tone'+k]
        tone=target[:,0]*.735+target[:,1]*.265
        pigment=np.column_stack([np.interp(x,lid[:,0],tone[:,idx]) for idx in range(3)])
        base=dst[row,col].astype('d')
        # Keep small pigment changes. Attenuate deep black pixels from
        # the painted border once their replacements exist on the lids.
        diff=(pigment-base)@[.34,.54,.12]
        alpha=.951*strength*curve((diff+5.)/39.)
        if surface is not None:
            # A baked highlight on the old lash can otherwise appear as
            # a rim floating over the fold, particularly at glancing angles.
            s=surface[row,col].astype('d')
            lid=.91*strength
            soft=np.array([128.,128.,191.,3.])
            surface[row,col]=np.rint(s+lid[:,None]*(soft-s)).clip(0,255).astype('u1')
        dst[row,col]=np.rint(base+alpha[:,None]*(pigment-base)).clip(0.,255.).astype('u1')
    return dst
