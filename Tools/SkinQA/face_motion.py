"""Offline visibility through the main motion library with the eyelids open.

The ordinary export checks rest, idle, run, jump and aim. For a harder test
choose three distinct frames per clip from the actual decoded kinematics.
This is a geometric probe, independent of pupil colour and the moving prop.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import sys
from types import SimpleNamespace

import numpy as np

HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE),str(HERE.parent/'Forge'),str(HERE.parent/'Art')]
from repairs import read,verified
from production_quality import TRACKS
from night_bundle import bundle
from eye_visibility import playback,camera
import beats
import report
import study


def choices(p,r,head,parent,centers,axis):
    """High whole-body flex, high head deflection, nearest projected joint."""
    n=len(p)
    if n<6 or not np.isfinite(p).all() or not np.isfinite(r).all():
        raise ValueError('Missing or malformed frame series')
    if not 0<=parent<len(p[0]) or not 0<=head<len(p[0]):
        raise ValueError('Expected a linked head')
    # Bring all joints into head coordinates then into the rest eye view.
    eye=(p-p[:,head:head+1])@(r[:,head]@axis)
    x=eye[:,None,:,:]-(centers@axis)[None,:,None,:]
    d=np.sum(x[...,:2]**2,axis=-1)+np.minimum(x[...,2],0.)**2
    d[:,:,[head,parent]]=np.inf
    nearest=-d.min(axis=(1,2))
    swing=np.sum((r[:,head]-r[:,parent])**2,axis=(1,2))
    bend=np.sum((r-np.eye(3))**2,axis=(1,2,3))
    chosen=[]
    for metric in (bend,swing,nearest):
        available=np.ones(n,dtype=bool)
        for t in chosen:available&=abs(t-np.arange(n))>=max(n//10,1)
        if not np.any(available):raise ValueError('Missing distinct pose')
        if not np.isfinite(metric[available]).all():raise ValueError('Invalid frame selection')
        # A fully static joint still gets a separate sample.
        if np.ptp(metric[available])<1.e-10:
            candidates=np.flatnonzero(available)
            i=candidates[len(candidates)//2]
        else:i=np.argmax(np.where(available,metric,-np.inf))
        chosen.append(int(i))
    return chosen


def evidence(folder,actor,port,rest,head,p,r,track,index):
    """Frame the same open apertures and skin through three head-relative views."""
    import cv2
    import eyeview
    from eye_visibility import positions
    import pose
    from production_checkpoint import pending
    import studio

    surface=port['surface']
    model=SimpleNamespace(surface=lambda:surface,p=rest)
    meshes=[pose.Actor.deform(model,SimpleNamespace(p=p,r=r))]
    eyes=port['eyes']
    for i,eye in enumerate(eyes):
        raw={'profile':port['profile'],'pts'+str(i):eye['lid'],'tb'+str(i):eye['tb']}
        patch=eyeview.surface(actor,raw,i,res=192)
        joints=np.column_stack((np.full(len(patch['v']),head),eye['joints'].ravel()))
        wt=eye['weights'].ravel()
        points=positions(rest,p,r,patch['v'],joints,np.column_stack((1.-wt,wt)))
        meshes.append(dict(patch,v=points,n=patch['n']@r[head].T))
    centers=np.stack([m['v'].mean(0) for m in meshes[1:]])
    origin=centers.mean(0)
    scale=max(.28*np.ptp(surface['v'],axis=0).max(),np.linalg.norm(centers[1]-centers[0])*5.)
    axis=r[head]@camera(eyes)
    tiles=[]
    for angle in np.radians((0.,-52.,52.)):
        c,s=np.cos(angle),np.sin(angle)
        frame=axis@np.array([[c,0,-s],[0,1,0],[s,0,c]])
        buffer=None
        for m in meshes:buffer=studio.project(m,384,320,frame,scale/384.,160.,origin,buffer=buffer)
        pixels=buffer[0]
        pixels[pixels[:,:,3]==0,:3]=[44,60,89]
        tiles.append(pixels[:,:,:3])
    ok,data=cv2.imencode('.jpg',np.hstack(tiles)[:,:,::-1],[cv2.IMWRITE_JPEG_QUALITY,94])
    if not ok:raise OSError('Unable to save the face comparison')
    with pending(folder/f'{track}-{index}.jpg') as f:f.write(data.tobytes())


def inspect(case,folder,preview=None):
    owner,_=verified(folder,case)
    path=folder/'Export'/(owner['id']+'.pns')
    state=read(folder/'state.json')
    if state['stage']!='ready' or state['result']!=hashlib.sha256(path.read_bytes()).hexdigest():
        raise ValueError('Use a verified package')
    port={}
    name,_,bones,tracks,*_=bundle(path,portrait=port)
    if set(tracks)!=TRACKS or name!=owner['id']:raise ValueError('Unexpected actor or clips')
    rig=read(folder/'Binds/Local'/name/'rig.json')
    return measure(port,bones,tracks,rig['aux'],preview=preview)


def measure(port,bones,tracks,aux=None,*,preview=None):
    if not port.get('eyes'):return dict(controls=False)
    head=[b[0] for b in bones].index('head')
    parent=bones[head][1]
    rest=np.array([b[2] for b in bones])
    actor=SimpleNamespace(at=lambda label:rest[head],kind=port['kind'],aux=aux or {},spec={})
    # Serialized aperture samples already use the head as origin.
    centers=np.stack([e['lid'].mean((0,1)) for e in port['eyes']])
    axis=camera(port['eyes'])

    def frames():
        yield 'rest',0,rest,np.broadcast_to(np.eye(3),(len(bones),3,3))
        p,r,_=beats.unpack(bones,tracks['idle'])
        yield 'idle',0,p[0],r[0]
        for label,track in sorted(tracks.items()):
            count=len(track[3])
            p,r,_=beats.unpack(bones,track)
            for frame in choices(p[:count],r[:count],head,parent,centers,axis):
                yield label,frame,p[frame],r[frame]

    measurements=playback(actor,port['eyes'],port['profile'],port['surface'],rest,head,frames())
    checks=measurements['checks'][2:]
    out=summary(checks)
    if out['review']:
        def flagged():
            for label in sorted({k['track'] for k in out['review']}):
                p,r,_=beats.unpack(bones,tracks[label])
                if preview is not None:
                    for sample in out['review']:
                        if sample['track']==label:
                            i=sample['frame']
                            evidence(preview,actor,port,rest,head,p[i],r[i],label,i)
                for i in range(len(tracks[label][3])):yield label,i,p[i],r[i]
        full=playback(actor,port['eyes'],port['profile'],port['surface'],rest,head,flagged())
        out['follow_up']=span(full['checks'],tracks)
    out.update(controls=True,baseline_visible=min(min(c['visible']) for c in measurements['checks'][:2]))
    return out


def span(checks,total):
    """Longest affected run in one track, including a wrapped loop."""
    if not checks:return dict(suspect_tracks=0,additional_frames=0)
    records=[r for r in checks if r['track']!='rest']
    if not records:return dict(suspect_tracks=0,additional_frames=0)
    result=dict(suspect_tracks=0,additional_frames=len(records),below_half=0,both_below_half=0,
                longest_below_half_s=0.,longest_both_below_half_s=0.)
    for label in sorted({r['track'] for r in records}):
        seconds,_,loop,frames=total[label]
        rows=[r for r in records if r['track']==label]
        n=len(rows)
        if n!=len(frames) or [r['frame'] for r in rows]!=list(range(n)):
            raise ValueError('Missing frames for aperture followup')
        result['suspect_tracks']+=1
        dt=seconds/(n if loop else n-1)
        def runs(mask):
            values=np.r_[mask,mask] if loop else mask
            ends=np.flatnonzero(np.diff(np.r_[False,values,False]))
            return min(n,max((ends[1::2]-ends[::2]),default=0))
        low=np.asarray([r['visible'] for r in rows])<.5
        for mask,key in ((low.any(1),'below_half'),(low.all(1),'both_below_half')):
            result[key]+=int(mask.sum())
            name='longest_'+key+'_s'
            result[name]=max(result[name],round(min(seconds,dt*runs(mask)),4))
    return result


def summary(checks):
    counts={k:set() for k in TRACKS}
    for c in checks:counts[c['track']].add(c['frame'])
    if len(checks)!=3*len(TRACKS) or any(len(frames)!=3 for frames in counts.values()):
        raise ValueError('Expected three distinct probes of all actions')
    seen=np.asarray([r['visible'] for r in checks])
    gap=np.asarray([r['separated'] for r in checks])
    if any(m.shape!=(len(checks),2) or not ((m>=0)&(m<=1)).all() for m in (seen,gap)):
        raise ValueError('Missing or invalid projection')
    return dict(tracks=len(counts),frames=len(checks),projections=seen.size,
                minimum_visible=float(seen.min()),minimum_p05=round(float(np.quantile(seen,.05)),5),
                maximum_separated=float(gap.max()),partially_occluded=int((seen<.50).sum()),
                heavily_separated=int((gap>.50).sum()),both_occluded=int((seen.max(1)<.50).sum()),
                review=[c for c in checks if min(c['visible'])<.5 or max(c['separated'])>.5])


def main():
    if not __debug__:raise ValueError('Enable packet assertions')
    os.umask(0o077)
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root',type=Path)
    parser.add_argument('cases',nargs='*',help='Study labels, default all')
    parser.add_argument('--numbers',action='store_true')
    parser.add_argument('--stills',action='store_true',help='Save private body-only views of flagged motion')
    args=parser.parse_args()
    latest={k:k for k in study.cases()}
    for k,suf in report.history():latest[k]=k+suf
    for k in args.cases or latest:
        slot=latest[k]
        preview=study.private(study.private(args.root/'eye-motion')/slot) if args.stills else None
        result=inspect(k,args.root/'cases'/slot,preview)
        if args.numbers:result.pop('review',None)
        print(json.dumps(dict(case=k,**result),allow_nan=False),flush=True)


if __name__=='__main__':main()
