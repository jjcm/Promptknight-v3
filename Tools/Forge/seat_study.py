"""Non-destructive evaluation of post-transfer tangents against the selected body cuts."""
from pathlib import Path
import json,sys,numpy as np
import pose,approach,export

def run(key,out,limit=.95):
    if out in ('cut','clips','ref','films') or not out.startswith('seat'):raise ValueError('Need isolated output')
    a=pose.Actor(json.loads((Path('assets')/key/'creature.json').read_text())['bind'])
    src=Path('runs')/key
    folder=src/'cut'
    for path in sorted(folder.glob('*.json')):
        clip=export.load_clip(a,folder,path.stem)
        if clip.gun>=0:
            for p in clip.poses:
                approach.solve(p,a.aux['gripArms'][0],limit)
            import tentacles
            tentacles.ground(clip)
        clip.store(src/out)
    print(key,out,flush=True)
if __name__=='__main__':
    for key in sys.argv[2:]:run(key,sys.argv[1])
