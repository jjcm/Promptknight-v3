"""Orthographic camera for a fast, identical view of arbitrary GLBs, and training data."""
import ctypes as c
from pathlib import Path
import os,subprocess,sys
import numpy as np
import cv2
import trimesh

def raster(name='project'):
    src=Path(__file__).with_name('project.cpp')
    lib=src.with_suffix('.so')
    if not lib.exists() or src.stat().st_mtime>lib.stat().st_mtime:
        tmp=lib.with_suffix('.'+str(os.getpid())+'.so')
        subprocess.run(['c++','-O3','-std=c++17','-fPIC','-shared',str(src),'-o',str(tmp)],check=True)
        tmp.replace(lib)
    fn=getattr(c.CDLL(str(lib)),name)
    fn.argtypes=[c.c_void_p,c.c_void_p,c.c_int,c.c_int,c.c_void_p,c.c_void_p,c.c_int,c.c_void_p,c.c_int,c.c_int]
    fn.restype=None
    return fn
draw=raster()
soft=raster('portrait')
def normalize(v):
    return v/np.maximum(np.linalg.norm(v,axis=-1,keepdims=True),1.e-10)

def load(path):
    scene=trimesh.load_scene(path,process=False)
    m=scene.to_geometry()
    assert isinstance(m,trimesh.Trimesh)
    material=m.visual.material
    rgb=np.asarray(material.baseColorTexture.convert('RGB'))
    uv=np.ascontiguousarray(m.visual.uv.copy())
    uv[:,1]=1-uv[:,1]
    # glTF +Z faces the viewer, +X is the viewer's right. Change to Unreal.
    return dict(v=m.vertices[:,[2,0,1]]*[1,-1,1],n=m.vertex_normals[:,[2,0,1]]*[1,-1,1],
                f=m.faces.astype(np.int32),uv=uv,tex=rgb)
def camera(angle=0,el=0):
    a,b=np.radians([angle,el])
    eye=np.array([np.cos(a)*np.cos(b),np.sin(a)*np.cos(b),np.sin(b)])
    right=np.array([np.sin(a),-np.cos(a),0])
    return np.stack((right,np.cross(eye,right),eye)).T

def project(mesh,W,H,cam,mpp,ground,center=None,paint=None,buffer=None,flat=False,lighting=None):
    if buffer is None:buffer=(np.zeros((H,W,4),np.uint8),np.full((H,W),-np.inf,np.float32))
    image,depths=buffer
    v,n,tex=mesh['v'],mesh['n'],mesh['tex']
    points=(v if center is None else v-center)@cam
    points[:,:2]=points[:,:2]/mpp+[W*.5,ground]
    normals=n@cam
    l=np.ones(len(v)) if flat else (.73+.31*np.maximum(0,normals@[-.52,-.62,.58])+.115*np.maximum(0,normals@[.8,-.1,.4])+.09*(1-np.abs(normals[:,2]))**2)
    if lighting is not None:l,paint=lighting(normals)
    if paint is None:paint=np.zeros((len(v),4))
    ve=np.ascontiguousarray(np.column_stack((points,mesh['uv'],l,paint)),np.float32)
    tri=np.ascontiguousarray(mesh['f'],np.int32)
    tex=np.ascontiguousarray(tex,np.uint8)
    render=draw if lighting is None else soft
    render(image.ctypes.data,depths.ctypes.data,W,H,ve.ctypes.data,tri.ctypes.data,len(tri),tex.ctypes.data,tex.shape[1],tex.shape[0])
    return buffer
def sheet(m,views,size,bg=52):
    v=m['v']
    c=(v.max(0)+v.min(0))*.5
    s=np.ptp(v,0).max()*1.10/size
    out=[]
    for angle,el in views:
        img,_=project(m,size,size,camera(angle,el),s,size*.5,c)
        img[img[:,:,3]==0,:3]=bg
        out.append(img[:,:,:3])
    return np.hstack(out)

if __name__=='__main__':
    for path in sys.argv[1:]:
        m=load(path)
        im=sheet(m,[(0,0),(90,0),(180,0),(90,89)],400)
        cv2.imwrite(str(Path(path).with_suffix('.study.jpg')),im[:,:,::-1],[cv2.IMWRITE_JPEG_QUALITY,94])
