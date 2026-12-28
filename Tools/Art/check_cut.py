"""Check Unreal's final skin buffers and, for packaged builds, the on-screen result.

This uses the same wardrobe, stage and skin keys as the visual test. Pass
-NightAuditFracture in a Development session to check a new trial as it loads.
"""
import argparse
import json
import os
import re
import subprocess
import sys
from pathlib import Path

from roster_fracture import actors,cues,test,ROOT,SAVED,PROOF,TIMES
sys.path.insert(0,str(ROOT/'Tools'))
import plates

def workdir(tag,app):
    base=SAVED/'Tests/SkinBuffers'/tag/'Saved' if app else SAVED
    return base/'Plates'/tag

def run(tag,app):
    out=workdir(tag,app)
    if (out.parents[1]/'QA'/tag).exists():raise FileExistsError(tag)
    out.mkdir(exist_ok=False,parents=True)
    if app:
        shots=cues()
        (out/'plan.json').write_text(json.dumps(shots,indent=2)+'\n')
        plates.series(shots,out,30,False)
        cmd=[str(app.resolve()/'Contents/MacOS/PromptsNight'),'/Engine/Maps/Entry',
             '-RenderOffscreen','-DefaultViewportMouseCaptureMode=NoCapture','-NoFocus','-NoSound',
             '-NoSplash','-NoCrashReports','-unattended','-unattendedscript','-windowed',
             '-ResX=960','-ResY=540','-NoScreenMessages','-stdout',f'-UserDir={out.parents[2]}/']
    else:
        # Image -1 leaves the renderer on but skips PNG capture and compression.
        rows=[f"{r['actor']} fracture {r['view']} 0.711 27 4 .96 1 -1"
              for r in cues()[::len(TIMES)]]
        (out/'cues.txt').write_text('\n'.join(rows)+'\n')
        cmd=['bash','Tools/ue.sh','exercise']
    with (out/'take.log').open('w') as log:
        subprocess.run([*cmd,'-NightExercise=cinema','-NightSandbox','-NightAuditFracture',
            '-NightFilm','-NightHz=30','-NoVSync','-NightCache='+tag,'-NightOut='+tag],
            stdout=log,stderr=subprocess.STDOUT,cwd=ROOT,check=True,
            env=dict(os.environ,NIGHT_WIDTH='960',NIGHT_HEIGHT='540'))

def compare(shot,reference):
    """Detect mismatched poses and missing or fallback shaders after cooking."""
    import numpy as np
    from PIL import Image
    def read(directory,n):
        with Image.open(directory/f'{n:06d}.png') as f:
            assert f.size==(960,540)
            return np.asarray(f.convert('RGB'),dtype=np.int16)
    def masks(pictures):
        return np.max(np.abs(pictures[:3]-pictures[-1]),axis=3)>44
    assert json.loads((shot/'plan.json').read_text())==json.loads((reference/'plan.json').read_text())
    overlap=[]
    differences=[]
    for i,key in enumerate(actors()):
        def frames(directory):
            return np.stack([read(directory,i*len(TIMES)+k) for k in range(len(TIMES))])
        match,original=frames(shot),frames(reference)
        a,b=masks(match),masks(original)
        footprint=a|b
        iou=(a&b).sum(axis=(1,2))/footprint.sum(axis=(1,2)).clip(min=1)
        error=np.abs(match[:3]-original[:3]).mean(axis=3)
        change=(error*footprint).sum(axis=(1,2))/footprint.sum(axis=(1,2)).clip(min=1)
        print(f'{key:23} overlap {iou.round(3)}   mean RGB error {change.round(2)}')
        assert float(iou.min())>.7 and float(change.max())<29.,(key,iou,change)
        overlap.extend(iou)
        differences.extend(change)
    return dict(source=reference.name,method='Compare paired packaged and editor images at fixed times. Background from the matching empty stages. Measure RGB error inside the union of both silhouettes, on a scale of 0 to 255.',
        poses=len(overlap),min_overlap=round(float(min(overlap)),4),mean_overlap=round(float(np.mean(overlap)),4),
        max_pose_mean_error=round(float(max(differences)),3),mean_error=round(float(np.mean(differences)),3))

def verify(tag,app,publish,paired):
    out=workdir(tag,app)
    log=(out/'take.log').read_text(errors='replace')
    assert '-NightAuditFracture' in log and '-NightFilm' in log
    assert not any(k in log for k in ('Error:','ensure condition failed','Failed to compile Material','Fatal error:'))
    source=json.loads((PROOF/'Roster.json').read_text())
    names=actors()
    stats={}
    records=re.findall(r'Night cut verified (\w+), (\d+) triangles, (\d+) plates, (\d+) source, (\d+) render',log)
    for key,*fields in records:
        triangles,plates,original,rendered=map(int,fields)
        item=source['skins'][key]
        assert triangles==item['triangles'] and plates==item['plates'] and 0<original<=rendered
        entry=dict(triangles=triangles,plates=plates,referenced_vertices=original,
            render_vertices=rendered,boundary_duplicates=rendered-original)
        if key in stats:assert stats[key]==entry
        stats[key]=entry
    assert set(stats)==set(names),set(stats)^set(names)
    sums={field:sum(row[field] for row in stats.values()) for field in next(iter(stats.values()))}
    report=dict(source=tag,models=len(stats),
        method='Development build. Read back Unreal LOD 0 buffers before GPU upload. Check every triangle corner and its original index, position, four bone indices and weights, paint UV and critical mask. Check one pivot per piece, no cross-piece triangles and correct edge flags. No new triangles.',
        totals=sums,skins={name:stats[name] for name in names})
    if app:
        frames=test(out,False)
        report['executable']='Mac Development'
        report['verified_frames']=frames['frames']
        if paired:
            reference=source['source']
            assert re.fullmatch('[a-z][a-z0-9]{1,26}',reference)
            report['comparison']=compare(out,workdir(reference,None))
            print('Packaged check',report['comparison'])
        for name,item in stats.items():
            capture=frames['skins'][name]
            assert (item['triangles'],item['plates'])==(capture['triangles'],capture['plates'])
            item.update({k:v for k,v in capture.items() if k.endswith('_px')})
    else:report['executable']='Unreal Editor -game'
    print('Verified',len(stats),'models.',sums)
    if publish:(PROOF/'Geometry.json').write_text(json.dumps(report,indent=2)+'\n')

if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('tag',help='fresh lowercase label for the take')
    cli.add_argument('--app',type=Path,help='Development app to verify, including a new 156-frame capture')
    cli.add_argument('--run',action='store_true',help='load every skin with Unreal')
    cli.add_argument('--publish',action='store_true')
    cli.add_argument('--compare',action='store_true',help='Compare packaged shots with the local editor take in Roster.json')
    args=cli.parse_args()
    if not re.fullmatch('[a-z][a-z0-9]{1,26}',args.tag):cli.error('invalid tag')
    if args.run:run(args.tag,args.app)
    if args.compare and not args.app:cli.error('--compare requires --app')
    verify(args.tag,args.app,args.publish,args.compare)
