"""Bound the memory used by CuMesh on exceptionally dense TRELLIS results.

The common path is unchanged. Cluster in model space on the CPU only if the
high-detail surface exceeds the preflight ceiling. Keep the high-resolution
master and voxel material field. They are used again by the texture bake.
"""
from pathlib import Path
import hashlib
import math
import time

MAX_FACES=24_000_000
AIM=14_000_000
BATCH=1<<19


def cluster(xyz,triangles,resolution):
    """Centroid for each occupied cell. Drop only collapsed or duplicate triangles."""
    import numpy as np
    lo,hi=xyz.min(axis=0),xyz.max(axis=0)
    span=float((hi-lo).max())
    if not math.isfinite(span) or span<=0:raise ValueError('Invalid sculpt bounds')
    if not 1<=resolution<=8192:raise ValueError('Unsafe grid size')
    address=np.empty(len(xyz),dtype=np.int64)
    for i in range(0,len(xyz),BATCH):
        v=xyz[i:i+BATCH]
        ijk=np.floor((v-lo)*(resolution/span)).astype(np.int64)
        if not np.isfinite(v).all():raise ValueError('Invalid sculpt vertex')
        address[i:i+len(v)]=(ijk[:,0]<<30)|(ijk[:,1]<<15)|ijk[:,2]
    cells,ids,count=np.unique(address,return_inverse=True,return_counts=True)
    del address,cells
    ids=ids.reshape(-1)
    vertices=np.empty((len(count),3),dtype=np.float32)
    for axis in range(3):vertices[:,axis]=np.bincount(ids,weights=xyz[:,axis])/count
    ids=ids.astype(np.int32)
    del count
    chunks=[]
    for i in range(0,len(triangles),BATCH):
        source=triangles[i:i+BATCH]
        if source.min()<0 or source.max()>=len(xyz):raise ValueError('Invalid sculpt indices')
        mapped=ids[source]
        a,b,c=mapped.T
        chunk=mapped[(a!=b)&(a!=c)&(b!=c)]
        if len(chunk):chunks.append(chunk)
    del ids
    if not chunks:raise ValueError('No surviving faces')
    faces=np.concatenate(chunks)
    del chunks
    # A local mixture of winding orders and tiny voids can generate
    # duplicate faces after collapse. Keep one oriented input triangle.
    keys=np.sort(faces,axis=1).view('V12').ravel()
    _,unique=np.unique(keys,return_index=True)
    faces=faces[np.sort(unique)]
    del keys,unique
    used,idx=np.unique(faces,return_inverse=True)
    return vertices[used],idx.reshape(-1,3).astype(np.int32)


def prepare(xyz,faces,aim=AIM):
    import numpy as np
    if len(faces)<=aim:return xyz,faces
    # Estimate the needed grid from the old and new surface areas.
    # Recount surviving faces before scheduling the GPU stage.
    resolution=min(1250,max(224,round(1536*math.sqrt(aim/len(faces)))))
    for _ in range(4):
        vertices,kept=cluster(xyz,faces,resolution)
        print('Geometry budget',resolution,len(vertices),len(kept),flush=True)
        if len(kept)<=max(aim*1.17,aim+2):
            if len(kept)<min(aim//12,150000):raise ValueError('Extreme clustering loss')
            if np.max(np.abs(np.ptp(vertices,axis=0)-np.ptp(xyz,axis=0)))>3*np.ptp(xyz,axis=0).max()/resolution:
                raise ValueError('Lost a sculpt extremity')
            return vertices,kept
        resolution=max(32,int(resolution*math.sqrt(aim/len(kept))*.95))
        del vertices,kept
    raise ValueError('Could not bound the sculpt')


def reconstruct(pipe,*args,**kwargs):
    """Bound the *first* CuMesh pass, before TRELLIS returns a material field.

    The 3D pipeline closes holes immediately after decoding the latent, while
    the sparse material and decoder tensors are resident. For a huge surface
    this can OOM before the caller even sees the vertices. Hand back the raw
    geometry in that case. The regular GLB postprocessor closes the holes
    after our CPU reduction, using the identical source material.
    """
    from types import SimpleNamespace
    decode=getattr(pipe,'decode_shape_slat',None)
    if decode is None:return pipe.run(*args,**kwargs)
    own='decode_shape_slat' in vars(pipe)
    def bounded(*a,**kw):
        surfaces,subs=decode(*a,**kw)
        result=[]
        for m in surfaces:
            if len(m.faces)>MAX_FACES:
                print('Postponing hole fill for',len(m.faces),'faces',flush=True)
                m=SimpleNamespace(vertices=m.vertices,faces=m.faces,fill_holes=lambda:None)
            result.append(m)
        return result,subs
    # Scope to one pipeline instance and one invocation. Never patch the
    # installed mesh class, or change a shared model on disk.
    pipe.decode_shape_slat=bounded
    try:return pipe.run(*args,**kwargs)
    finally:
        if own:pipe.decode_shape_slat=decode
        else:del pipe.decode_shape_slat


def simplify(mesh,target):
    if len(mesh.faces)<=MAX_FACES:return mesh.simplify(target)
    import torch
    start=time.monotonic()
    vs,fs=prepare(mesh.vertices.detach().cpu().numpy(),mesh.faces.detach().cpu().numpy())
    mesh.vertices=torch.from_numpy(vs).to(device=mesh.vertices.device,dtype=mesh.vertices.dtype)
    mesh.faces=torch.from_numpy(fs).to(device=mesh.faces.device,dtype=mesh.faces.dtype)
    torch.cuda.empty_cache()
    print('Reduced in',round(time.monotonic()-start,2),'seconds',flush=True)
    if len(mesh.faces)>target:mesh.simplify(target)


def stage(folder):
    """Patch only a known local helper. The original plus the patch are verified inputs."""
    source=folder/'direct_sculpt.py'
    if not source.exists():return {}
    code=source.read_text()
    marker='    mesh.simplify(16777216)'
    if code.count(marker)!=1:return {}
    staged=code.replace(marker,'    import sculpt_budget\n    sculpt_budget.simplify(mesh,16777216)')
    launch='    mesh = pipe.run(image,'
    if staged.count(launch)==1:
        staged=staged.replace(launch,'    import sculpt_budget\n    mesh = sculpt_budget.reconstruct(pipe,image,')
    compile(staged,source.name,'exec')
    module=folder/'sculpt_budget.py'
    module.write_bytes(Path(__file__).read_bytes())
    source.write_text(staged)
    return {p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in (source,module)}
