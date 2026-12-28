"""Lossless, optional local reuse of the static weapon contact volumes.

Only the prewarm command writes to this directory. Capturing a skin can
always rebuild a missing or mismatched volume from its original hulls.
No actor data is involved.
"""
from pathlib import Path
import argparse
import hashlib
import mmap
import os
import stat
import shutil
from typing import NamedTuple
import struct

import numpy as np
import scipy

STORE=Path(__file__).resolve().parents[2]/'GripFields'
MAGIC=b'PromptKnight static grip grid 1'.ljust(32,b'\0')
HEADER=128
LIMIT=32<<20


class Key(NamedTuple):
    slot:int
    signature:str

    def path(self,folder):
        if not 0<=self.slot<25:raise ValueError('Unknown weapon volume')
        return folder/f'contact-{self.slot:02d}.pkgrid'

    def stamp(self):
        return MAGIC+bytes.fromhex(self.signature)



def directory():
    value=os.environ.get('NIGHT_GRIP_FIELDS')
    folder=Path(value) if value else STORE
    if not folder.is_absolute():return
    try:s=folder.stat()
    except OSError:return
    if not stat.S_ISDIR(s.st_mode) or s.st_uid!=os.getuid() or s.st_mode&0o022:return
    return folder


def signature(source,g,step,part,full,start,dimensions,hulls):
    """Hash the ordered input geometry, including every clipped panel."""
    spec=(int(g),float(step),part,bool(full))
    slots=tuple(specifications())
    if spec not in slots:return
    code=hashlib.sha256(Path(source).read_bytes()).digest()
    token=hashlib.sha256(b'PromptKnight grip distance v1\0'+code)
    token.update((np.__version__+'\0'+scipy.__version__).encode())
    token.update(struct.pack('<idii3d3i',int(g),float(step),-1 if part is None else int(part),
                             int(full),*start,*dimensions))
    for h in hulls:
        if h.ndim!=2 or h.shape[1]!=3:raise ValueError('Expected three-dimensional facets')
        token.update(struct.pack('<I',len(h)))
        token.update(np.ascontiguousarray(h,dtype='<f8'))
    return Key(slots.index(spec),token.hexdigest())


def digest(key,data):
    h=hashlib.sha256(key.stamp())
    h.update(data)
    return h.hexdigest().encode('ascii')


def lookup(folder,key,dimensions):
    if key is None:return
    path=key.path(folder)
    size=int(np.prod(dimensions))*4
    if size<=0 or size>LIMIT:return
    try:
        fd=os.open(path,os.O_RDONLY|os.O_NOFOLLOW|os.O_NONBLOCK)
        with os.fdopen(fd,'rb') as f:
            info=os.fstat(f.fileno())
            if (not stat.S_ISREG(info.st_mode) or info.st_size!=HEADER+size
                    or info.st_uid!=os.getuid() or info.st_mode&0o022):return
            mapped=mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ)
        if mapped[:64]!=key.stamp() or digest(key,memoryview(mapped)[HEADER:])!=mapped[64:HEADER]:
            mapped.close()
            return
        return np.frombuffer(mapped,dtype='<f4',offset=HEADER).reshape(tuple(dimensions))
    except (OSError,ValueError):
        return


def write(folder,key,field):
    if field.dtype!=np.float32 or not field.nbytes or field.nbytes>LIMIT:
        raise ValueError('Expected a single-precision weapon volume')
    slab=np.ascontiguousarray(field,dtype='<f4')
    if not np.isfinite(slab).all():raise ValueError('Invalid distance field')
    target=key.path(folder)
    if target.is_symlink():raise ValueError('Unexpected linked volume')
    if target.exists():
        info=target.lstat()
        if not stat.S_ISREG(info.st_mode) or info.st_uid!=os.getuid():
            raise ValueError('Unexpected entry at the target path')
        with target.open('rb') as f:
            if f.read(32)!=MAGIC:raise ValueError('Unrecognized file at the target path')
    # One exclusive work slot per directory. Interrupted prewarms can
    # leave at most one partial field. Never replace an unfamiliar entry.
    temp=folder/'.warming.pkgrid'
    fd=os.open(temp,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
    try:
        with os.fdopen(fd,'wb') as out:
            out.write(key.stamp()+digest(key,slab))
            out.write(memoryview(slab))
            out.flush()
            os.fsync(out.fileno())
        temp.replace(target)
    except BaseException:
        temp.unlink(missing_ok=True)
        raise


def specifications():
    for weapon in range(5):
        for index in (None,0,1,2):
            yield (weapon,.217,index,False)
        yield (weapon,.275,0,True)


def warm(folder,reserve=0):
    import palmfit
    folder.mkdir(mode=0o700,exist_ok=True)
    owner=folder.stat()
    if (not folder.is_absolute() or folder.is_symlink() or not stat.S_ISDIR(owner.st_mode)
            or owner.st_uid!=os.getuid() or owner.st_mode&0o022):
        raise ValueError('Use an absolute, private directory for the static grip fields')
    if reserve<0:raise ValueError('The reserve cannot be negative')
    count=total=0
    for args in specifications():
        # Leave room for one atomic replacement and the live job reserve.
        if shutil.disk_usage(folder).free<reserve+HEADER+LIMIT:
            raise OSError('Insufficient disk headroom for prewarming')
        volume=palmfit.Shell(*args,cache=folder)
        if not volume.cached:
            write(folder,volume.signature,volume.field)
            count+=1
            loaded=lookup(folder,volume.signature,volume.shape)
            if loaded is None or not np.array_equal(loaded,volume.field):
                raise ValueError('Distance field changed while storing')
        total+=volume.field.nbytes
    return count,total


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--warm',required=True,type=Path)
    parser.add_argument('--reserve-gib',type=int,default=0)
    options=parser.parse_args()
    built,total=warm(options.warm,options.reserve_gib<<30)
    print('Static weapon volumes',built,'built',total,'bytes verified')
