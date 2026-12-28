"""Audit all currently shipped skin edges plus dynamic corneas on CPU.

Run this after the normal shipped_cast checks. The checked-in cast receipt
must authorize every current game bundle. No private or downloadable skins.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import sys

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import edge_peaks
import face_motion
from night_bundle import bundle
from production_quality import TRACKS
from shipped_cast import PROJECT,CAST


def summarize(rows):
    with_eyes=[entry['eyes'] for entry in rows if entry['eyes']['controls']]
    edges=[entry['surface'] for entry in rows]
    surface={key:sum(entry[key] for entry in edges) for key in (
        'frames','tracks','edges','welded_splits','lip_splits','over_5pct','over_10pct')}
    surface.update(edge_frames=sum(entry['frames']*entry['edges'] for entry in edges),
                   actors_over_5pct=sum(entry['over_5pct']>0 for entry in edges),
                   actors_over_10pct=sum(entry['over_10pct']>0 for entry in edges),
                   peak_growth_cm=max(entry['peak_growth_cm'] for entry in edges))
    eyes={key:sum(data[key] for data in with_eyes) for key in (
        'tracks','frames','projections','partially_occluded','heavily_separated','both_occluded')}
    eyes['actors']=len(with_eyes)
    eyes['rest_idle_minimum']=min((data['baseline_visible'] for data in with_eyes),default=None)
    follow=[entry['follow_up'] for entry in with_eyes if 'follow_up' in entry]
    eyes['follow_up']={key:sum(data[key] for data in follow) for key in (
        'suspect_tracks','additional_frames','below_half','both_below_half')}
    for name in ('longest_below_half_s','longest_both_below_half_s'):
        eyes['follow_up'][name]=max((data[name] for data in follow),default=0.)
    return dict(actors=len(rows),surface=surface,open_eye_geometry=eyes)


def scan():
    if not __debug__:raise ValueError('Use the verified decoder')
    receipt=json.loads((PROJECT/'Proof/Validation/Timing/GPU/SkinLibrary.json').read_bytes())
    cases={entry['name']:entry for entry in receipt['subjects']}
    paths=sorted(CAST.glob('*.pns'))
    if set(cases)!={p.stem for p in paths} or len(cases)!=receipt['actors']:
        raise ValueError('Refresh the stock cast receipt')
    with edge_peaks.kernel() as update:
        for path in paths:
            info=cases[path.stem]
            if path.is_symlink() or hashlib.sha256(path.read_bytes()).hexdigest()!=info['sha256']:
                raise ValueError('The shipped cast changed')
            port={}
            label,_,bones,tracks,*_=bundle(path,portrait=port)
            if path.stem!=label or set(tracks)!=TRACKS:
                raise ValueError('Missing packaged animation')
            eyes=face_motion.measure(port,bones,tracks)
            if eyes['controls']!=info['paired_eyes'] or (eyes['controls'] and
                    eyes['baseline_visible']+.0001<info['minimum_visible']):
                raise ValueError('Rest or idle eye visibility changed')
            surface=edge_peaks.measure(port['surface'],bones,tracks,update)
            yield dict(name=label,surface=surface,eyes=eyes)


def main():
    os.umask(0o077)
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--details',type=Path,help='Private JSON lines for targeted frame review')
    args=parser.parse_args()
    rows=[]
    out=args.details.open('x') if args.details else None
    try:
        for row in scan():
            if out:print(json.dumps(row,allow_nan=False),file=out,flush=True)
            rows.append(row)
    finally:
        if out:out.close()
    print(json.dumps(summarize(rows),indent=2,allow_nan=False))


if __name__=='__main__':main()
