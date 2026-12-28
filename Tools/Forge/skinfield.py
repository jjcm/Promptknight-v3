"""Scan a closed surface or the palm-side opening at a cuff in six directions."""
from pathlib import Path
import os
import numpy as np

def survey(m,h):
    import ctypes as c,subprocess
    src=Path(__file__).with_name('felt.cpp')
    lib=src.with_suffix('.so')
    if not lib.exists() or src.stat().st_mtime>lib.stat().st_mtime:
        tmp=src.with_suffix('.'+str(os.getpid())+'.so')
        subprocess.run(['c++','-O3','-fPIC','-shared','-std=c++17',str(src),'-o',str(tmp)],check=True)
        tmp.replace(lib)
    fn=c.CDLL(str(lib)).sample_field
    fn.argtypes=[c.c_void_p,c.c_void_p,c.c_void_p,c.c_int,c.c_void_p,c.c_int,c.c_void_p]
    fn.restype=None
    v=m['v']
    dx=np.ptp(v,axis=0).max()/h
    low=v.min(0)-dx*17.
    points=np.ascontiguousarray((v-low)/dx,'f')
    dims=np.ascontiguousarray(points.max(0)+18,'i4')
    n=np.ascontiguousarray(m['n'],'f')
    f=np.ascontiguousarray(m['f'],'i4')
    out=np.zeros(tuple(dims)+(3,),'i1')
    fn(dims.ctypes.data,points.ctypes.data,n.ctypes.data,len(n),f.ctypes.data,len(f),out.ctypes.data)
    return low,dx,out


class Volume:
    def __init__(self,m,cells=66):
        from scipy import ndimage as ndi
        self.start,self.step,scan=survey(m,cells)
        views,score,parity=scan.transpose(3,0,1,2)
        solid=(score>=4)|((views==6)&(score>=2))|(parity>=4)
        solid=ndi.binary_fill_holes(solid)
        solid=ndi.gaussian_filter(solid.astype('f'),.735)>.43
        if not solid.any():raise ValueError('Unable to measure hand volume')
        field=ndi.distance_transform_edt(~solid)-ndi.distance_transform_edt(solid)
        self.field=np.ascontiguousarray(ndi.gaussian_filter((field-.5*np.sign(field))*self.step,.586),'f')
        self.shape=np.array(self.field.shape)
