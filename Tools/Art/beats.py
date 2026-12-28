"""Check body motion on the actual quantized motion tracks used by the game."""
import argparse,csv
from pathlib import Path
import numpy as np
from scipy.spatial.transform import Rotation
from night_bundle import bundle

def unpack(bones,track):
    seconds,gun,loop,records=track
    r=len(records)
    names,parents,rest=zip(*bones)
    xyz=np.asarray(rest)
    stride=len(records[0])
    block=b''.join(records)
    roots=np.ndarray((r,3),'<f',block,0,(stride,4))
    q=np.ndarray((r,len(names),4),'<i2',block,12,(stride,8,2))
    joint=Rotation.from_quat(q.astype('d').reshape(-1,4)/32767.).as_matrix().reshape(r,-1,3,3)
    p=np.empty((r,len(names),3))
    p[:,0]=roots
    for j,parent in enumerate(parents):
        if j==0:continue
        assert 0<=parent<j
        p[:,j]=p[:,parent]+joint[:,parent]@(xyz[j]-xyz[parent])
        joint[:,j]=joint[:,parent]@joint[:,j]
    n=r if loop else r-1
    if loop:
        p=np.concatenate((p,p[:2]))
        joint=np.concatenate((joint,joint[:2]))
    return p,joint,n/seconds

def changes(bones,track):
    p,r,hz=unpack(bones,track)
    d=np.diff(p,axis=0)*(hz/60.)
    shift=np.linalg.norm(d,axis=2)
    kick=np.linalg.norm(np.diff(d,axis=0),axis=2)*(hz/60.)
    turn=r[1:]@np.swapaxes(r[:-1],-1,-2)
    w=Rotation.from_matrix(turn.reshape(-1,3,3)).as_rotvec().reshape(d.shape)*(hz/60.)
    spin=np.degrees(np.linalg.norm(w,axis=2))
    brake=np.degrees(np.linalg.norm(np.diff(w,axis=0),axis=2))*(hz/60.)
    return hz,dict(cm=shift,deg=spin,cm2=kick,deg2=brake)

def audit(path):
    key,_,bones,tracks,*_=bundle(path)
    names=[v[0] for v in bones]
    head=names.index('head') if 'head' in names else 0
    for action,track in tracks.items():
        hz,samples=changes(bones,track)
        for metric,series in samples.items():
            t,j=np.unravel_index(np.argmax(series),series.shape)
            assert np.isfinite(series).all()
            onset=2 if metric.endswith('2') else 1
            yield dict(skin=key,clip=action,metric=metric,peak=round(float(series[t,j]),4),
                       joint=names[j],frame=t+onset,seconds=round(float((t+onset)/hz),5),
                       head=round(float(series[:,head].max()),4),base=round(float(series[:,0].max()),4),
                       fps=round(hz,4),frames=len(track[3]),loop=track[2])

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('report',type=Path)
    p.add_argument('keys',nargs='*')
    a=p.parse_args()
    root=Path('Content/Wardrobe')
    files=[root/(key+'.pns') if (root/(key+'.pns')).is_file() else Path('Saved/QA/local/Skins')/(key+'.pns') for key in a.keys]
    rows=[r for f in (files or sorted(root.glob('*.pns'))) for r in audit(f)]
    with a.report.open('w') as stream:
        wr=csv.DictWriter(stream,fieldnames=list(rows[0]))
        wr.writeheader()
        wr.writerows(rows)
    for metric in ('cm','cm2','deg','deg2'):
        for field in ('peak','head'):
            data=sorted([r for r in rows if r['metric']==metric],key=lambda r:-r[field])[:5]
            print(metric,field,*['%.1f %s %s %s'%(r[field],r['skin'],r['clip'],r['joint'] if field=='peak' else '') for r in data])
