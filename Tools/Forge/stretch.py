"""Use film-driven rehearsal extremes to redistribute joint strain on welded topology."""
import argparse,json,time
from pathlib import Path
import numpy as np
import scipy.sparse as sp
import pose
from export import load_clip

from motion_kernel import kernel
from production_checkpoint import pending

def prior_weights(joints, weights, count):
    """Expand four influences, including repeated slots from a repaired bind."""
    if (joints.shape!=weights.shape or joints.shape!=(len(joints),4)
        or not np.issubdtype(joints.dtype,np.integer) or np.any(joints<0)
        or np.any(joints>=count) or np.any(weights<0)):
        raise ValueError('Invalid anchor slots before stretch')
    prior=np.zeros((len(joints),count),dtype=np.float64)
    # The rig fitter pads with the first joint at zero weight. Fancy indexed
    # assignment would let a padding slot erase the real influence. Add each
    # slot exactly as linear blend skinning does, before choosing neighbours.
    np.add.at(prior,(np.arange(len(prior))[:,None],joints),weights)
    if not np.isfinite(prior).all() or np.any(prior<0) or np.any(abs(prior.sum(1)-1.)>.00015):
        raise ValueError('Invalid anchor weights before stretch')
    return prior


def refine(a,clips,strength=.038,write=False):
    start=time.monotonic()
    m=a.surface()
    source=a.folder/'anchors.npz'
    if source.exists():
        raw=np.load(source)
        if np.array_equal(raw['layout'],a.p) and len(raw['weights'])==len(m['v']):
            m['weights']=raw['weights']
            m['joints']=raw['joints']
        else:raise RuntimeError('Saved anchors do not match rest pose, rebind carefully')
    else:
        with pending(source) as f:
            np.savez_compressed(f,layout=a.p,weights=m['weights'],joints=m['joints'])
    p=m['v'].astype('d')
    v,ids,inv=np.unique(np.round(p,3),axis=0,return_index=True,return_inverse=True)
    inv=inv.flatten()
    # Preserve UV seams without allowing the two sides to deform independently.
    f=inv[m['f']]
    edges=np.unique(np.sort(np.vstack([f[:,[0,1]],f[:,[1,2]],f[:,[0,2]]]),axis=1),axis=0)
    edges=edges[edges[:,0]!=edges[:,1]]
    edges=np.ascontiguousarray(edges,'i4')
    n=len(v)
    prior=prior_weights(m['joints'][ids],m['weights'][ids],len(a.names))
    if a.kind in ['biped','quadruped','crawler']:
        # Pin the sole *before* minimizing strain, so the transition to the
        # ankle is smooth even when a very short metacarpal lies inside a boot.
        distal=['ankle','toe'] if a.kind=='biped' else ['front','back']
        if a.kind=='crawler':distal=['pad'+str(j) for j in range(a.aux['pairs'])]
        pad=np.array([i for i,nm in enumerate(a.names) if nm.rstrip('RL') in distal])
        nearest=pad[np.argmin(np.linalg.norm(v[:,None]-a.p[pad],axis=2),axis=1)]
        fixed=np.zeros_like(prior)
        fixed[:,pad]=prior[:,pad]
        fixed[np.arange(n),nearest]+=np.maximum(0.,1.-fixed.sum(1))
        amount=pose.ease((.065-v[:,2]/a.h)/.041)
        prior=pose.mix(prior,fixed,amount[:,None])
    A=sp.coo_matrix((np.ones(len(edges)),edges.T),shape=(n,n)).tocsr()
    A=A+A.T
    A=sp.diags(1./np.maximum(1.,A.sum(1).A.flatten()))@A
    region=prior
    for j in range(4):region=A@region
    joint=np.argsort(-(prior+.33*region),axis=1)[:,:4]
    q=np.take_along_axis(prior,joint,axis=1)
    q/=np.maximum(.00001,q.sum(1,keepdims=True))
    anchor=np.ones(n)
    if a.kind=='biped':
        # Preserve the measured boot soles and the rigid volume of the head.
        x,y,z=v.T
        anchor[z<a.h*.039]=222.
        anchor[z>a.at('head')[2]+.031*a.h]=18.
        for side,h in a.aux.get('handFans',{}).items():
            # The surface solver does not see the phalanges until bake.
            # Preserve ownership of the knuckles across the second cut.
            distal=prior[:,[a.index['palm'+side],a.index['wrist'+side]]].sum(1)
            anchor[distal>.87]=172.
        if 'backpack' in a.spec['prompt']:
            anchor[(x<-.094*a.h)&(z>a.h*.37)&(z<a.aux['shoulderZ'])]=6.
    if a.kind in ('quadruped','crawler'):anchor[v[:,2]<.038*a.h]=95.
    if a.kind=='ray' and a.spec.get('winged'):
        # Keep the toes stable while resolving tension around the
        # neck. Leave the wing membranes free to distribute the stroke.
        import cradle
        pins=cradle.pins(a)
        for k in pins:
            anchor[np.linalg.norm(v-p[k],axis=1)<a.size[1]*.012]=100.
        h=a.index['head']
        anchor[prior[:,h]>.985]=12.
    if a.kind=='radial':
        r=np.hypot(v[:,0],v[:,1])
        anchor[v[:,2]>.421*a.h]=12.
        anchor[(r<.37*a.h)&(v[:,2]<.29*a.h)]=.52
        if 'sightline' in a.aux:
            import webbing
            anchor=np.maximum(anchor,20.*webbing.collar(a,v))
    # Retain extremes of the actual solve and the constraints from the grasp library.
    rows=[]
    for clip in clips:
        count=max(3,min(10,74//max(1,len(clips))))
        rows.extend(clip.poses[i] for i in np.linspace(0,len(clip.poses)-1,count).astype(int))
    rows.extend(pose.sample(a,t,g=g,aim=.67) for g,t in enumerate([.25,.4,.6,.33,.16]))
    rows.extend(pose.sample(a,t,speed=2) for t in [.0,.27,.57,.79])
    p=np.stack([r.p for r in rows])
    r=np.stack([r.r for r in rows])
    trs=p-np.einsum('tbij,bj->tbi',r,a.p)
    X=np.concatenate([r,trs[:,:,:,None]],axis=-1)
    joint=np.ascontiguousarray(joint,'i4')
    q=np.ascontiguousarray(q,'d')
    v=np.ascontiguousarray(v,'d')
    X=np.ascontiguousarray(X,'d')
    args=[v,edges,X,joint,q,anchor]
    delta=kernel()(n,len(edges),len(X),len(a.names),*[x.ctypes.data for x in args],a.h/160.,strength)
    assert (q>=0).all() and np.max(abs(q.sum(1)-1.))<1.e-4
    q[q<.002]=0
    q/=q.sum(1,keepdims=True)
    order=np.argsort(-q,axis=1)
    m['weights']=np.take_along_axis(q,order,axis=1)[inv].astype('f')
    m['joints']=np.take_along_axis(joint,order,axis=1)[inv].astype('u1')
    if a.kind=='radial':
        import distal
        repaired=distal.follow(a,m)
        if repaired:print('Distal curl',repaired,flush=True)
    if a.kind=='biped':
        import deltoid
        deltoid.seam(a,m)
    if 'hinges' in a.aux.get('torso',{}):
        import armour
        armour.hold(a,m)
    if write:
        with pending(a.folder/'surface.npz') as data:
            np.savez(data,**m)
            (a.folder/'body.bin').unlink(missing_ok=True)
    print(a.folder,n,len(edges),'sampled frames',len(rows),'final change',round(delta,5),'elapsed',round(time.monotonic()-start,2),flush=True)

def main():
    ap=argparse.ArgumentParser()
    ap.add_argument('roles',nargs='+')
    ap.add_argument('--strength',type=float,default=.038)
    ap.add_argument('--write',action='store_true')
    ap.add_argument('--actions',nargs='+')
    args=ap.parse_args()
    from inspect_motion import stretch
    for k in args.roles:
        a=pose.Actor(json.loads((Path('assets')/k/'creature.json').read_text())['bind'])
        folder=Path('runs')/k/'cut'
        clips=[load_clip(a,folder,n) for n in (args.actions or sorted(p.stem for p in folder.glob('*.json')))]
        refine(a,clips,args.strength,args.write)
        for c in clips[:5]:print(c.name,stretch(a,*c.matrices()),flush=True)
if __name__=='__main__':main()
