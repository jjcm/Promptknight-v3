"""Offline motion bounds for actual weighted vertices, excluding weapons."""
import os,ctypes,hashlib,json,argparse,subprocess
from pathlib import Path
import numpy as np
from functools import lru_cache
from pose import Actor
from export import load_clip

@lru_cache(1)
def extents():
    src=Path(__file__).with_suffix('.cpp')
    tag=hashlib.sha256(src.read_bytes()).hexdigest()[:12]
    where=Path('Cache')
    where.mkdir(exist_ok=True)
    so=where/('env-'+tag+'.so')
    if not so.exists():
        tmp=so.with_suffix('.'+str(os.getpid())+'.partial')
        subprocess.run(['c++','-std=c++17','-O3','-ffast-math','-march=native','-fPIC','-shared',src,'-o',tmp],check=True)
        tmp.replace(so)
    f=ctypes.CDLL(str(so.absolute())).sweep_skin
    f.restype=None
    f.argtypes=[ctypes.c_int]*3+[ctypes.c_void_p]*5
    return f

def measure(clip):
    return sweep(clip.actor,*clip.matrices())


def sweep(a,p,r):
    m=a.surface()
    n,j=len(p),len(a.p)
    assert m['joints'].shape==m['weights'].shape==(len(m['v']),4) and m['joints'].min()>=0 and m['joints'].max()<j<=128
    off=p-np.einsum('tbij,bj->tbi',r,a.p)
    transform=np.concatenate((r,off[...,None]),axis=3)
    assert transform.shape==(n,j,3,4)
    values=np.zeros((n,10),dtype='f')
    mem=[np.ascontiguousarray(x,dtype=k) for x,k in zip(
          (m['v'],m['joints'],m['weights'],transform),['f','u1','f','f'])]
    extents()(len(m['v']),j,n,*[v.ctypes.data for v in mem],values.ctypes.data)
    assert np.isfinite(values).all()
    return values

def record(key,stage='cut',actions=None):
    a=Actor(json.loads((Path('assets')/key/'creature.json').read_text())['bind'])
    folder=Path('runs')/key/stage
    output={}
    for name in actions or sorted(f.stem for f in folder.glob('*.npz')):
        clip=load_clip(a,folder,name)
        rest=None
        if 'rear_center' in (a.aux.get('torso') or {}):
            # The tracker has no trailing joint. Measure every vertex both
            # before and after the same articulation the exporter applies.
            import rear_contact
            rest=float(measure(clip)[:,2].min())
            clip=rear_contact.articulated(clip)
        bounds=measure(clip)
        low=bounds[:,2]
        i=int(np.argmin(low))
        values=dict(low=float(low[i]),high=float(bounds[:,5].max()),radius=float(bounds[:,6].max()),
                    first=float(low[0]),last=float(low[-1]),lift=float(low.max()))
        item={k:round(v,3) for k,v in values.items()}
        item.update(deepest=i,bone=clip.actor.names[int(bounds[i,9])])
        if rest is not None:item.update(before_brush_cm=round(rest,3))
        if clip.gun>=0:
            pos=np.stack([p.weapon for p in clip.poses])
            sample=np.vstack((pos[-1:],pos,pos[:1])) if clip.loop else pos
            acc=np.linalg.norm(np.diff(sample,2,axis=0),axis=-1)
            item['mount_accel_cm']=round(float(acc.max())*((len(pos)-int(not clip.loop))/clip.duration/60.)**2,3)
        output[name]=item
    dest=Path('Export')
    dest.mkdir(exist_ok=True)
    if actions is None:(dest/(key+'.bounds.json')).write_text(json.dumps(output,indent=2)+'\n')
    print(key,len(output),*(f"{k} {x['low']:.1f} to {x['high']:.1f}" for k,x in output.items() if k in ('glide','fall','jump','down','win')),flush=True)
    return output

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('keys',nargs='+')
    p.add_argument('--actions',nargs='+')
    p.add_argument('--stage',default='cut')
    args=p.parse_args()
    for key in args.keys:record(key,args.stage,args.actions)
