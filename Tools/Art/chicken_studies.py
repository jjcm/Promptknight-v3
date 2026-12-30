"""Build the two synchronized, text-free chicken studies for /rigging.

Each pair is one video stream so a seek always lands on matching 60 Hz game
ticks. Captures and telemetry must match the two published synthetic tests.
"""
from argparse import ArgumentParser
from pathlib import Path
import subprocess
import sys

from PIL import Image

sys.path.insert(0,str(Path(__file__).resolve().parent))
from stock_reel import Take,PROOF,read,CUE
from wing_reel import SHOTS,load_pair

DEST=PROOF.parents[2]/'FromPrompt'
PANEL=(792,580)


def write(name,pairs,fps,poster):
    options=['ffmpeg','-hide_banner','-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgb24',
             '-s','1584x580','-r',str(fps),'-i','-','-an','-pix_fmt','yuv420p','-c:v','libx264',
             '-threads','7','-preset','medium','-crf','18','-g',str(fps),'-movflags','+faststart',
             str(DEST/(name+'.mp4'))]
    with subprocess.Popen(options,stdin=subprocess.PIPE) as proc:
        for n,(left,right) in enumerate(pairs):
            if left.size!=PANEL or right.size!=PANEL:raise ValueError('Different panels')
            image=Image.new('RGB',(1584,580))
            image.paste(left)
            image.paste(right,(792,0))
            if n==poster:image.save(DEST/(name+'.jpg'),quality=91,optimize=True)
            proc.stdin.write(image.tobytes())
        proc.stdin.close()
        if proc.wait():raise RuntimeError('Encoding failed')


def swap(captures):
    left,right=Take(captures,0),Take(captures,1)
    report=read(PROOF/'Grip.json')
    if not (CUE==report['highlight']==181 and
            [item['sha256'] for item in report['comparison']]==[left.key,right.key]):
        raise ValueError('Weapon swap comparison changed')
    for frame in range(136,227):
        yield left.image(frame,True),right.image(frame,True)


def feathers(captures):
    report=read(PROOF/'WingVisibility.json')
    def crop(file,rect):
        with Image.open(file) as f:
            if f.size!=(1920,1080):raise ValueError('Expected game captures at 1080p')
            return f.crop(rect).convert('RGB').resize(PANEL,Image.Resampling.LANCZOS)
    for shot in SHOTS:
        for a,b in zip(*load_pair(captures,report,shot)):
            yield crop(a,shot[8]),crop(b,shot[8])


if __name__=='__main__':
    cli=ArgumentParser(description=__doc__)
    cli.add_argument('captures',type=Path)
    folder=cli.parse_args().captures
    write('swap',swap(folder),12,181-136)
    write('feathers',feathers(folder),30,18)
