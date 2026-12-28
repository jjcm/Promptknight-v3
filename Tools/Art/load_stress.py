"""Principal skin stretch on final, post-IK Unreal poses.

Total area is the original triangulated surface. Three-way attribution to
the largest influence per corner is a diagnostic, not an anatomical label.
Every pose is measured. Deliberate squash and stretch is possible. Do not
auto-reject a character just because the feet or armpits bend.
"""
import ctypes as ct
import hashlib
import os
import subprocess
import sys
import tempfile
from functools import lru_cache
from skin_motion import *


@lru_cache
def library():
    src=Path(__file__).with_suffix('.cpp')
    key=hashlib.sha256(src.read_bytes()).hexdigest()[:18]
    dylib=SAVED/('strain-'+key+('.dylib' if sys.platform=='darwin' else '.so'))
    if not dylib.exists():
        SAVED.mkdir(parents=True,exist_ok=True)
        with tempfile.TemporaryDirectory(dir=SAVED) as temp:
            path=Path(temp)/dylib.name
            subprocess.run(['c++','-O3','-std=c++17','-fPIC','-shared','-Wall','-Wextra','-Werror',str(src),'-o',str(path)],check=True)
            os.replace(path,dylib)
    return ct.CDLL(str(dylib))


@lru_cache
def kernel():
    fn=library().measure
    fn.argtypes=[ct.c_int]*4+[ct.c_void_p]*7
    fn.restype=None
    return fn


def analyze(s,ids=slice(None),facets=False):
    mats=np.ascontiguousarray(np.concatenate([s.spin[ids],s.off[ids,...,None]],axis=-1),dtype='d')
    nv,nf,nj,nr=len(s.p),len(s.tri),len(s.bones),len(mats)
    assert all(0<num<10**7 for num in (nv,nf,nj,nr)) and mats.shape==(nr,nj,3,4)
    data=np.empty((nr,nj+1,7),dtype='d')
    face=np.zeros((nr,nf,3),dtype='d') if facets else None
    assert s.tri.min()>=0 and s.tri.max()<nv and s.links.max()<nj
    args=[]
    for a,kind,shape in ((s.p,'d',(nv,3)),(s.tri,'i4',(nf,3)),(s.links,'u1',(nv,4)),(s.weights,'d',(nv,4)),(mats,'d',mats.shape),(data,'d',data.shape)):
        assert a.dtype==np.dtype(kind) and a.shape==shape and a.flags.c_contiguous
        args.append(a.ctypes.data)
    kernel()(nv,nf,nj,nr,*args,face.ctypes.data if facets else None)
    assert np.isfinite(data).all() and np.allclose(data[:,:-1].sum(axis=1),data[:,-1])
    return (data,face) if facets else data


def verify(s,i):
    # Check the kernel with an explicit Moore-Penrose inverse and NumPy SVD.
    _,stats=analyze(s,[i],True)
    keep=np.flatnonzero(stats[0,:,0]>2e-4)[::31]
    f=s.tri[keep]
    def direction(p):
        return (p[f[:,1:]]-p[f[:,0:1]]).transpose(0,2,1)
    metric=direction(s.mesh(i))@np.linalg.pinv(direction(s.p))
    singular=np.linalg.svd(metric,compute_uv=False)
    assert np.allclose(singular[:,:2],stats[0,keep,1:][:,::-1],rtol=1.e-7,atol=2.e-8)
    assert np.allclose(singular[:,2],0,atol=1.e-8)
    return len(keep)


def features(s,data,ids):
    local=data[ids,-1]
    area=local[:,0]
    def pc(value):return round(100*float(value),5)
    ratio=local[:,3]/area
    worst=ids[np.argmax(ratio)]
    parts=data[worst,:-1,3]
    top=np.argsort(-parts)[:6]
    return dict(frames=len(ids),mean=pc(ratio.mean()),p95=pc(np.percentile(ratio,95)),
                peak=pc(ratio.max()),worst=s.describe(worst),
                squeeze=pc(np.mean(local[:,1]/area)),stretch=pc(np.mean(local[:,2]/area)),
                severe=pc(np.mean(local[:,4]/area)),flattened=pc(np.mean(local[:,6]/area)),
                where={s.bones[j]:round(float(parts[j]),2) for j in top if parts[j]>0})


def measure(tag,key,check=True):
    s=Skin(tag,key)
    data=analyze(s)
    trial=features(s,data,np.arange(s.frames))
    n=verify(s,int(data[:,-1,3].argmax())) if check else 0
    runs={ACTIONS[t]:features(s,data,np.where(s.test==t)[0])for t in np.unique(s.test)}
    path=SAVED/tag/(key+'-load.npz')
    np.savez_compressed(path,info=s.info,areas=data,bones=s.bones)
    print(key,trial['mean'],trial['peak'],trial['worst']['test'],trial['worst']['frame'],list(trial['where'])[:3],flush=True)
    return dict(key=key,triangles=len(s.tri),reference_cm2=round(float(data[0,-1,0]),3),
                verified_faces=n,total=trial,actions=runs)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('tag')
    p.add_argument('keys',nargs='*')
    p.add_argument('--out',type=Path)
    p.add_argument('--expect',type=int)
    args=p.parse_args()
    chosen=args.keys or sorted(f.stem for f in (SAVED/args.tag).glob('*.nsb'))
    assert chosen
    if args.expect:assert len(chosen)==args.expect
    result=[measure(args.tag,key)for key in chosen]
    if args.out:
        args.out.write_text(json.dumps(dict(
            description='Percent of bind surface area with a principal stretch below 0.5 or above 2.0, evaluated after the runtime constraints. Severe uses one third and 3. Flattened uses posed area under 25%. The six largest contributions at peak are square centimetres, attributed by the dominant joint per triangle corner. These are review signals, including intentional deformation.',
            pose_count=sum(r['total']['frames'] for r in result),
            checks=sum(r['verified_faces']for r in result),casts=result),indent=2)+'\n')
