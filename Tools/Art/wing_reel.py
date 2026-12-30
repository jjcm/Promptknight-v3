"""Match the three 60 Hz Unreal takes in the folded wing study.

Input is the six private -NightReview directories. The public folder contains
only the resulting movie and anonymous numeric WingVisibility.json. The
camera in the movie is independent of the visibility test camera grid.
"""
import argparse
from hashlib import sha256
from pathlib import Path
import subprocess
import sys

from PIL import Image,ImageDraw

sys.path.insert(0,str(Path(__file__).resolve().parent))
from stock_reel import DIM,ICE,INK,PALETTE,PROOF,WHITE,W,read,text

H=1010
# action, original and revised folders, common frames, start yaw, sweep, pitch,
# zoom, crop in 1080p source and copy
SHOTS=[
    ('idle','plume','plume',165,-22,148,10,1.084,(222,0,1697,1080),
     'Where did the wings go?',
     'A folded wing could pass the joint checks and still disappear into the chest.'),
    ('walk','stride','stride',125,-137,54,6,1.73,(222,0,1697,1080),
     'Leave room for the wing to swing',
     'We measure the chest, then ease each shoulder out just far enough to clear it.'),
    ('drive','wings','cover',107,-36,0,16,1.37,(390,295,1346,995),
     'Watch the feathers as the weapon comes up',
     'We widened the tips, anchored the roots to the chest and kept the recorded grip.'),
]


def load_pair(folder,report,shot):
    action,old,new,length,yaw,sweep,pitch,zoom=shot[:8]
    pair=[]
    for label,name,suffix in [('before',old,'missing102c'),('after',new,'candidatet103')]:
        base=folder/(name+suffix)
        pkg,=(base/'Saved/QA/stage/Skins').glob('*.pns')
        meta=read(base/'measurements.json')
        if (meta['source']!=report[label]['drive']['sha256'] or
            sha256(pkg.read_bytes()).hexdigest()!=meta['source']):
            raise ValueError('Unexpected game export')
        settings=dict(gun=3,profile=3,phase=0,yaw=yaw,pitch=pitch,zoom=zoom,
                      focus='none' if action=='idle' else 'chest')
        if any(meta[k]!=v for k,v in settings.items()):
            raise ValueError('Mismatched cameras')
        flags=next(line.split() for line in (base/'log-ue.log').read_text().splitlines()
                   if 'LogInit: Command Line:' in line)
        if any(f'-Night{k}={v}' not in flags for k,v in
               dict(Shot=action,Hz=60,Sweep=sweep,Warmup=24,Phase=0).items()):
            raise ValueError('Mismatched clocks')
        files=sorted((base/'Saved/Review'/name).glob('*.png'))
        if len(files)<length or any(f.name.lower()!=f'{pkg.stem}_{action}_{i:05d}.png'
                                    for i,f in enumerate(files)):
            raise ValueError('Invalid frame sequence')
        pair.append(files[:length])
    return pair


def slab(index,report):
    action,*_,headline,explanation=SHOTS[index]
    base=Image.new('RGB',(W,H),INK)
    d=ImageDraw.Draw(base)
    text(d,(38,42),'PROMPTKNIGHT    /    MOTION LAB',24,ICE)
    stamp=['AT REST','WALK','WEAPON SWAP'][index]
    text(d,(W-38,42),f'0{index+1}   /   03      {stamp}',22,DIM,'bold','rm')
    text(d,(38,94),headline,44)
    text(d,(W-38,98),'HALF SPEED',22,ICE,'bold','rm')
    text(d,(38,818),explanation,32)
    for i,key in enumerate(['before','after']):
        x=38+812*i
        c=PALETTE[i]
        text(d,(x,159),('Before','After')[i],30,c)
        if action=='drive':
            a=report[key]
            text(d,(x,893),f'{a["drive"]["belowAllLimits"]} / 240 weapon tests passed',31,c)
            text(d,(x,948),f'{a["contacts"]:,} hand checks   ·   {a["hammer"]["swings"]} hammer hits',25,DIM,'regular')
            continue
        stats=report['tests'][0][key]['byAction'][action]
        pct=stats['visiblePct']
        text(d,(x,886),f'{pct:.1f}%',36,c)
        text(d,(x+141,886),'of the outer wing visible',27,WHITE,'regular')
        d.rounded_rectangle((x,924,x+792,938),7,'#233253')
        d.rounded_rectangle((x,924,x+round(792*pct/100),938),7,c)
    if action!='drive':
        samples=stats['samples']
        text(d,(38,972),f'Measured across {samples} separate test views using the same outer wing triangles on each rig.',22,DIM,'regular')
    return base


def write(folder,output):
    report=read(PROOF/'WingVisibility.json')
    scenes=[load_pair(folder,report,shot) for shot in SHOTS]
    options=['ffmpeg','-hide_banner','-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgb24',
             '-s',f'{W}x{H}','-r','30','-i','-','-an','-pix_fmt','yuv420p','-c:v','libx264',
             '-threads','7','-preset','medium','-crf','17','-movflags','+faststart',str(output)]
    with subprocess.Popen(options,stdin=subprocess.PIPE) as proc:
        for index,pair in enumerate(scenes):
            base=slab(index,report)
            crop=SHOTS[index][8]
            for n,files in enumerate(zip(*pair)):
                img=base.copy()
                d=ImageDraw.Draw(img)
                for j,path in enumerate(files):
                    x=38+812*j
                    text(d,(x+792,161),f'FRAME {n:03d}',21,DIM,'bold','rm')
                    with Image.open(path) as frame:
                        if frame.size!=(1920,1080):raise ValueError('Expected 1080p')
                        shot=frame.crop(crop).convert('RGB').resize((792,580),Image.Resampling.LANCZOS)
                    img.paste(shot,(x,194))
                proc.stdin.write(img.tobytes())
        proc.stdin.close()
        if proc.wait():raise RuntimeError('Encoding failed')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('captures',type=Path)
    parser.add_argument('output',type=Path)
    args=parser.parse_args()
    write(args.captures,args.output)
