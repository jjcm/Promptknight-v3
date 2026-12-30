"""Check the Unreal mixer against 42 logged footfalls on three body sizes.

Feed the same deterministic NightTrialRun to each skin. Supply three
capture directories in small, medium, large order. Only the first part of
each sprint is included in the optional synchronized movie.
"""
import argparse
import csv
import json
import math
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import wave

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'Tools/Art'))
from route_film import step_time
from workshop import pcm

CAST = [('guest_pea', 'Pea Pilot'), ('sol', 'Sol'), ('guest_bulk', 'Anchor Ace')]
RATE = 48000
FPS = 30
LENGTH = 105


def analyze(folder, key, name, areas):
    log = (folder/'unreal.log').read_text(errors='replace')
    prefix, = re.findall(r'Night mixer recording (\w+) ', log)
    end, frames = re.findall(r'\[ *(\d+)\]LogTemp: Display: Outing complete '+key+r' frames (\d+)', log)[0]
    label = folder/'Saved/Shots'/prefix
    mix = pcm(folder/'Saved/BouncedWavFiles'/(prefix+'.wav'))
    if len(mix) <= int(frames)*RATE/FPS or mix.shape[1]!=2 or 'Log file closed' not in log:
        raise ValueError('Incomplete stereo bounce')
    sequence = list(csv.DictReader((label/'travel.csv').read_text().splitlines()))
    if len(sequence)!=int(frames) or abs(float(sequence[30]['t'])-1)>.001:
        raise ValueError('Use a complete 30 Hz route')
    header = re.compile(r'\[ *(\d+)\]LogTemp: Display: Night footstep (\S+) (\w+) (\S+) (\w+) (\S+) (\w+) (\S+)')
    signal = mix.mean(1)
    area = areas[key]
    delta = math.log2(6290/area)
    target = 2**((4/12)*delta/math.sqrt(.81+delta*delta))
    bank, rates, found, offsets = {}, [], [], []
    for frame,t,shoe,rate,ground,a,other,b in header.findall(log):
        event = (float(t), shoe, float(rate), ground, float(a), other, float(b))
        if abs(event[2]/target-1)>.0231 or abs(math.hypot(event[4], event[6])-1)>.0002:
            raise ValueError('Footstep outside the size or ground-mix tolerance')
        rates.append(event[2])
        match = step_time(signal, bank, event)
        if match is None:
            raise ValueError('Cannot hear logged contact')
        found.append(match)
        local = int(frame) - (int(end)-int(frames))
        offsets.append(event[0]+match[0]-local/FPS)
    if len(found)!=14 or not np.isfinite(found).all():
        raise ValueError('Unexpected footstep count or invalid recording')
    when,confidence,error = np.array(found).T
    delay = np.median(offsets)
    spread = max(abs(np.array(offsets)-delay))
    if min(confidence)<.45 or spread>1/FPS or np.median(error)>.08:
        raise ValueError('Step, heel and surface did not agree with the rendered movement')
    report = dict(name=name, area_cm2=round(area,1), target=round(target,4),
                  observed_median=round(float(np.median(rates)),4), contacts=len(found),
                  correlation_min=round(float(min(confidence)),4),
                  median_mix_error=round(float(np.median(error)),4),
                  max_aligned_error_ms=round(float(spread*1000),2))
    start = round(delay*RATE)
    return report, label, mix[start:start+LENGTH*(RATE//FPS)], rates


def inspect(folders):
    with (ROOT/'Proof/Validation/Balance.csv').open() as f:
        areas = {r['skin']:float(r['body_cm2'])+float(r['head_cm2']) for r in csv.DictReader(f)}
    results = [analyze(p, k, n, areas) for p, (k, n) in zip(folders, CAST, strict=True)]
    if not all(a>b>c for a,b,c in zip(*(v[3] for v in results), strict=True)):
        raise ValueError('The three sizes lost their pitch order')
    return results


def movie(cases, out):
    from PIL import Image, ImageDraw, ImageFont
    atlas = ROOT/'Server/site/assets'
    bold = ImageFont.truetype(str(atlas/'BarlowCondensed-ExtraBold.ttf'), 53)
    medium = ImageFont.truetype(str(atlas/'Reef-Bold.ttf'), 24)
    face = ImageFont.truetype(str(atlas/'Reef-Medium.ttf'), 23)
    navy, muted, white, lime, cyan = '#0b142b','#8eaccb','#fffdf4','#dbff44','#69e9ff'
    columns, height = (32,644,1256), 1040
    width = 1888
    waves, audio = [], []
    with tempfile.TemporaryDirectory() as stage:
        voice = Path(stage)/'recording.wav'
        for report, folder, clip, _ in cases:
            # Keep the timing and level relationships. Apply one gain to all
            # three captures, with ten ms fades to avoid clicks at the edits.
            sample = clip.copy()
            ramp = np.linspace(0.,1.,RATE//100)[:,None]
            sample[:len(ramp)] *= ramp
            sample[-len(ramp):] *= ramp[::-1]
            audio.append(sample)
            waves.append(np.array([np.max(abs(x)) for x in np.array_split(sample,128)]))
        peak = max(max(v) for v in waves)
        with wave.open(str(voice), 'wb') as f:
            f.setparams((2,2,RATE,0,'NONE',''))
            f.writeframes(np.rint(np.concatenate(audio)*(.82*32767/peak)).astype('<i2').tobytes())
        ff = ['ffmpeg','-nostdin','-hide_banner','-loglevel','error','-n',
              '-f','rawvideo','-pixel_format','rgb24','-video_size',f'{width}x{height}',
              '-framerate',str(FPS),'-i','pipe:0','-i',str(voice),'-c:v','libx264',
              '-crf','17','-preset','fast','-pix_fmt','yuv420p','-c:a','aac','-b:a','192k',
              '-movflags','+faststart',str(out)]
        with subprocess.Popen(ff, stdin=subprocess.PIPE) as proc:
            for i in range(LENGTH*len(cases)):
                active, frame = divmod(i,LENGTH)
                board = Image.new('RGB',(width,height),navy)
                d = ImageDraw.Draw(board)
                d.text((34,25),'FOOTSTEPS',font=bold,fill=white)
                d.text((width-35,59),'PROMPTKNIGHT    /    SOUND CHECK',font=medium,anchor='rm',fill=cyan)
                for j,(r,folder,clip,_) in enumerate(cases):
                    x = columns[j]
                    live = active==j
                    color = lime if live else muted
                    d.rounded_rectangle((x,112,x+599,1004),16,fill='#17294b' if live else '#101f38')
                    d.text((x+24,132),r['name'].upper(),font=bold,fill=white if live else muted)
                    d.text((x+574,163),f"{r['observed_median']:.2f}×",font=medium,anchor='rm',fill=color)
                    with Image.open(folder/f'f{frame:06d}.png') as original:
                        if original.size!=(1280,720):
                            raise ValueError('Use 1280 × 720 frames from the 30 Hz test')
                        shot = original.convert('RGB').crop((280,0,1000,720))
                    # Keep all three subjects visible. They travel the same course.
                    shot = shot.resize((600,600),Image.Resampling.LANCZOS)
                    if not live:
                        shot = Image.blend(shot, Image.new('RGB',shot.size,navy),.39)
                    board.paste(shot,(x,214))
                    for n,v in enumerate(waves[j]):
                        bar = 2+round(36*math.sqrt(v/peak))
                        left = x+46+4*n
                        played = live and n*LENGTH < (frame+1)*128
                        d.line((left,884-bar,left,884+bar),fill=lime if played else '#48698e',width=2)
                    area = f"{r['area_cm2']:,.0f} cm²"
                    d.text((x+24,964),area,anchor='lm',font=face,fill=muted)
                    d.text((x+574,964),'PLAYING' if live else 'MUTED',anchor='rm',font=medium,fill=color)
                    if live:
                        d.rounded_rectangle((x-1,111,x+600,1005),16,outline=lime,width=4)
                proc.stdin.write(board.tobytes())
            proc.stdin.close()
            if proc.wait():
                raise RuntimeError('Movie encoding failed')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('folders', type=Path, nargs=3)
    cli.add_argument('--movie', type=Path)
    args = cli.parse_args()
    rows = inspect(args.folders)
    if args.movie:
        movie(rows,args.movie)
    print(json.dumps(dict(source='Unreal deterministic stereo mixer, 48 kHz. One trial run per skin at 30 Hz.',
                          measurement='Shoe and floor matched to the stereo mix. Playback rates are relative to the original samples.',
                          test='Tools/Sound/step_sizes.py',results=[r[0] for r in rows]),indent=2))
