"""Build an Unreal camera list from the placed scene locations in a game log."""
import argparse
from pathlib import Path
import re

ROOT=Path(__file__).resolve().parents[2]
PATTERN=re.compile(r"Wayside\. (.+?) in (.+?), (with a socket|no socket)\. Camera (-?\d+), (-?\d+), (-?\d+) yaw (-?\d+) pitch (-?\d+)\.")

def plan(log,path):
    lines=[]
    for name,area,offer,x,y,z,yaw,pitch in PATTERN.findall(log.read_text()):
        tag=re.sub('[^a-z0-9]','',name.lower().removeprefix('the '))
        label=f'wayside{len(lines):02d}_{tag}'
        lines.append(f'{label},{x},{y},{z},{pitch},{yaw},76,water\n')
    if not lines or len(lines)>80:
        raise ValueError(f'Expected one assembly in {log}, found {len(lines)} scenes')
    path.parent.mkdir(parents=True,exist_ok=True)
    path.write_text(''.join(lines))
    print(len(lines),path)

if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('log',type=Path)
    cli.add_argument('name')
    opt=cli.parse_args()
    if not re.fullmatch('[a-z0-9_]+',opt.name):cli.error('Use a short test name')
    plan(opt.log,ROOT/'Saved/Views'/(opt.name+'.csv'))
