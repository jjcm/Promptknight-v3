"""Measure cabinet bending in quantized game bundles from the private study."""
import argparse
import hashlib
import json
import sys
from pathlib import Path

import numpy as np
from scipy.spatial.transform import Rotation

HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE),str(HERE.parent/'Art')]
from beats import unpack
from night_bundle import bundle
from repairs import verified


def figures(items):
    return dict(zip(('median','p95','peak'),np.percentile(items,[50,95,100]).round(5).tolist()))


def measure(bones,tracks,m):
    """Smallest RMS point-to-plane error, invariant to a whole-body turn."""
    names,_,rest=zip(*bones)
    head=names.index('head')
    chest=names.index('chest')
    xyz=m['v']
    x,y,z=xyz.T
    mid=(np.abs(y)<.077*z.max())&(z>.327*z.max())&(z<.936*z.max())
    plane=np.median(x[mid&(x<0)])
    use=np.flatnonzero(mid&(abs(x-plane)<.12))
    # One sample per 2 cm grid cell. Repeated UV seams must not bias the fit.
    _,indices=np.unique(np.floor(xyz[use,1:]/2.),axis=0,return_index=True)
    use=use[indices]
    if len(use)<256 or np.ptp(xyz[use,2])<.55*z.max():raise ValueError('Missing rear plane')
    joints=m['joints'][use].astype(int)
    w=m['weights'][use]
    base=xyz[use,None,:]-np.asarray(rest)[joints]
    error=[]
    turns=[]
    for track in tracks.values():
        p,r,_=unpack(bones,track)
        n=len(track[-1])
        p,r=p[:n],r[:n]
        turns.extend(np.degrees(Rotation.from_matrix(r[:,head]@r[:,chest].transpose(0,2,1)).magnitude()))
        vertices=np.zeros((n,len(use),3))
        for k in range(4):
            j=joints[:,k]
            if not w[:,k].any():continue
            pos=p[:,j]+np.einsum('nkij,kj->nki',r[:,j],base[:,k,:])
            vertices+=pos*w[None,:,k,None]
        vertices-=vertices.mean(1,keepdims=True)
        cov=vertices.transpose(0,2,1)@vertices/len(use)
        error.extend(np.sqrt(np.maximum(0.,np.linalg.eigvalsh(cov)[:,0])))
    return (dict(frames=len(error),panelSamples=len(use),vertices=len(xyz),triangles=len(m['f']),
                 rmsFromFlatCm=figures(error),relativeTurnDeg=figures(turns)),xyz[use])


def posture(bones,tracks,m):
    """Resample the final byte weights at the production gate's 21 phases.

    These measurements use every nondegenerate edge in the packaged
    surface, including newly closed corners. The earlier review is on the
    unmodified bind and must remain available for comparison.
    """
    from types import SimpleNamespace
    import inspect_motion
    names,_,rest=zip(*bones)
    v,f=m['v'],m['f']
    actor=SimpleNamespace(p=np.asarray(rest),surface=lambda:m,names=names,h=float(np.ptp(v[:,2])))
    p,r,_=unpack(bones,tracks['down'])
    ix=np.linspace(0,len(p)-1,min(21,len(p))).astype(int)
    pos=inspect_motion.vertices(actor,p[ix],r[ix],np.arange(len(v)))
    edges=np.unique(np.sort(np.vstack([f[:,[0,1]],f[:,[0,2]],f[:,[1,2]]]),axis=1),axis=0)
    length=np.linalg.norm(v[edges[:,0]]-v[edges[:,1]],axis=1)
    keep=length>actor.h*.0025
    ids=edges[keep]
    ratio=np.linalg.norm(pos[:,ids[:,0]]-pos[:,ids[:,1]],axis=2)/length[keep]
    small,large=np.percentile(ratio,[1,99])
    shoulder=(np.abs(v[:,1])>.135*actor.h)&(np.abs(v[:,1])<.285*actor.h)&(v[:,2]>.56*actor.h)
    top=shoulder[ids].all(1)
    # Motion inspection works in radians per frame. Convert its second
    # difference to degrees per 60 Hz frame squared at the recorded speed.
    _,rot,hz=unpack(bones,tracks['swap'])
    inc=Rotation.from_matrix((rot[1:]@rot[:-1].transpose(0,1,3,2)).reshape(-1,3,3))
    w=inc.as_rotvec().reshape(-1,len(names),3)
    acc=np.degrees(np.linalg.norm(np.diff(w,axis=0),axis=-1))*(hz/60.)**2
    return dict(downEdges=len(ids),downSamples=len(ix),downP01=round(float(small),4),
                downP99=round(float(large),4),shoulderMaxRatio=round(float(np.max(ratio[:,top])),4),
                swapPeakDegPerStepSquared=round(float(acc.max()),4))


def playback(path,bones,tracks,m):
    """Verify the worker receipt from the delivered bytes, with NumPy skinning."""
    from types import SimpleNamespace
    import inspect_motion
    note=json.loads(path.with_suffix('.case.json').read_bytes())
    checks=note.pop('package')
    if set(checks['tracks'])!=set(tracks) or checks['warnings'] or checks['blockers']:
        raise ValueError('Incomplete or unresolved package review')
    names,_,rest=zip(*bones)
    actor=SimpleNamespace(p=np.asarray(rest),surface=lambda:m,names=names,h=float(np.ptp(m['v'][:,2])))
    sample=inspect_motion.edge_sample(actor)
    count=0
    for name,take in tracks.items():
        p,r,_=unpack(bones,take)
        n=len(take[-1])
        count+=min(n,21)
        row=inspect_motion.stretch(actor,p[:n],r[:n],sample=sample)
        for key in ('p01','p99','worst'):
            if abs(row[key]-checks['tracks'][name][key])>.00101:
                raise ValueError(name+' differs from its package measurements')
    if checks['edges']!=len(sample[0]) or checks['samples']!=count:
        raise ValueError('Mismatched edge count or sample count')
    def ext(field,op):
        value,track=op((row[field],name) for name,row in checks['tracks'].items())
        return dict(value=value,track=track)
    initial=json.loads(path.with_suffix('.quality.json').read_bytes())
    if initial['blockers'] or not initial['passed']:raise ValueError('Missing prefit review')
    note['prefitWarnings']=initial['warnings']
    note['package']=dict(decoderAgrees=True,edges=len(sample[0]),poses=count,tracks=len(tracks),
            warnings=checks['warnings'],blockers=checks['blockers'],minimumP01=ext('p01',min),
            maximumP99=ext('p99',max),crouchP99=checks['tracks']['crouch']['p99'])
    return note


def inspect(root,*,check=False):
    spec,meta=verified(root,'fridge')
    path=root/'Export'/(spec['id']+'.pns')
    record=json.loads(path.with_suffix('.sources.json').read_bytes())
    if record['bundle_sha256']!=hashlib.sha256(path.read_bytes()).hexdigest():
        raise ValueError('Unverified bundle')
    detail={}
    key,_,bones,tracks,*_=bundle(path,portrait=detail)
    if key!=spec['id'] or len(tracks)!=51:raise ValueError('Missing recorded tracks')
    stats,vertices=measure(bones,tracks,detail['surface'])
    stats.update(posture(bones,tracks,detail['surface']))
    if stats['frames']!=record['samples']:raise ValueError('Mismatched sample count')
    if check:stats['repair']=playback(path,bones,tracks,detail['surface'])
    return stats,vertices,meta,record


def compare(source,target):
    before,v0,m0,old=inspect(source)
    after,v1,m1,new=inspect(target,check=True)
    np.testing.assert_array_equal(v0,v1)
    if (m0['mesh_sha256']!=m1['mesh_sha256'] or old['films']!=new['films'] or
        old['takes']!=new['takes'] or old['tracks']!=new['tracks'] or
        old['mallet']['film']!=new['mallet']['film'] or old['travel']['takes']!=new['travel']['takes']):
        raise ValueError('Use the same sculpt, clips and reader outputs')
    note=after.pop('repair')
    if not (after['rmsFromFlatCm']['p95']<.65*before['rmsFromFlatCm']['p95'] and
            after['relativeTurnDeg']['peak']<12.1 and after['triangles']<before['triangles']):
        raise ValueError('Hard case lost its fit or became heavier')
    if not (after['downP01']>.45 and after['downP99']<2.35 and after['shoulderMaxRatio']<3.5 and
            after['swapPeakDegPerStepSquared']<24.):
        raise ValueError('Compressed or stretched sleeve, or abrupt elbow reversal')
    selected=len(old['films'])+len(old['travel']['takes'])+1
    if selected!=json.loads((source/'state.json').read_bytes())['films']:
        raise ValueError('Check supplemental cameras')
    retries=sum(json.loads(p.read_bytes())['takes'] for p in source.glob('retakes-*.json'))
    return dict(subject='refrigerator',sameSculpt=True,identicalCameraAndReaderResults=old['takes'],
                supplemental=dict(hammer=1,travel=len(old['travel']['takes'])),
                selectedFilms=selected,originalRetakes=retries,tracks=old['tracks'],extraTakes=0,
                repair=note,before=before,after=after)


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('source',type=Path)
    cli.add_argument('target',type=Path)
    opt=cli.parse_args()
    print(json.dumps(compare(opt.source,opt.target),indent=2,allow_nan=False))
