"""Cut the matched UE camera takes for the rigging article. No pose interpolation.

Reads private 60 Hz captures from the two controlled missing-mount tests and
separate same-input diagnostics from the packaged Development executable.
Publish only the original chicken's comparative reel and its numeric strip.
"""
from pathlib import Path
from functools import lru_cache
import argparse
import csv
import hashlib
import json
import math
import re
import subprocess

from PIL import Image,ImageDraw

from ledge_reel import font

HERE=Path(__file__).resolve().parents[2]
PROOF=HERE/'Proof/Validation/Timing/GPU'
INK='#0b1225'
WHITE='#f5f7fc'
DIM='#afc0db'
ICE='#7ee8ff'
PALETTE=['#ff9983','#d8fd58']
W,H=1680,1032
LEN=236
CUE=181
NAMES=('fullref','missing102c')


def read(path):
    return json.loads(path.read_bytes())


class Take:
    def __init__(self,folder,index):
        name=NAMES[index]
        rec=folder/('wings'+name)
        diag=folder/('analyze'+name)
        proof=read(PROOF/'StockTransitions.json')['tests'][0]
        expected=proof[('perClipRepair','sharedMount')[index]]
        for root in [rec,diag]:
            pkg,=(root/'Saved/QA/stage/Skins').glob('*.pns')
            if hashlib.sha256(pkg.read_bytes()).hexdigest()!=expected['sha256']:
                raise ValueError('Wrong test bundle')
        meta=read(rec/'measurements.json')
        if (meta!={**meta,'source':expected['sha256'],'phase':0,'yaw':-36,'zoom':1.37,
                  'pitch':16,'focus':'chest','profile':3,'gun':3} or len(meta['contacts'])!=LEN):
            raise ValueError('Mismatched camera')
        self.files=sorted((rec/'Saved/Review/wings').glob(pkg.stem+'_drive_*.png'))
        if len(self.files)!=LEN or any(not f.name.endswith(f'_{j:05d}.png') for j,f in enumerate(self.files)):
            raise ValueError('Missing frame')
        log=(diag/'script.log').read_text()
        with (diag/'Saved/QA'/(pkg.stem+'-drive-3-3.csv')).open() as f:rows=list(csv.DictReader(f))
        if len(rows)!=720 or any(int(r['frame'])!=j or abs(float(r['seconds'])-j/60.)>.00001 for j,r in enumerate(rows)):
            raise ValueError('Diagnostics are not at 60 Hz')
        self.turn=[float(r['angle']) for r in rows[:LEN]]
        if not all(math.isfinite(x) and 0<=x<=180 for x in self.turn):raise ValueError('Invalid angle')
        self.count=expected['atOrOverAnyLimit']
        # -NightBranch=wristL prints the actual wrist turn above 500 deg/s.
        # Unlogged samples are NOT zero. Plot the complete max-joint
        # diagnostic instead. Read wrist angles only on the measured beat.
        turns=[float(v) for t,v in re.findall(r'TraceJoint (\S+) .*? wristL=([\d.]+)',log) if abs(float(t)-CUE/60.)<.00001]
        self.wrist,=turns
        if (self.wrist!=[146.94,12.43][index] or self.wrist>self.turn[CUE]+.01
                or any(abs(c-float(r['grip']))>.001 for c,r in zip(meta['contacts'][160:194],rows[160:194]))):
            raise ValueError('Check phase and mirrored joint')
        self.key=expected['sha256']

    @lru_cache(6)
    def image(self,n,detail):
        with Image.open(self.files[n]) as im:
            if im.size!=(1920,1080):raise ValueError('Expected 1080p')
            rect=(400,390,1260,1020) if detail else (238,0,1712,1080)
            return im.convert('RGB').crop(rect).resize((792,580),Image.Resampling.LANCZOS)


def text(d,xy,copy,size,color=WHITE,face='bold',anchor='lm'):
    d.text(xy,copy,font=font(face,size),fill=color,anchor=anchor)


def screen(results,detail):
    out=Image.new('RGB',(W,H),INK)
    d=ImageDraw.Draw(out)
    text(d,(38,43),'PROMPTKNIGHT    /    MOTION LAB',24,ICE)
    text(d,(38,94),'Watch the left wing during a weapon swap' if detail else 'Both grips passed the hand check. Then we switched weapons.',43)
    text(d,(W-38,43),'UNREAL ENGINE     /     60 Hz',22,DIM,'bold','rm')
    for i,t in enumerate(results):
        x=38+i*812
        text(d,(x,160),['Each pose fixed separately','One grip shared across poses'][i],30,PALETTE[i])
        text(d,(x+792,161),f'{240-t.count} / 240 passed',23,DIM,'bold','rm')
    text(d,(38,806),'Largest joint turn per frame',23,WHITE)
    text(d,(W-38,806),'85° review limit',22,DIM,'regular','rm')
    for a in (0,85,150):
        y=round(978-.88*a)
        text(d,(95,y),f'{a}°',19,DIM,'regular','rm')
        if a==85:
            for x in range(111,1641,19):d.line((x,y,min(x+11,1641),y),'#91a2be',2)
        else:d.line((110,y,1641,y),'#2a3b5c',1)
    for n in (0,60,120,180,235):
        x=pos(n)
        text(d,(x,1002),f'{n/60:.2f} s',18,DIM,'regular','mm' if n<235 else 'rm')
    for index,t in enumerate(results):
        d.line([(pos(i),round(978-.88*value)) for i,value in enumerate(t.turn)],
               fill=PALETTE[index],width=3,joint='curve')
    return out


def pos(n):return round(111+n/(LEN-1)*1530)


def compose(results,base,n,detail,explain):
    out=base.copy()
    d=ImageDraw.Draw(out)
    label='FRAME '+str(n).zfill(3)
    if explain:label+='   /   16.7 ms between poses'
    elif detail:label+='   /   SLOW REPLAY'
    text(d,(W-38,98),label,21,DIM,'bold','rm')
    x=pos(n)
    d.line((x,840,x,984),WHITE,2)
    for i,t in enumerate(results):
        left=38+i*812
        out.paste(t.image(n,detail),(left,194))
        y=round(978-.88*t.turn[n])
        d.ellipse((x-7,y-7,x+7,y+7),PALETTE[i],INK,2)
        if explain:
            d.rounded_rectangle((left+22,212,left+372,284),12,INK)
            text(d,(left+39,248),f'{t.wrist:.1f}°',43,PALETTE[i],'heavy')
            text(d,(left+352,248),'left wrist turn',24,WHITE,'bold','rm')
    return out


def make(folder,video,proof):
    pair=[Take(folder,idx) for idx in range(2)]
    # First play the whole sequence, then revisit a single swap. Each video
    # frame always comes from a single render on both sides, including holds.
    timeline=[(n,False,1) for n in range(LEN)]
    timeline+=[(n,True,130 if n==CUE else 16 if n==180 else 7) for n in range(163,199)]
    bases=[screen(pair,detail) for detail in [False,True]]
    flags=['ffmpeg','-hide_banner','-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgb24','-s',f'{W}x{H}',
           '-r','60','-i','-','-an','-pix_fmt','yuv420p','-c:v','libx264','-threads','7','-preset','medium','-crf','17',
           '-movflags','+faststart',str(video)]
    with subprocess.Popen(flags,stdin=subprocess.PIPE) as proc:
        for n,detail,reps in timeline:
            pixels=compose(pair,bases[detail],n,detail,n==CUE and detail).tobytes()
            for _ in range(reps):proc.stdin.write(pixels)
        proc.stdin.close()
        if proc.wait():raise RuntimeError('Encoding failed')
    proof.write_text(json.dumps(dict(
        origin='Packaged Mac Development build, two private copies of the same original chicken. Camera renders and diagnostics are separate runs on the same 60 Hz rehearsal input. Frame numbers start at zero.',
        setup=dict(gun=3,scenario=3,hz=60,angle=-36,pitch=16,zoom=1.37,focus='chest',warmup=24),
        units='Degrees of world-space rotation since the previous simulation tick. Graph uses the largest turn across all joints. Labels use the left wrist only.',
        limits='The 240-case totals are from StockTransitions.json. They count cases which failed any gameplay limit, including wrist turns and grip distance.',
        videoFrames=sum(row[-1] for row in timeline),clipFrames=LEN,highlight=CUE,
        comparison=[dict(sha256=t.key,leftWristAtHighlight=t.wrist,largestTurn=t.turn) for t in pair],
        mp4=hashlib.sha256(video.read_bytes()).hexdigest()),indent=2)+'\n')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('captures',type=Path)
    p.add_argument('output',type=Path)
    args=p.parse_args()
    make(args.captures,args.output,args.output.with_suffix('.json'))
