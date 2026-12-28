"""Check the shipped cast, optionally matching archived build measurements."""
import argparse
from collections import Counter
import json
import os
from pathlib import Path
import sys

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import corneas
from night_bundle import bundle
import production_checkpoint as checkpoint
import production_quality as quality

PROJECT=HERE.parents[1]
CAST=PROJECT/'Content/Wardrobe'
ARCHIVE=PROJECT/'Proof/Validation/Live'


def read(path):
    return json.loads(path.read_bytes()) if path.exists() else None


def compare_archive(key,art):
    home=ARCHIVE/key.removeprefix('guest_')
    manifest=read(home/'bundle.json')
    source=PROJECT/'Art/Live'/(manifest['id']+'.pns')
    if checkpoint.digest(source)!=manifest['sha256'] or bundle(source)[1:4]!=art[1:4]:
        raise ValueError(key+' source, rig or clips differ from the archive')
    rig=read(home/'rig.json')
    return quality.assess(rig['spec']['rig'],read(home/'motion.json'),read(home/'bounds.json'),
            grips=read(home/'grips.json'),socket=read(home/'socket.json'),
            feet=len(rig['aux'].get('feet',[])),
            forearms='claws' in rig['aux'] and rig['aux'].get('pairs')==2)


def scan(archives=False):
    if not __debug__:raise ValueError('QA needs decoder assertions turned on')
    measured=Counter()
    subjects=[]
    for path in sorted(CAST.glob('*.pns')):
        portrait={}
        art=bundle(path,portrait=portrait)
        name,_,bones,tracks,*_=art
        if name!=path.stem or set(tracks)!=quality.TRACKS:
            raise ValueError(path.name+' unexpected package or track list')
        corneas.precheck(portrait,bones)
        eyes=corneas.check(portrait,bones,tracks)
        if eyes.get('hidden') or eyes.get('detached'):
            raise ValueError(name+' eye hidden or detached in both static poses')
        row=dict(name=name,rig=portrait['kind'],tracks=len(tracks),
                 sha256=checkpoint.digest(path),paired_eyes=eyes['controls'])
        if eyes['controls']:
            views=eyes['checks']
            export=corneas.reassemble(portrait,bones,tracks)
            error=0.
            for left,right in zip(views,export['checks'],strict=True):
                if (left['track'],left['frame'])!=(right['track'],right['frame']):
                    raise ValueError(name+' eye check used different source frames')
                for metric in ('visible','separated'):
                    error=max(error,*(abs(x-y) for x,y in zip(left[metric],right[metric],strict=True)))
            if error>.002 or export['hidden'] or export['detached']:
                raise ValueError(name+' export and playback eye coverage disagree')
            row['export_difference']=round(error,5)
            row['minimum_visible']=eyes['minimum']
            row['maximum_separated']=max(max(v['separated']) for v in views)
            row['minimum_visible_view']=min(views,key=lambda v:min(v['visible']))['track']
        if archives and name.startswith('guest_'):
            audit=compare_archive(name,art)
            if not audit['passed'] or audit['eye_controls']!=eyes['controls']:
                raise ValueError(name+' did not pass motion review')
            measured['matched']+=1
            for k in ('tracks','frames','armed','contacts'):measured[k]+=audit[k]
            measured['animated_eyes']+=2*int(eyes['controls'])
            measured['warnings']+=len(audit['warnings'])
        subjects.append(row)
    enabled=[s for s in subjects if s['paired_eyes']]
    return dict(actors=len(subjects),paired_eye_actors=len(enabled),
        max_export_difference=max(r['export_difference'] for r in enabled),
        eye_projections=len(enabled)*10,minimum_visible=min(r['minimum_visible'] for r in enabled),
        maximum_separated=max(r['maximum_separated'] for r in enabled),
        method='Two open corneas depth-tested against the cooked body in rest, idle, run, jump and rifle aim. '
               'Separated area exceeds 35 percent of eye width in front of the nearest surface. '
               'Intentionally closed lids and weapons are excluded. The test measures geometry. '
               'Each dynamic pair is reassembled and compared with the export check.',
        archived_motion=dict(measured),subjects=subjects)


def main():
    os.umask(0o077)
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--archives',action='store_true',help='Also require original operator build records')
    parser.add_argument('--out',type=Path)
    args=parser.parse_args()
    data=scan(args.archives)
    if args.out:checkpoint.write(args.out,data)
    print(json.dumps({k:v for k,v in data.items() if k!='subjects'},indent=2))


if __name__=='__main__':main()
