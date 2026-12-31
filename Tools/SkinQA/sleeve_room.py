"""Reconstruct a support arm against the *posed* torso, independently of the IK.

From the project root, capture -NightCheck -NightReach -NightArmPath -NightHz=30
for a set of bundled humanoids, once per binary. Pass the two Saved/QA folders
to this script in chronological order. No player bundles or network access.
"""
from argparse import ArgumentParser
import json
from pathlib import Path
import sys

import numpy as np
from scipy.spatial.transform import Rotation

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'Tools'/'Art'))
import night_bundle


def directions(n=62):
    # Deliberately different from the rig's forward-facing rest-pose planes.
    i=np.arange(n)
    theta=np.pi*(3-np.sqrt(5))*i
    z=-1+2*(i+.5)/n
    r=np.sqrt(1-z*z)
    return np.stack((np.cos(theta)*r,np.sin(theta)*r,z),axis=1)


NORMALS=directions()


class Actor:
    def __init__(self,name):
        self.mesh={}
        path=ROOT/'Content'/'Wardrobe'/(name+'.pns')
        _,_,bones,*_=night_bundle.bundle(path,mesh=self.mesh)
        self.index={b[0]:i for i,b in enumerate(bones)}
        self.rest=np.stack([b[2] for b in bones])
        points=self.mesh['points']
        trunk=[self.index[label] for label in ('chest','waist','pelvis','neck') if label in self.index]
        weight=(self.mesh['weights']*np.isin(self.mesh['joints'],trunk)).sum(axis=1)
        body=np.flatnonzero((weight>.81)&(points[:,2]>self.rest[self.index['pelvis'],2]-3)&
                             (points[:,2]<self.rest[self.index['neck'],2]+1))
        ids=body[np.unique((points[body]/1.45).round().astype(int),axis=0,return_index=True)[1]]
        if len(ids)<100:
            raise ValueError('Insufficient torso samples for '+name)
        if len(ids)>1300:
            ids=ids[np.random.default_rng(374).choice(len(ids),1300,replace=False)]
        self.sites=points[ids]
        self.links=self.mesh['joints'][ids].T
        self.weights=self.mesh['weights'][ids].T

    def record(self,path,hz):
        data=np.fromfile(path,'<f4')
        if data.size!=12*hz*(11+7*len(self.rest)) or not np.isfinite(data).all():
            raise ValueError('Incomplete or invalid trace '+path.name)
        data=data.reshape(12*hz,-1)
        bones=data[:,11:].reshape(len(data),-1,7)
        rot=Rotation.from_quat(bones[:,:,3:].reshape(-1,4)).as_matrix().reshape(len(data),-1,3,3)
        return data[:,:11],bones[:,:,:3],rot

    def gaps(self,positions,rotations):
        chest=self.index['chest']
        # Face the entire capture forward, keeping all spine and hip articulation.
        facing=rotations[:,chest].transpose(0,2,1)
        p=np.einsum('txy,tby->tbx',facing,positions-positions[:,chest,None])
        r=facing[:,None]@rotations
        e,w=(p[:,self.index[name]] for name in ('elbowL','wristL'))
        arm=e[:,None]+(w-e)[:,None]*np.array([0,.17,.34,.51,.68,.85,1.])[None,:,None]
        offset=p-np.einsum('tbxy,by->tbx',r,self.rest)
        out=[]
        for first in range(0,len(p),48):
            part=slice(first,first+48)
            posed=np.zeros((len(p[part]),len(self.sites),3))
            for joints,weights in zip(self.links,self.weights):
                moved=np.einsum('tnxy,ny->tnx',r[part,joints],self.sites)+offset[part,joints]
                posed+=moved*weights[None,:,None]
            # Trim three outlying points per direction, then get signed clearance
            # of the worst of seven points on the forearm centreline. This is a
            # proxy for deep crossings, not a sleeve-triangle collision test.
            surface=posed@NORMALS.T
            planes=np.partition(surface,-4,axis=1)[:,-4]
            out.append((arm[part]@NORMALS.T-planes[:,None]).max(axis=2).min(axis=1))
        return np.concatenate(out)


def stats(x):
    return dict(frames=int(x.size),below_minus_1cm=int((x<-1).sum()),
                below_minus_3cm=int((x<-3).sum()),minimum_cm=round(float(x.min()),3))


def compare(root,changed,hz=30,profile=0):
    # Reject lost fixtures, rates, malformed frames or mismatches across a pair.
    pattern=f'arm-*-{profile}-*-{hz}.f32'
    files={p.name for p in root.glob(pattern)}
    if not files or files!={p.name for p in changed.glob(pattern)}:
        raise ValueError('Capture the same cast and rate in both builds')
    names=sorted({key.split('-')[1] for key in files})
    if files!={f'arm-{name}-{profile}-{gun}-{hz}.f32' for name in names for gun in range(5)}:
        raise ValueError('Expected all five weapon classes')
    rows=[]
    for name in names:
        actor=Actor(name)
        for gun in range(5):
            path=f'arm-{name}-{profile}-{gun}-{hz}.f32'
            a,p,r=actor.record(root/path,hz)
            b,q,t=actor.record(changed/path,hz)
            if not np.array_equal(a[:,[0,1,3]],b[:,[0,1,3]]):
                raise ValueError('Weapon, release or size changed in '+path)
            if np.any(b[:,2]>.01) or not np.array_equal(a[:,4:11],b[:,4:11]):
                raise ValueError('Grip error or shifted weapon in '+path)
            wrist=actor.index['wristL']
            err=np.linalg.norm(p[:,wrist]-q[:,wrist],axis=1)
            rows.append(np.column_stack((a[:,1],actor.gaps(p,r),actor.gaps(q,t),err,b[:,2])))
    data=np.vstack(rows)
    held=data[:,0]<.12
    if not held.any() or held.all():
        raise ValueError('Use a rehearsal with both a held grip and a free hand')
    if data[held,3].max()>.01:
        raise ValueError('Support wrist moved off the weapon')
    out=dict(cast=len(names),weapons=5,hz=hz,profile=profile,frames=len(data),
             unchanged_weapon_pose=True,max_held_wrist_delta_cm=round(float(data[held,3].max()),7),
             max_grip_error_cm=round(float(data[:,4].max()),7))
    for label,mask in [('held',held),('released',~held)]:
        out[label]=dict(before=stats(data[mask,1]),after=stats(data[mask,2]))
    return out


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('before',type=Path)
    parser.add_argument('after',type=Path)
    parser.add_argument('--hz',type=int,default=30)
    parser.add_argument('--profile',type=int,default=0)
    args=parser.parse_args()
    print(json.dumps(compare(args.before,args.after,args.hz,args.profile),indent=2))


if __name__=='__main__':
    main()
