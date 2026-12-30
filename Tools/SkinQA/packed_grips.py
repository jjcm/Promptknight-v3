"""Remeasure both hands on a trusted biped game export, offline.

Use only the shipped vertices, byte weights, joint rotations and the packed
weapon mechanisms. Origins and magnitudes are in centimetres. Reports include
no player names, prompts or asset identifiers. Clips use recorded frames and
do not include live offsets from the game camera or action blending.
"""
import argparse
import json
from pathlib import Path
import sys
from types import SimpleNamespace

import numpy as np

ROOT=Path(__file__).resolve().parents[2]
sys.path[:0]=[str(ROOT/'Tools/Art'),str(ROOT/'Tools/Forge')]
from cricket_clearance import samples,skin_matrix
from night_bundle import bundle
import palmfit
from production_quality import ARMED,TRACKS


def distances(op,bones,clip,travel):
    frames=len(clip[3])
    if travel is None:travel=np.zeros((frames,2))
    if travel.shape!=(frames,2) or not np.isfinite(travel).all():
        raise ValueError('Invalid mechanical motion')
    result=[]
    for i,points,scales in samples(op,bones,clip,step=24):
        points=points.swapaxes(0,1)
        scale=scales[:,None,None]
        if not len(points) or not np.isfinite(points).all():raise ValueError('Invalid palm projection')
        d=palmfit.articulate(clip[1],points/scale,travel[i:i+len(points)])*scales[:,None]
        result.extend(d.min(axis=1))
    if len(result)!=frames or not np.isfinite(result).all():raise ValueError('Incomplete contact data')
    return np.asarray(result)


def check(path):
    mesh={}
    _,count,bones,tracks,_,_,drives=bundle(path,mesh=mesh)
    names={name:j for j,(name,_,_) in enumerate(bones)}
    if not {'wristR','wristL','palmR','palmL'}<=names.keys():
        raise ValueError('This test measures bipeds with two hands')
    if set(tracks)!=TRACKS or {k for k,v in tracks.items() if v[1]>=0}!=ARMED:
        raise ValueError('Incomplete weapon library')
    moving={name for name in ARMED if name.startswith(('reload','fire_'))}
    if set(drives)!=moving:raise ValueError('Missing or unexpected mechanical motion')
    model=SimpleNamespace(kind='biped',index=names,surface=lambda:dict(
        v=mesh['points'],f=mesh['triangles'],weights=mesh['weights'],joints=mesh['joints']))
    op=skin_matrix(mesh,bones)
    summary=dict(vertices=count,frames=sum(len(tracks[n][3]) for n in ARMED),hands=0,
                 contacts=0,released=0,rows={},errors=[])
    for k,side in enumerate(('primary','support')):
        ids,_=palmfit.samples(model,k)
        if len(ids)<1:raise ValueError('Empty hand')
        hand=op[ids]
        for name in sorted(ARMED):
            if k and name.startswith('reload'):
                summary['released']+=1
                continue
            d=distances(hand,bones,tracks[name],drives.get(name))
            summary['hands']+=1
            summary['contacts']+=len(d)
            summary['rows'].setdefault(name,{})[side]=dict(
                min_cm=round(float(d.min()),5),max_cm=round(float(d.max()),5),
                max_frame=int(d.argmax()),vertices=len(ids),frames=len(d))
            if d.max()>1.5 or d.min()<-4.:
                summary['errors'].append(dict(track=name,side=side))
    return summary


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('bundle',type=Path)
    result=check(parser.parse_args().bundle)
    print(json.dumps(result,indent=2,allow_nan=False))
    if result['errors']:raise SystemExit(1)


if __name__=='__main__':main()
