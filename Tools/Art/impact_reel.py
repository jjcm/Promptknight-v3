"""Publish two instrumented UE runs at the same Beacon Hill house.

Audio is the real Unreal mix. Correlate the source impact against the mix and
trim the engine's pre-roll once per clip. The replay is silent and quarter speed.
"""
from argparse import ArgumentParser
from pathlib import Path
import csv
import json
import re
import subprocess
import wave

import numpy as np
from PIL import Image, ImageDraw

from ledge_reel import ROOT, PROOF, SAVE, FOG, WHITE, ICE, TINT, label
from workshop import pcm, cue_time

WIDTH, HEIGHT, FPS = 1600, 900, 60
W, H = WIDTH, 1008
ORANGE = "#ffb058"
INK = "#101831"
STROKE = "#2b395e"


class Run:
    def __init__(self,tag):
        self.tag=tag
        self.root=SAVE/'Plates'/tag
        self.video=self.root/'raw.mp4'
        with open(SAVE/'Shots'/tag/'travel.csv') as f:
            self.rows=list(csv.DictReader(f))
        self.count=len(self.rows)-1
        self.log=(self.root/'take.log').read_text()
        self.track=pcm(SAVE/'BouncedWavFiles'/(tag+'.wav'))
        report=json.loads(subprocess.check_output(['ffprobe','-v','error','-show_streams','-of','json',str(self.video)]))
        v=report['streams'][0]
        assert int(v['nb_frames'])==self.count and (v['width'],v['height'],v['r_frame_rate'])==(WIDTH,HEIGHT,'60/1')
        assert self.track.shape[1]==2 and .03 < abs(self.track).max() < .995
        event=re.findall(r'Impact contact (\d+) pos .*? speed ([\d.]+) shared 0.0 damage (\d+) on (\d+) material (\d+)',self.log)
        changed=[i-1 for i in range(1,len(self.rows)) if int(self.rows[i]['integrity'])<int(self.rows[i-1]['integrity'])]
        assert len(changed)==len(event)>0
        self.hit=changed[0]
        self.impact=[]
        offsets=[]
        for i,(panel,velocity,damage,hp,material) in zip(changed,event):
            t=i/FPS
            at,score=cue_time(self.track,pcm(SAVE/'AudioSource/MotorBump.wav'),1.,t+.75)
            offsets.append(at-t)
            self.impact.append(dict(frame=i,seconds=round(t,4),panel=int(panel),kmh=round(float(velocity)*.036,2),
                                    damage=int(damage),before=int(hp),remaining=max(0,int(hp)-int(damage)),
                                    vehicleHP=int(self.rows[i+1]['integrity']),contact=str(material),
                                    originalCue=round(float(at),6),correlationGain=round(score,4)))
        self.preroll=float(np.median(offsets))
        assert .70<self.preroll<.83 and np.ptp(offsets)<.009
        self.event=self.impact[0]
        self.cleared='Night crossing w111b1 ran ' in self.log
        assert self.event['panel']==111 and self.event['before']==160 and self.event['contact']=='0'
        assert self.cleared==(self.event['remaining']==0)
        assert ('Night crossing w111b1 blocked ' in self.log) != self.cleared
        self.tint=TINT if self.cleared else ORANGE

    def audio(self):
        start=round(self.preroll*48000)
        n=self.count*800
        s=self.track[start:start+n].copy()
        s[:720]*=np.linspace(0,1,720)[:,None]
        s[-2400:]*=np.linspace(1,0,2400)[:,None]
        return np.pad(s,((0,n-len(s)),(0,0)))

    def receipt(self):
        return dict(run=self.tag,route="w111b1",fps=FPS,travelledMetres=round(.01*float(self.rows[-1]['station']),3),
                    crossed=self.cleared,frames=self.count,trimSeconds=round(self.preroll,6),impacts=self.impact)

    def frames(self):
        proc=subprocess.Popen(['ffmpeg','-v','error','-threads','2','-i',str(self.video),
                               '-f','rawvideo','-pix_fmt','rgb24','-'],stdout=subprocess.PIPE)
        try:
            for index in range(self.count):
                frame=proc.stdout.read(WIDTH*HEIGHT*3)
                assert len(frame)==WIDTH*HEIGHT*3
                yield index,Image.frombytes('RGB',(WIDTH,HEIGHT),frame)
        finally:
            proc.stdout.close()
            assert proc.wait()==0


def meter(d,x,y,run,index,width):
    arrived=index>=run.hit
    left=run.event['remaining'] if arrived else run.event['before']
    col=run.tint if arrived else WHITE
    label(d,x,y,'FRONT WALL',16,FOG)
    label(d,x+width,y,f'{left} / 160 HP',20,col,'bold','rm')
    y+=20
    d.rounded_rectangle((x,y,x+width,y+12),radius=5,fill=STROKE)
    if left:d.rounded_rectangle((x,y,x+round(left*width/160),y+12),radius=5,fill=col)


def single(index,run,view,order,brand):
    arrival=index>=run.hit
    speed=run.event['kmh'] if arrival else float(run.rows[index]['motor'])*.036
    base=Image.new('RGB',(W,H),INK)
    base.paste(view,(0,0))
    d=ImageDraw.Draw(base)
    d.rectangle((0,900,round(W*(index+1)/run.count),903),run.tint)
    base.paste(brand,(34,928),brand)
    label(d,112,936,'BEACON HILL    /    0'+str(order),17,FOG)
    label(d,112,969,'DUNE BUGGY',34,WHITE,'heavy')
    d.line((407,924,407,988),fill=STROKE,width=2)
    label(d,448,936,'IMPACT SPEED' if arrival else 'ROAD SPEED',16,FOG)
    label(d,448,971,f'{speed:.1f} km/h',36,run.tint,'heavy')
    label(d,720,936,'IMPACT DAMAGE',16,FOG)
    label(d,720,971,str(run.event['damage']) if arrival else '—',36,WHITE,'heavy')
    meter(d,973,942,run,index,295)
    label(d,1559,955,('BREACH' if run.cleared else 'HELD') if arrival else 'APPROACH',38,run.tint if arrival else FOG,'heavy','rm')
    return base


def side(index,views,runs):
    page=Image.new('RGB',(W,H),INK)
    d=ImageDraw.Draw(page)
    label(d,40,57,'BEACON HILL',42,WHITE,'heavy')
    label(d,310,57,'Same wall, two speeds',26,FOG)
    label(d,W-40,57,'QUARTER SPEED REPLAY',22,ICE,'bold','rm')
    for j,(frames,run) in enumerate(zip(views,runs)):
        x=j*800
        page.paste(frames[index],(x+2,118))
        label(d,x+36,822,f"{run.event['kmh']:.1f} km/h",54,run.tint,'heavy')
        arrived=index>=0
        if arrived:label(d,x+764,822,f"{run.event['damage']} damage",32,WHITE,'bold','rm')
        meter(d,x+36,915,run,run.hit+index,728)
    return page


def publish(a,b):
    runs=[Run(a),Run(b)]
    assert not runs[0].cleared and runs[1].cleared
    assert all(runs[0].rows[0][k]==runs[1].rows[0][k] for k in ['x','y','z','heading'])
    temp=SAVE/'QA/Impacts317'
    temp.mkdir(exist_ok=True,parents=True)
    wavefile=temp/'Mix.wav'
    movie=temp/'Wall.mp4'
    # Same playback gain on both unmodified takes.
    stereo=np.concatenate([run.audio() for run in runs])
    peak=float(np.max(np.abs(stereo)))
    gain=min(4.,.91/peak)
    with wave.open(str(wavefile),'wb') as f:
        f.setparams((2,2,48000,0,'NONE','Uncompressed'))
        f.writeframes((stereo*gain*32767).astype('<i2').tobytes())
    brand=Image.open(ROOT/'Content/Ink/Brand.png').convert('RGBA')
    brand.thumbnail((56,56),Image.Resampling.LANCZOS)
    proc=subprocess.Popen(['ffmpeg','-hide_banner','-loglevel','error','-y','-f','rawvideo','-s',f'{W}x{H}',
                           '-pix_fmt','rgb24','-framerate',str(FPS),'-i','-','-i',str(wavefile),
                           '-c:v','libx264','-threads','4','-preset','veryfast','-crf','16','-pix_fmt','yuv420p',
                           '-c:a','aac','-b:a','192k','-af','apad','-shortest','-movflags','+faststart',str(movie)],stdin=subprocess.PIPE)
    replay=range(-38,52)
    try:
        pairs=[{},{}]
        for j,run in enumerate(runs):
            print(run.receipt(),flush=True)
            for i,im in run.frames():
                t=i-run.hit
                if t in replay:pairs[j][t]=im.crop((402,111,1198,761))
                frame=single(i,run,im,j+1,brand)
                proc.stdin.write(frame.tobytes())
        for i in replay:
            im=side(i,pairs,runs)
            if i==34:im.save(temp/'Result.jpg',quality=94)
            raw=im.tobytes()
            for _ in range(4):proc.stdin.write(raw)
    finally:
        proc.stdin.close()
        assert proc.wait()==0
    meta=json.loads(subprocess.check_output(['ffprobe','-v','error','-show_streams','-of','json',str(movie)]))['streams']
    frames=sum(run.count for run in runs)+len(replay)*4
    assert len(meta)==2 and int(meta[0]['nb_frames'])==frames and abs(float(meta[1]['duration'])-frames/FPS)<.05
    dst=PROOF/'Motors'
    for name in ['Wall.mp4','Result.jpg']:(temp/name).replace(dst/name)
    receipt=dict(scene="Beacon Hill",weapon="Dune Buggy",takes=[run.receipt() for run in runs],
                 overlays="Measured from the server contact log. The final split view is a silent 0.25x replay.",
                 gain=gain,frames=frames)
    (PROOF/'Validation/Island/Beacon317.json').write_text(json.dumps(receipt,indent=2)+'\n')
    print('Checked',frames,'frames at',FPS,'Hz. Video and audio lengths agree.')


if __name__=='__main__':
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('--slow',default='brake317a')
    parser.add_argument('--fast',default='breach317a')
    args=parser.parse_args()
    publish(args.slow,args.fast)
