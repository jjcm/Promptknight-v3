"""Load the local skin fitter. Keep the native library out of Python's module namespace."""
import ctypes,os,subprocess
from pathlib import Path
from functools import lru_cache


def library(src='stretch.cpp',name='libnightfit.so',extra=()):
    source=Path(__file__).with_name(src)
    lib=source.with_name(name)
    if not lib.is_file() or lib.stat().st_mtime<source.stat().st_mtime:
        # An earlier export may still be running. Publish the new library
        # only after a successful link and preserve the current inode.
        tmp=lib.with_suffix('.'+str(os.getpid())+'.partial')
        try:
            subprocess.run(['c++','-std=c++17','-march=native','-O3','-fPIC','-shared',*extra,str(source),'-o',str(tmp)],check=True)
            tmp.replace(lib)
        finally:
            tmp.unlink(missing_ok=True)
    return ctypes.CDLL(str(lib.resolve()))


@lru_cache(maxsize=1)
def skinner():
    fn=library('skin_sample.cpp','libnightskin.so',('-ffp-contract=off',)).skin4
    fn.argtypes=[ctypes.c_size_t]*3+[ctypes.c_void_p]*6
    fn.restype=None
    return fn


@lru_cache(maxsize=1)
def grip_skinner():
    fn=library('skin_sample.cpp','libnightgrip.so',('-ffp-contract=off',)).grip4
    fn.argtypes=[ctypes.c_size_t]+[ctypes.c_void_p]*7
    fn.restype=None
    return fn


def kernel():
    fn=library().refine
    fn.argtypes=[ctypes.c_int]*4+[ctypes.c_void_p]*6+[ctypes.c_double]*2
    fn.restype=ctypes.c_double
    return fn
