"""Check the exact reshoot export with Blender on Sabin, then the Khronos validator."""
from pathlib import Path
import argparse
import hashlib
import json
import os
import re
import subprocess
import time


ROOT=Path(__file__).resolve().parents[2]
QA=ROOT/'Saved/QA'
HOME='demoBuild/prompts-night'
SSH=['ssh','-o','BatchMode=yes','-o','ServerAliveInterval=40','sabin']
BLENDER='$HOME/local/blender5/blender-5.2.3-linux-x64/blender'


def run(args):
    if not re.fullmatch('[a-z0-9_]+',args.name):raise ValueError(args.name)
    work=QA/args.name
    report=json.loads((work/'state.json').read_text())
    spec=json.loads((work/'spec.json').read_text())
    key=spec['id']
    assert re.fullmatch('p[0-9a-f]{32}',key)
    if args.shelf=='jobs':assert args.name==key
    assert report['stage']=='ready' and report['generator']=='TRELLIS.2' and report['tracked']==37
    package=work/(key+'.pns')
    assert hashlib.sha256(package.read_bytes()).hexdigest()==report['result']
    # Private scratch space for validation only. Leave the reshoot untouched.
    dest=f"{HOME}/studies/playback/{args.name}-{report['result'][:12]}"
    source=f"{HOME}/{args.shelf}/{args.name}/Export/{key}"
    subprocess.run([*SSH,f'mkdir -p {dest}/Art {dest}/Blender'],check=True)
    def send(path,directory):
        subprocess.run(['scp','-q','-o','BatchMode=yes',ROOT/'Tools'/path,'sabin:'+dest+'/'+directory],check=True)
    send('verify-rigs.py','')
    send('Art/night_bundle.py','Art/')
    check=f'''set -e
test -x {BLENDER}
test "$(sha256sum {source}.pns|cut -c1-64)" = "{report['result']}"
export OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 NIGHT_RIG_REPORT="$HOME/{dest}/Blender"
ulimit -c 0
nice -n 18 {BLENDER} --factory-startup -b --threads 2 --disable-autoexec --python-exit-code 1 --python {dest}/verify-rigs.py -- {source}.glb >{dest}/playback.log 2>&1 || {{ tail -24 {dest}/playback.log >&2;exit 1; }}
grep -E "^(CHECK|HANDLES|STIRRUPS|LIDS|GEAR)" {dest}/playback.log
sha256sum {source}.glb |cut -c1-64'''
    stamp=time.monotonic()
    result=subprocess.check_output([*SSH,check],text=True)
    print(result.rstrip(),flush=True)
    glb=work/(key+'.glb')
    blender=work/'Blender'
    blender.mkdir(exist_ok=True)
    for path,to in ((source+'.glb',glb),(dest+'/Blender/'+key+'.json',blender/(key+'.json'))):
        subprocess.run(['scp','-q','-o','BatchMode=yes','sabin:'+path,to],check=True)
    digest=hashlib.sha256(glb.read_bytes()).hexdigest()
    assert digest==result.splitlines()[-1]
    summary=json.loads((blender/(key+'.json')).read_text())
    clips=summary['tracks']
    assert len(clips)==51
    residual=max(max(step['joint_error_cm'],step['muzzle_error_cm'])for step in clips.values())
    assert residual<.034
    subprocess.run(['node',ROOT/'Tools/validate-rigs.cjs',glb],check=True,cwd=ROOT,
                   env=dict(os.environ,NIGHT_RIG_REPORT=str(work/'GLB')))
    issues=json.loads((work/'GLB'/(key+'.json')).read_text())['issues']
    assert not issues['numErrors'] and not issues['numWarnings']
    facts=dict(sha256=digest,package=report['result'],id=key,clips=len(clips),max_cm=residual,
               errors=0,warnings=0,wall_s=round(time.monotonic()-stamp,2))
    if 'handles' in summary:facts['handles']=summary['handles']
    (work/'playback.json').write_text(json.dumps(facts,indent=2)+'\n')
    print(args.name,'passed in',facts['wall_s'],'seconds',flush=True)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('name')
    p.add_argument('--shelf',choices=('studies/reshoots','check-arms','jobs'),default='studies/reshoots')
    run(p.parse_args())
