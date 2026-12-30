"""Independently measure overlap and gaps on final skin, including recoil.
This measurement uses surface samples, not intended joint coordinates.
"""
from pathlib import Path
import sys,os,json,argparse
import numpy as np
import pose,export,palmfit
from inspect_motion import vertices,packet_actor,packet_transforms

def ranges(xs):
    return {k:round(float(np.percentile(xs,t)),4) for k,t in [('min',0),('p50',50),('p95',95),('max',100)]}

def measure(actor,clip,*,encoded=False):
    poses=clip.poses
    origin=np.stack([p.weapon for p in poses])
    rotation=np.stack([p.weaponR for p in poses])
    scale=np.array([p.weaponS for p in poses])[:,None,None]
    if encoded:
        from scipy.spatial.transform import Rotation
        from pack import quantize_quats
        p,r=packet_transforms(actor,poses,quantize_quats)
        origin=origin.astype('<f4')
        rotation=Rotation.from_quat(quantize_quats(rotation)).as_matrix()
        scale=scale.astype('<f4')
    else:p,r=clip.matrices()
    n=len(p)
    out=dict(frames=n)
    if actor.kind not in ('radial','biped') or clip.gun<0:return {}
    import mechanism
    travel=mechanism.timing(clip.name,dict(poses=poses,length=clip.duration,weapon=clip.gun))
    if travel is None:travel=np.zeros((n,2))
    parts=[]
    for k,name in enumerate(('primary','support')):
        ids,area=palmfit.samples(actor,k)
        if not len(ids):raise ValueError('No samples for '+name)
        values=[]
        for j in range(0,n,20):
            ix=slice(j,j+20)
            v=vertices(actor,p[ix],r[ix],ids)
            local=np.einsum('tvi,tij->tvj',v-origin[ix,None],rotation[ix])/scale[ix]
            values.append(palmfit.articulate(clip.gun,local,travel[ix])*scale[ix,:,0])
        d=np.vstack(values)
        contact=(np.abs(d)<.62)@area
        minimum=d.min(1)
        deep=(d<-1.)@area
        out[name]=dict(samples=len(ids),area_cm2=round(area.sum(),2),contact_cm2=ranges(contact),
                deep_cm2=ranges(deep),min_distance_cm=ranges(minimum),nearest_frame=int(np.argmin(minimum)),
                farthest_frame=int(np.argmax(minimum)),loose=int(np.count_nonzero(minimum>.7)),release=bool(k and clip.name.startswith('reload')))
        if k and travel[:,0].max()>.18:
            moved=travel[:,0]>.18
            distances=[]
            for j in np.flatnonzero(moved):
                xyz=vertices(actor,p[j:j+1],r[j:j+1],ids)[0]
                off=(xyz-origin[j])@rotation[j]/scale[j]-travel[j,0]*mechanism.TRAVEL[clip.gun,0]
                distances.append(palmfit.part(clip.gun,1)(off).min()*float(scale[j,0,0]))
            out[name]['cell_cm']=ranges(distances)
    return out

def run(key,folder,actions=None):
    root=Path('runs')/key/folder
    import stock_reference
    folder_path=json.loads((Path('assets')/key/'creature.json').read_bytes())['bind']
    a=stock_reference.actor(folder_path,Path('runs')/key/'ref')
    if a.kind not in {'radial','biped'}:return
    report={}
    import digits
    tracks={name:export.load_clip(a,root,name) for name in (actions or sorted(p.stem for p in root.glob('*.json')))}
    a,baked,_=digits.bake(a,{name:clip.as_track() for name,clip in tracks.items()})
    import sleeve_roll
    a,baked,_=sleeve_roll.bake(a,baked)
    # A good fit can open when weights become bytes and local rotations
    # become int16s. Keep both readings and keep the source clip immutable.
    packed=packet_actor(a) if a.kind=='biped' else None
    for name,clip in tracks.items():
        clip.poses=baked[name]['poses']
        if clip.gun<0:continue
        report[name]=measure(a,clip)
        if packed is not None:
            probe=measure(packed,clip,encoded=True)
            for side in ('primary','support'):
                report[name][side]['packed_distance_cm']=probe[side]['min_distance_cm']
    dest=root.parent/(folder+'_grips.json')
    dest.write_text(json.dumps(report,indent=2))
    hands=[(k,side,item[side]) for k,item in report.items() for side in ('primary','support') if not item[side]['release']]
    if not hands:return
    print(key,folder,len(report),'tracks',sum(it['frames'] for it in report.values()),'frames',
        sum(obj['loose'] for x,s,obj in hands),'loose',
        'max gap',max((v['min_distance_cm']['max'],x,s) for x,s,v in hands),
        'deepest',min((v['min_distance_cm']['min'],x,s) for x,s,v in hands),
        'median / p95 / max affected cm²',*[round(float(y),2) for y in (
            np.median([v['deep_cm2']['p50'] for x,s,v in hands]),
            np.percentile([v['deep_cm2']['p95'] for x,s,v in hands],95),
            max(v['deep_cm2']['max'] for x,s,v in hands))],flush=True)
if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('roles',nargs='+')
    p.add_argument('--stage',default='cut')
    p.add_argument('--actions',nargs='+')
    opt=p.parse_args()
    for actor in opt.roles:run(actor,opt.stage,opt.actions)
