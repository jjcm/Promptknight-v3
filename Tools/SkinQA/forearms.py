"""Check each free claw against the ground and its own side after compression."""
from types import SimpleNamespace
import numpy as np


def measure(bones,tracks,mesh,*,face=False):
    from scipy.spatial import cKDTree
    import beats
    import inspect_motion
    names=[b[0] for b in bones]
    if (len(bones)!=22 or len(tracks)!=51 or
            len([x for x in names if x.startswith('pad')])!=4):
        raise ValueError('Use the four-foot crawler')
    body=dict(mesh,v=mesh['points'],weights=mesh['weights'].astype('f'))
    a=SimpleNamespace(surface=lambda:body,p=np.asarray([b[2] for b in bones]))
    weight=lambda chain:np.sum(mesh['weights']*np.isin(mesh['joints'],chain),axis=1)
    face_ids=np.flatnonzero(weight([names.index('chest'),names.index('head')])>.86)
    arms={}
    for side in 'RL':
        chain=[names.index(x+side) for x in ('clawBase','clawElbow','claw')]
        distal=(weight(chain)>.92)&np.isin(mesh['joints'][:,0],chain[1:])
        arms[side]=(chain,np.flatnonzero(weight(chain)>.5),np.flatnonzero(distal))
        if not len(arms[side][1]) or (face and not len(arms[side][2])):
            raise ValueError('Unweighted claw')
    if face and not len(face_ids):raise ValueError('Unweighted skull')
    summary={}
    for name,track in sorted(tracks.items()):
        f,r,hz=beats.unpack(bones,track)
        length=len(track[3])
        f,r=f[:length],r[:length]
        if face and name=='swap':
            skull=inspect_motion.vertices(a,f,r,face_ids)
            surface=[cKDTree(cloud) for cloud in skull]
        row={}
        for s,sign in [('R',1.),('L',-1.)]:
            chain,ids,tips=arms[s]
            points=inspect_motion.vertices(a,f,r,ids)
            lateral=sign*np.einsum('tj,tj->t',r[:,0,:,1],f[:,chain[-1]]-f[:,0])
            low=points[:,:,2].min(axis=1)
            if not np.isfinite(lateral).all() or not np.isfinite(low).all():
                raise ValueError('Non-finite claw projection')
            side=dict(floor_cm=round(float(low.min()),4),under_floor=int((low<-.06).sum()),
                      spread_cm=round(float(lateral.min()),4),crossed=int((lateral<0.).sum()))
            if face and name=='swap':
                claw=inspect_motion.vertices(a,f,r,tips)
                gap=min(tree.query(group,k=1)[0].min() for tree,group in zip(surface,claw))
                side['nearest_face_cm']=round(float(gap),4)
            row[s]=side
        summary[name]=dict(frames=length,arms=row)
    return summary


def summarize(actions):
    if not actions:raise ValueError('No forearm actions')
    arms=[row for data in actions.values() for row in data['arms'].values()]
    if len(arms)!=2*len(actions):raise ValueError('Missing forearm')
    return dict(tracks=len(actions),arm_frames=2*sum(data['frames'] for data in actions.values()),
                under_floor=sum(a['under_floor'] for a in arms),
                crossed=sum(a['crossed'] for a in arms),
                lowest_cm=min(a['floor_cm'] for a in arms),
                narrowest_cm=min(a['spread_cm'] for a in arms))
