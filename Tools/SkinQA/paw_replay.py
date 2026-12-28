"""Isolate the ground approach of the synthetic bulldog on its recorded SMG carry.

Replay one existing clip against both verified bind surfaces with the old
and current swing filters. The original and the new package stay read only.
"""
import argparse
from contextlib import chdir
import json
import os
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory
from unittest.mock import patch

import numpy as np

HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE),str(HERE.parent/'Forge'),str(HERE.parent/'Art')]
import beats
import cut
import finish_compare
import paws
import pose
import timing
from production_checkpoint import digest
from repairs import read,verified


NAME='carry_smg'


def stages(clip):
    """One quarter stride up to the first planted frame, plus a planted control."""
    points,_=clip.matrices()
    n=len(points)
    foot=clip.actor.index['frontL']
    p=points[:,foot]
    c=clip.meta['contact']
    lock=np.abs(timing.periodic_delta(np.arange(n)/n-c['frontL']))<=c['duty']['frontL']*.5
    touchdown,=np.flatnonzero(lock&~np.roll(lock,1))
    times=np.arange(touchdown-n//4,touchdown+2)%n
    travel=np.diff(p[times],axis=0)
    hz=n/clip.duration
    velocity=(travel+np.array(c['forward'])*clip.stride/n)*(hz/60.)
    steps=np.linalg.norm(velocity,axis=1)
    acceleration=np.linalg.norm(np.diff(velocity,axis=0),axis=1)*hz/60.
    if not np.isfinite(points).all() or not np.isfinite(acceleration).all():
        raise ValueError('Nonfinite motion')
    return dict(touchdown=int(touchdown),planted_frames=int(lock.sum()),
                peak_world_cm_per_60hz_step=round(float(steps.max()),4),
                peak_accel_cm_per_60hz_step2=round(float(acceleration.max()),4),
                mean_accel_cm_per_60hz_step2=round(float(acceleration.mean()),4),
                local_fore_aft_cm=round(float(abs(travel[1:-2,0]).sum()),4)),lock


def compare(original,current,sources):
    first,cues,_=finish_compare.reviewed(original,'bulldog')
    _,others,_=finish_compare.reviewed(current,'bulldog')
    key=read(original/'request.json')['id']
    if cues!=others or first['revision']!=75:raise ValueError('Expected original synthetic recordings')
    take=Path('runs')/key
    file=take/'clips'/NAME/'fit.json'
    if (cues[NAME]!=(NAME,read(file)['film']) or digest(take/'films'/(NAME+'.mp4'))!=cues[NAME][1]
            or read(file)['reader']!=read(Path('tracking.json'))['model']):
        raise ValueError('Unexpected motion source')
    old=finish_compare.decode(original,key)
    new=finish_compare.decode(current,key)
    poses=np.load(take/'cut'/(NAME+'.npz'),allow_pickle=False)['positions']
    count,base=poses.shape[:2]
    if count!=64 or old[0]!=new[0]:raise ValueError('Unexpected frames or skeleton')
    clips=[]
    for folder in sources:
        actor,_=verified(folder,'bulldog')
        if actor['id']!=key:raise ValueError('Unexpected actor')
        bind=folder/'Binds/Local'/key
        rig=pose.Actor(bind)
        if [b[0] for b in old[0]][:base]!=rig.names:raise ValueError('Unexpected joint order')
        def solve():
            result,=cut.edit(timing.Take(key,rig,NAME))
            return result
        with patch.object(paws,'swing_smoothing',return_value=1.79):
            left=solve()
        right=solve()
        clips.append((left,right))
    a,b=clips[0]
    p,r=a.matrices()
    q,t=b.matrices()
    before,support=stages(a)
    after,landing=stages(b)
    if not np.array_equal(support,landing) or not (a.stride==b.stride and a.duration==b.duration):
        raise ValueError('Changed timing or plant')
    def peak(x,y):return float(np.linalg.norm(x-y,axis=-1).max())
    foot=a.actor.index['frontL']
    change=np.linalg.norm(p[:,foot]-q[:,foot],axis=1)
    spread=max(peak(x.matrices()[0],y.matrices()[0]) for x,y in zip(*clips))
    old_fit=peak(p,poses)
    packet_error=[]
    for (bones,_,tracks),points in ((old,p),(new,q)):
        pos,_,_=beats.unpack(bones,tracks[NAME])
        packet_error.append(peak(points,pos[:count,:base]))
    if (spread>1.e-4 or old_fit>1.e-4 or max(packet_error)>.025 or
            change[support].max()>1.e-5 or not np.allclose(r[support,foot],t[support,foot]) or
            after['peak_accel_cm_per_60hz_step2']>=before['peak_accel_cm_per_60hz_step2']):
        raise ValueError('Unexplained motion difference')
    for row,package in ((before,original),(after,current)):
        tracks=read(package/'Export'/(key+'.motion.json'))
        row['integrated_slide_cm']=tracks[NAME]['footing']['frontL']['integrated_slide_cm']
    hz=count/a.duration
    return dict(steps=count,rate_hz=round(hz,4),stride_cm=a.stride,new_films=0,
                changed_setting_before=1.79,changed_setting_after=paws.swing_smoothing(hz,True),
                before=before,after=after,source_max_error_cm=round(old_fit,7),
                bind_difference_cm=round(spread,7),packed_max_error_cm=[round(k,5) for k in packet_error],
                largest_paw_shift_cm=round(float(change.max()),5),frame=int(change.argmax()),
                planted_max_error_cm=round(float(change[support].max()),7))


def main():
    if not __debug__:raise ValueError('Enable packet checks')
    os.umask(0o077)
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('original',type=Path,help='Verified original package directory')
    cli.add_argument('current',type=Path,help='Verified finish_sweep package directory')
    cli.add_argument('source',type=Path,help='Original bind and the private recorded take')
    cli.add_argument('replay',type=Path,help='Bind used in the CPU replay')
    args=cli.parse_args()
    original,current,source,replay=[p.resolve(strict=True) for p in
                                    (args.original,args.current,args.source,args.replay)]
    actor,_=verified(source,'bulldog')
    run=Path('runs')/actor['id']
    with TemporaryDirectory() as temp,chdir(temp):
        for name in ('assets','Binds',run/'ref'):
            shutil.copytree(source/name,name)
        for file in [Path('tracking.json'),run/'cues'/(NAME+'.json'),run/'cut'/(NAME+'.npz'),
                     run/'films'/(NAME+'.json'),run/'films'/(NAME+'.mp4'),
                     *(run/'clips'/NAME/k for k in ('fit.json','fit.npz','det.npz','prop.npz'))]:
            file.parent.mkdir(exist_ok=True,parents=True)
            shutil.copyfile(source/file,file)
        result=compare(original,current,[source,replay])
    print(json.dumps(result,indent=2,allow_nan=False))


if __name__=='__main__':main()
