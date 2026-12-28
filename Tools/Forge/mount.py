"""Solve harness clearance against the skinned animal and moving equipment.

Each plane is expressed as a displacement along the bracket's outward
axis. Minimising that displacement permits the butt of a rifle to follow
the back of a curved shell, even when pitched. The body, head, tail,
and outboard fins get their own planes. The connecting arm stays attached.
"""
from pathlib import Path
import argparse,json
from functools import lru_cache
import numpy as np
from scipy.spatial import ConvexHull
import inspect_motion,feet,mechanism,pose

def sets(a):
    table={}
    for i,n in enumerate(a.names):
        label=0
        if n=='head' or n.startswith('ear'):label=1
        if n.startswith('tail'):label=2
        if n.startswith('fin'):label=3+int(n[3]=='R')
        if a.kind=='serpent' and n in ('rise0','pelvis','chest'):label=5
        table.setdefault(label,[]).append(i)
    return table

def basis(a):
    index=a.index['neck'] if a.kind=='serpent' else a.index['chest'] if a.kind=='quadruped' else 0
    lateral=a.kind not in ('crawler','ray')
    forward=np.array([1,0,0])
    across=np.array([0,0,1]) if lateral else np.array([0,1,0])
    away=np.array([0,1,0]) if lateral else np.array([0,0,-1 if a.kind=='ray' else 1])
    if 'sockets' in a.aux.get('claws',{}):
        forward,away=away,forward
    directions=[away]
    for radius,n in ((.34,8),(.801,12),(1.62,12),(3.6,8)):
        for t in np.arange(n)*(2*np.pi/n):
            directions.append(away+radius*(np.cos(t)*forward+np.sin(t)*across))
    return index,np.array(directions)

def supports(a):
    if hasattr(a,'_plates'):return a._plates
    m=a.surface()
    base,n=basis(a)
    x=m['v']
    parts=[]
    for region,bones in sets(a).items():
        query=np.nonzero(np.isin(m['joints'][:,0],bones))[0]
        if not len(query):continue
        # Keep extremal points for a range of potential body attitudes,
        # including the directions that face the tip of a long barrel.
        extra=np.vstack((n,-n,np.eye(3),-np.eye(3)))
        pts=set()
        for b in bones:
            own=query[m['joints'][query,0]==b]
            if len(own):
                pts.update(own[np.argmax(x[own]@extra.T,axis=0)])
        if pts:parts.append((region,np.sort(list(pts))))
    a._plates=base,n,parts
    return a._plates

@lru_cache(None)
def hull(g):
    import arsenal
    pts=[]
    for i in range(3):
        m=arsenal.moving_part(g,i)['v']
        v=m[ConvexHull(m).vertices]
        pts.append(v)
        if i:pts.append(v+mechanism.TRAVEL[g,i-1])
    v=np.vstack(pts)
    return v[ConvexHull(v).vertices]

def solve(clip,margin=1.78,dense=False):
    a=clip.actor
    base,n,parts=supports(a)
    P,Q=clip.matrices()
    points=np.stack([p.weapon for p in clip.poses])
    rot=np.stack([p.weaponR for p in clip.poses])
    scale=np.array([p.weaponS for p in clip.poses])
    axes=n@Q[:,base].transpose(0,2,1)
    gauge=axes@rot
    # One continuous hull encloses the complete cell and slide trajectory.
    bound=(gauge@hull(clip.gun).T).min(2)*scale[:,None]
    top=np.linalg.norm(n,axis=1)*margin
    outside=axes[:,0]
    values={}
    for region,idx in parts:
        proj=inspect_motion.vertices(a,P,Q,idx)-points[:,None,:]
        wall=(axes@proj.transpose(0,2,1)).max(2)
        needed=wall+top-bound
        values[region]=needed.min(1)
    demand=np.maximum(0.,np.max(list(values.values()),axis=0))
    return demand,outside,values

def clear(clip):
    if clip.gun<0:return
    if clip.actor.kind in ('biped','radial'):return
    if clip.actor.kind=='ray' and 'cradle' not in clip.meta:
        import cradle
        cradle.align(clip)
    elif 'bracket' in clip.meta:return
    demand,axis,values=solve(clip)
    delta=-feet.smoother_min(-demand,max(1.35,.061*len(demand)/clip.duration),clip.loop)
    for i,p in enumerate(clip.poses):
        p.weapon=p.weapon+delta[i]*axis[i]
    if clip.actor.kind=='ray':
        points=hull(clip.gun)
        low=np.array([p.weapon[2]+p.weaponS*(points@p.weaponR[2]).min() for p in clip.poses])
        lift=-feet.smoother_min(np.minimum(0.,low-4.4),max(1.5,.12*len(demand)/clip.duration),clip.loop)
        for p,h in zip(clip.poses,lift):
            p.p[:,2]+=h
            p.weapon[2]+=h
        clip.meta['bracket_lift_cm']=round(float(lift.max()),4)
    clip.meta['bracket']=dict(max_cm=round(float(delta.max()),4),
        avg_cm=round(float(delta.mean()),4),worst={str(k):round(float(v.max()),4) for k,v in values.items()})

def adjust(key,folder,write,detail):
    import export
    a=pose.Actor(json.loads((Path('assets')/key/'creature.json').read_text())['bind'])
    root=Path('runs')/key/folder
    edits={}
    for src in sorted(root.glob('*.npz')):
        motion=export.load_clip(a,root,src.stem)
        if motion.gun<0:continue
        clear(motion)
        if 'bracket' not in motion.meta:continue
        result=edits[src.stem]=motion.meta['bracket']
        if detail:print(src.stem,result,flush=True)
        if write:motion.store(root)
    if edits:
        worst=max(edits,key=lambda i:edits[i]['max_cm'])
        print(key,a.kind,worst,edits[worst],round(np.mean([x['avg_cm'] for x in edits.values()]),2),flush=True)
        if write:(root.parent/(folder+'_mount.json')).write_text(json.dumps(edits,indent=2))

if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('roles',nargs='+')
    ap.add_argument('--stage',default='cut')
    ap.add_argument('--detail',action='store_true')
    ap.add_argument('--write',action='store_true')
    args=ap.parse_args()
    for key in args.roles:adjust(key,args.stage,args.write,args.detail)
