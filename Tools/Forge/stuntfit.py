"""Fit the driver's, ledge and slide performances on Sabin, using the same two-view solver.

The three studied performances are small additive takes. They never replace
the actor's base body tracks. This lets a server change the ledge height or
seat transform without detaching the actor's hands, feet or tentacles.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import os
import sys

import numpy as np
from scipy.ndimage import gaussian_filter1d as smooth
from scipy.spatial.transform import Rotation

from stunts import TAKES

N=61
MOVES=('skid','clamber','steer')

def digest(file):
    with file.open('rb') as stream:return hashlib.file_digest(stream,'sha256').hexdigest()

def read(file):return json.loads(file.read_text())

def fit_one(role,name):
    import fit
    root=Path('runs')/role
    movie=root/'films'/(name+'.mp4')
    src=root/'clips'/name
    record=src/'fit.json'
    fp=digest(movie)
    with np.load(src/'det.npz',allow_pickle=False) as det:
        reader=str(det['reader'])
        if str(det['film'])!=fp or det['front_uv'].shape[0]<64:raise ValueError('Missing action footage for '+name)
        observations=int(len(det['front_uv']))
    if not record.is_file() or not (src/'fit.npz').is_file() or (read(record)['film'],read(record)['reader'])!=(fp,reader):
        fit.run((role,name,False,420,1.,False))
    audit=read(record)
    if audit['film']!=fp or audit['reader']!=reader:raise ValueError('Stale action solve')
    return dict(shot=name,frames=observations,film=fp,reader=reader,solve=digest(src/'fit.npz'),
                cue=digest(root/'cues'/(name+'.json')),error=audit['error'])

def bounded(v,limit):
    return v*np.minimum(1.,limit/np.maximum(np.linalg.norm(v,axis=-1,keepdims=True),1.e-8))

def phase(actor,src,name):
    with np.load(src/'fit.npz',allow_pickle=False) as f:
        pos,rot=f['positions'],f['rotations']
        score=f['weights']
    count,joints=pos.shape[:2]
    if count<64 or not np.isfinite(pos).all() or not np.isfinite(rot).all():
        raise ValueError('Invalid stunt take '+name)
    local=np.einsum('tnji,tnjk->tnik',rot[:,actor.parent],rot)
    local[:,0]=rot[:,0]
    # Find neutral independently in the two cameras, then measure departure
    # from that pose. Clip rotation vectors, never individual quaternion axes.
    ref=Rotation.from_matrix(np.mean(local[:4],axis=0)).as_matrix()
    raw=np.einsum('nji,tnjk->tnik',ref,local)
    v=Rotation.from_matrix(raw.reshape(-1,3,3)).as_rotvec().reshape(count,joints,3)
    # Some poses fold over 180 degrees once under occlusion. Preserve only
    # the part of an arc both neighboring observations can support.
    v=smooth(bounded(v,1.24),2.25,axis=0,mode='nearest')
    root=(pos[:,0]-np.mean(pos[:4,0],axis=0))/actor.h
    root=smooth(bounded(root,.49),2.4,axis=0,mode='nearest')
    # Moment of greatest motion relative to the rest plate. Use the full
    # shape, so a large tail wave need not occur on a guessed camera frame.
    dst=pos-pos[:,:1]
    radius=np.quantile(np.linalg.norm(dst-np.mean(dst[:4],axis=0),axis=2),.84,axis=1)
    energy=smooth(radius/actor.h+.46*np.linalg.norm(root,axis=1),3.25)
    fraction=float(energy.max())
    mid=np.argmax(energy[8:-8])+8
    usable=np.flatnonzero(energy>max(.017,fraction*.235))
    if len(usable)>5:left,right=usable[0],usable[-1]
    else:left,right=4,count-5
    start=max(0,min(left-5,mid-20))
    end=min(count-1,max(right+6,mid+20))
    t=np.linspace(0,1,N)
    if name=='steer':
        # The wheel is an aiming constraint, so cycle only the seated part.
        start=max(0,min(start+11,mid-8))
        end=min(count-1,max(end-10,mid+10))
        x=np.linspace(start,end,N)
        # Ping-pong a complete pass through the steered pose. End velocity
        # falls smoothly to zero and there is no jump back to the ref plate.
        x=start+(end-start)*(.5-.5*np.cos(t*2.*np.pi))
        fade=1.
    else:
        x=np.interp(t,[0,.42 if name=='clamber' else .52,1],[start,mid,end])
        fade=np.sin(.5*np.pi*np.clip(np.minimum(t,1.-t)*6.,0,1))**2
    def sample(data):
        a=np.floor(x).astype(int);b=np.minimum(a+1,count-1)
        y=data[a]+(data[b]-data[a])*(x-a).reshape((-1,)+(1,)*(data.ndim-1))
        return y*np.broadcast_to(fade,(N,)).reshape((-1,)+(1,)*(data.ndim-1))
    # Preserve the gesture while taking out brief detector reversals. Choose
    # the smoothing support per joint. A noisy claw shouldn't slow the torso.
    def polish(values,limit):
        a=values.reshape(N,-1,3)
        original=a.copy()
        for spread in (1.24,1.75,2.4,3.6,5.4,7.8):
            change=np.diff(a,axis=0)
            jitter=np.linalg.norm(np.diff(change,axis=0),axis=2).max(axis=0)
            rate=np.linalg.norm(change,axis=2).max(axis=0)
            bad=(rate>limit)|(jitter>limit*.36)
            if not np.any(bad):break
            if name=='steer':
                cycle=smooth(original[:-1,bad],spread,axis=0,mode='wrap')
                a[:-1,bad]=cycle
                a[-1,bad]=cycle[0]
            else:
                filtered=smooth(original[:,bad],spread,axis=0,mode='nearest')
                a[:,bad]=filtered*np.sin(.5*np.pi*np.clip(np.minimum(t,1.-t)*6.,0.,1.))[:,None,None]**2
        return a.reshape(values.shape)
    vec=polish(sample(v),.26 if name=='steer' else .155)
    motion=polish(sample(root),.047 if name=='steer' else .036)
    # Retain motion timing from small actions without amplifying uncertain
    # landmarks. Unreal uses rig-specific IK to put the endpoints on the car.
    vstep=float(np.max(np.linalg.norm(np.diff(vec,axis=0),axis=-1)))
    if vstep>.32 or not np.isfinite(vec).all():raise ValueError("Action step outside interpolation limit")
    q=Rotation.from_rotvec(vec.reshape(-1,3)).as_quat().reshape(N,joints,4)
    out=np.empty((N,3+joints*4),dtype='<i2')
    out[:,:3]=np.round(motion*32767.)
    out[:,3:]=np.round(q.reshape(N,-1)*32767.)
    return out.tobytes(),dict(window=[int(start),int(mid),int(end)],energy=round(fraction,5),
        support=round(float(np.mean(score)),6),maxStep=round(vstep,5),channels=joints)

def solve(role,target,source=None,alias=None):
    import pose
    actor=pose.Actor(read(Path('assets')/role/'creature.json')['bind'])
    if len(actor.names)>256:raise ValueError('Too many joints')
    buf=bytearray(b'MOV1'+struct.pack('<ii',len(actor.names),N))
    for key in actor.names:
        code=key.encode('utf8')
        buf.extend(struct.pack('<i',len(code))+code)
    receipt=dict(role=role,skin=alias or role,rig=actor.kind,source=source,takes={})
    for name in TAKES:
        row=fit_one(role,name)
        raw,details=phase(actor,Path('runs')/role/'clips'/name,name)
        buf.extend(raw)
        receipt['takes'][name]=dict(row,**details)
    target.mkdir(parents=True,exist_ok=True)
    file=target/((alias or role)+'.pnv')
    file.with_suffix('.tmp').write_bytes(buf)
    file.with_suffix('.tmp').replace(file)
    receipt.update(sha256=digest(file),bytes=file.stat().st_size)
    file.with_suffix('.json').write_text(json.dumps(receipt,indent=2)+'\n')
    return receipt

def track(role):
    import process,subprocess
    read_path=Path('runs')/role/'clips'
    if any(not (read_path/n/'det.npz').exists() for n in TAKES):
        if process.free_vram()<18000:raise RuntimeError('Waiting for memory to read extra actions')
        env=dict(process.ENV,PYTHONPATH=str(process.CAP))
        subprocess.run([process.AM,'-u',Path(process.HERE)/'track.py',role,'--actions',*TAKES],env=env,check=True)

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('roles',nargs='*')
    parser.add_argument('--study',type=Path)
    parser.add_argument('--target',type=Path,default=Path('Stunts'))
    parser.add_argument('--track',action='store_true')
    args=parser.parse_args()
    if args.study:
        for line in args.study.read_text().splitlines():
            name,key,kind,source=line.split()
            if args.roles and name not in args.roles:continue
            if all((Path('runs')/key/'clips'/n/'det.npz').is_file() for n in TAKES):
                solve(key,args.target,source,name)
    else:
        for key in args.roles:
            if args.track:track(key)
            solve(key,args.target)
