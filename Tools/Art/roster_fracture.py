"""Check the elimination material on the entire wardrobe in the playable UE lab.

Each view has a matching empty frame for background subtraction. The published
report measures change inside and outside the original silhouette. This checks
the render path separately from the live-hit tests in check_fracture.py.
"""
from pathlib import Path
import argparse
import json
import os
import re
import subprocess
import sys
import numpy as np
from PIL import Image

ROOT=Path(__file__).resolve().parents[2]
SAVED=ROOT/'Saved'
WARDROBE=ROOT/'Content'/'Wardrobe'
PROOF=ROOT/'Proof'/'Combat'
LEADS=('sol','sumi','dash','kite','kiko')
TIMES=(.34,.711,.84,1.415)

def actors():
    result={key:key.title() for key in LEADS}
    for row in (WARDROBE/'Samples.pnt').read_text().splitlines():
        if row.strip():
            key,name=row.split('\t')[:2]
            assert key not in result
            result[key]=name
    result.update({key+'_meshy':key.title()+' (Meshy)' for key in LEADS})
    assert set(result)=={p.stem for p in WARDROBE.glob('*.pns')}
    return result

def cues():
    frames=[]
    for key in actors():
        for idx,at in enumerate(TIMES):
            frames.append(dict(actor=key.removesuffix('_meshy'),clip='fracture',
                view='clean_meshy' if key.endswith('_meshy') else 'clean_local',
                at=at,angle=27,pitch=4,zoom=.96,speed=0,
                warmup=60 if not frames else 8 if idx==0 else 6))
    return frames

def render(tag):
    out=SAVED/'Plates'/tag
    if (SAVED/'QA'/tag).exists():raise FileExistsError(tag)
    out.mkdir(exist_ok=False,parents=True)
    plan=out/'plan.json'
    plan.write_text(json.dumps(cues(),indent=2)+'\n')
    subprocess.run([sys.executable,'Tools/plates.py',tag,'--cache',tag,
        '--plan',str(plan),'--rate','30'],cwd=ROOT,check=True,
        env=dict(os.environ,NIGHT_WIDTH='960',NIGHT_HEIGHT='540'))

def test(directory,publish):
    log=(directory/'take.log').read_text(errors='replace')
    assert '-NightExercise=cinema' in log and '-NightSandbox' in log
    assert not any(k in log for k in ('Error:','ensure condition failed','Failed to compile Material','Fatal error:'))
    assert json.loads((directory/'plan.json').read_text())==cues()
    values=re.findall(r'Night fracture (\w+), (\d+) triangles, (\d+) plates, ([.\d]+) ms pose ([.\d]+) ms submit',log)
    names=actors()
    assert [v[0] for v in values]==list(names),[v[0] for v in values]
    assert len(list(directory.glob('??????.png')))==len(names)*len(TIMES)
    stats={}
    for i,(key,count,plates,pose,submit) in enumerate(values):
        def read(stage):
            path=directory/f'{i*len(TIMES)+stage:06d}.png'
            with Image.open(path) as f:
                assert f.size==(960,540)
                return np.asarray(f.convert('RGB'),dtype=np.int16)
        solid,split,scatter,empty=map(read,range(len(TIMES)))
        def changed(a,b):
            return np.max(np.abs(a-b),axis=2)>44
        # Exposure and the static pedestal are common to all four samples.
        original=changed(solid,empty)
        coverage=int(original.sum())
        lit=int((original&changed(solid,split)).sum())
        escaped=int((~original&changed(empty,scatter)).sum())
        motion=int(changed(scatter,split).sum())
        print(f'{key:22} {int(plates):4}   {coverage:7} {lit:7} {escaped:7} {motion:7}')
        assert int(count)>0 and 1<int(plates)<int(count),key
        assert coverage>1800 and lit>.16*coverage and escaped>.05*coverage and motion>.20*coverage,key
        stats[key]=dict(name=names[key],triangles=int(count),plates=int(plates),
            intact_px=coverage,changed_inside_px=lit,scattered_outside_px=escaped,
            split_to_scatter_px=motion,pose_ms=float(pose),submit_ms=float(submit))
    counts=[v['plates'] for v in stats.values()]
    report=dict(source=directory.name,
        method='UE Motion Lab. Fixed camera per skin at 960 × 540. Intact, split, scatter and empty frames at the times below. Each changed pixel differs by more than 44 of 255 on at least one channel. Times measure local CPU setup only.',
        times_s=TIMES,models=len(names),frames=len(names)*len(TIMES),
        min_plates=min(counts),max_plates=max(counts),skins=stats)
    print(f"{len(stats)} models, {min(counts)} to {max(counts)} plates.")
    if publish:
        PROOF.mkdir(exist_ok=True,parents=True)
        (PROOF/'Roster.json').write_text(json.dumps(report,indent=2,ensure_ascii=False)+'\n')

    return report

if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('tag',help='fresh lowercase label for the take')
    cli.add_argument('--render',action='store_true',help='record a new take with Unreal')
    cli.add_argument('--publish',action='store_true')
    args=cli.parse_args()
    if not re.fullmatch('[a-z][a-z0-9]{1,26}',args.tag):cli.error('invalid tag')
    if args.render:render(args.tag)
    test(SAVED/'Plates'/args.tag,args.publish)
