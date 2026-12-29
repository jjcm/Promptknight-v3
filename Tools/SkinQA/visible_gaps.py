"""Measure projected interior openings in trusted local PNS builds.

Run with no arguments to check the bundled controls. Explicit files are
anonymized, so a private job can be compared with a repaired copy locally.
This measures geometric exposure, not a general visual quality score.
"""
import argparse
import json
from pathlib import Path
import sys

TOOLS=Path(__file__).resolve().parents[1]
sys.path[:0]=[str(TOOLS/'Forge'),str(TOOLS/'Art')]
import surface_gaps
from night_bundle import bundle


def inspect(path):
    data={}
    _,vertices,_,tracks,*_=bundle(path,portrait=data)
    if data['kind']!='biped':return
    m=data['surface']
    report=surface_gaps.score(m,data['size'][2])
    return dict(points=vertices,triangles=len(m['f']),actions=len(tracks),
                widespread=surface_gaps.widespread(report),**report)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('package',nargs='*',type=Path)
    args=parser.parse_args()
    cases=args.package or sorted((TOOLS.parent/'Content/Wardrobe').glob('*.pns'))
    results=[]
    for p in cases:
        report=inspect(p)
        if report is not None:
            if not args.package:report['control']=p.stem
            results.append(report)
        elif args.package:parser.error('Expected a biped')
    if not results:parser.error('No biped controls')
    print(json.dumps(results,indent=2))
