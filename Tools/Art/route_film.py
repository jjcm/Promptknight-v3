"""Encode a complete in-game sprint with the sounds that Unreal mixed.

For example, launch -NightExercise=survey -NightTravel=teasnow0 -NightFell
-NightFly -NightHz=30 -NightOut=fir01 -NightBounce=fir01 -NightListen=74
with NIGHT_MIXDOWN=1. Verify the sound timing against material contacts or
impacts. This is a normal third-person camera with only player input replayed.
"""
import argparse
from collections import Counter
import csv
import json
from pathlib import Path
import re
import os
import shutil
import subprocess
import sys
from types import SimpleNamespace

import numpy as np
from workshop import pcm, cue_time
from shoreline import TITLES, ROOT

SAVED=ROOT/'Saved'


def contacts(name):
    header=re.compile(r'Night footstep (\S+) (\w+) (\S+) (\w+) (\S+) (\w+) (\S+)')
    floor=[]
    sky=[]
    for line in (SAVED/(name+'.log')).read_text(errors='ignore').splitlines():
        m=header.search(line)
        if m:
            t,kind,rate,major,a,minor,b=m.groups()
            assert abs(float(a)**2+float(b)**2-1)<.0002
            floor.append((float(t),kind,float(rate),major,float(a),minor,float(b)))
        if 'Night pasture ' in line:
            t,region,covered,gain,ocean=line.split('Night pasture ',1)[1].split()[:5]
            sky.append([float(t),int(region),int(covered),float(gain),float(ocean)])
    return floor,sky


def step_time(signal,sounds,event):
    """Match a pitch-shifted step by waveform, independent of shoe loudness.

    Each impact actually emits three voices. Fit the two known ground
    recordings in the same time window to verify the delivered blend.
    """
    from scipy.signal import correlate
    t,foot,rate,major,a,minor,b=event
    def resample(key):
        if key not in sounds:
            sounds[key]=pcm(SAVED/'AudioSource'/(key+'.wav')).mean(1)[:7200]
        x=sounds[key]
        return np.interp(np.arange(0,len(x),rate),np.arange(len(x)),x)
    # Find the common trigger using the whole contact. A soft heel can be
    # quieter than its ground layer. Estimate the three gains independently
    # below, so a wrong surface balance still fails verification.
    layers=[resample(key) for key in (foot,major,minor)]
    n=min(map(len,layers))
    model=np.column_stack([x[:n] for x in layers])
    cue=model@np.array([.883,.62*a,.62*b])
    start=max(0,round((t-.083)*48000))
    segment=signal[start:start+len(cue)+7968]
    if len(segment)<len(cue):return
    scores=correlate(segment,cue,'valid')
    i=int(scores.argmax())
    when=(start+i)/48000.
    sample=segment[i:i+len(cue)]
    confidence=float(scores[i]/max(1.e-12,np.linalg.norm(cue)*np.linalg.norm(sample)))
    if confidence<.39 or abs(when-t)>.053:return
    gains=np.linalg.lstsq(model,sample[:n],rcond=None)[0]
    if gains[0]<.012:return
    error=float(np.linalg.norm([gains[1]/gains[0]-.62/.883*a,gains[2]/gains[0]-.62/.883*b]))
    return when-t,confidence,error


def verify_audio(name,rows,hz,count):
    mix=pcm(SAVED/'BouncedWavFiles'/(name+'.wav'))
    duration=count/hz
    trim=len(mix)/48000-duration
    peak=abs(mix).max()
    assert .018<peak<.999 and abs(trim-45/hz)<.13,(peak,trim)
    events,sky=contacts(name)
    assert len(events)>max(3,duration*.59) and len(sky)>duration*5
    hits=[]
    for frame in range(1,len(rows)):
        d=rows[frame]
        last=rows[frame-1]
        if int(last['hp'])<=int(d['hp']) or int(d['panel'])<0:continue
        # Ground collision updates between control ticks. The visible contact
        # occurs in the frame immediately before the HP read.
        clip='Anvil'
        t=(frame-1)/hz
        rate=.938+.041*(int(d['swings'])%3)
        when,level=cue_time(mix,pcm(SAVED/'AudioSource'/(clip+'.wav')),rate,t+trim)
        hits.append(dict(frame=frame-1,seconds=round(t,5),sound=round(when,5),
                         hp=int(d['hp']),gain=round(float(level),4)))
    # Confirm the sole contacts independently, despite lossy decoding and
    # changing voice pitches. Never add or reposition cues in post.
    sounds={}
    matches=[]
    signal=mix.mean(1)
    for event in events:
        if event[0]<trim or event[0]>duration+trim-.21:continue
        result=step_time(signal,sounds,event)
        if result is not None:matches.append(result)
    assert len(matches)>max(4,.92*len(events)),(len(matches),len(events))
    found,strength,blend=np.asarray(matches).T
    start=float(np.median([h['sound']-h['seconds'] for h in hits])) if hits else 45/hz+float(np.median(found))
    assert abs(start-trim)<.11,(start,trim)
    offset=1000*float(np.percentile(np.abs(np.asarray(found)-np.median(found)),95))
    variations=Counter()
    for t,body,rate,one,a,two,b in events:
        variations[one[:-1]]+=1
        if b>.05:variations[two[:-1]]+=1
    used=np.array([r for r in sky if r[0]>=start])
    return dict(peak=round(float(peak),5),preroll=round(start,6),impacts=hits,steps=len(events),
                verifiedSteps=len(found),stepJitter95ms=round(offset,3),surfaces=dict(variations),
                waveformP05=round(float(np.percentile(strength,5)),4),
                footingErrorP95=round(float(np.percentile(blend,95)),4),
                mixedSteps=sum(b>.05 for *_,b in events),
                regions=sorted({TITLES[int(x)] for x in used[:,1]}),
                skyMixGainStep=round(float(abs(np.diff(used[:,3])).max()),6))


def capture(tag,lane,actor,plan,rate):
    """Stream the offscreen BGRA viewport into the ordinary movie encoder."""
    assert all(re.fullmatch('[a-z0-9_]{1,32}',v) for v in [lane,plan,tag])
    assert re.fullmatch('(?:[a-z0-9_]{1,32}|p[0-9a-f]{32})',actor)
    sys.path.insert(0,str(ROOT/'Tools'))
    import plates
    if Path.cwd().resolve()!=ROOT.resolve():raise ValueError('Run from the game directory')
    dest=SAVED/'Plates'/tag
    for path in (SAVED/'Shots'/tag,SAVED/'BouncedWavFiles'/(tag+'.wav'),SAVED/(tag+'.log')):
        if path.exists():raise ValueError('Choose a new capture name for '+str(path))
    dest.mkdir(parents=True,exist_ok=False)
    os.environ.update(NIGHT_MIXDOWN='1',NIGHT_WIDTH='1920',NIGHT_HEIGHT='1080',NIGHT_CRF='16')
    options=SimpleNamespace(name=tag,out=dest/'raw.mp4',rate=rate,switches=[
        '-NightFly','-NightSkin='+actor,'-NightCache='+tag,'-NightLimit=5500','-NoLoadingScreen',
        '-NightListen=140','-NightBounce='+tag,'-NightTravel='+lane,'-NightTravelPlan='+plan,
        '-NightFell','-NightMalletTrace'])
    try:
        plates.stream(dest,None,options,['-NightExercise=survey'])
    finally:
        if (dest/'take.log').exists():shutil.copyfile(dest/'take.log',SAVED/(tag+'.log'))


def run(args):
    tag=args.name
    if args.capture:capture(tag,*args.capture,args.plan,args.rate)
    folder=SAVED/'Shots'/tag
    with (folder/'travel.csv').open() as f:rows=list(csv.DictReader(f))
    count=len(rows)-1
    hz=round(count/float(rows[-1]['seconds']))
    raw=SAVED/'Plates'/tag/'raw.mp4'
    if raw.is_file():
        streams=json.loads(subprocess.check_output(['ffprobe','-v','error','-show_streams','-of','json',str(raw)]))['streams']
        assert len(streams)==1 and int(streams[0]['nb_frames'])==count
        assert streams[0]['r_frame_rate']==f'{hz}/1' and streams[0]['codec_name']=='h264'
        assert (streams[0]['width'],streams[0]['height'])==(1920,1080)
    else:
        assert len(list(folder.glob('f??????.png')))==count
        assert all((folder/('f%06d.png'%i)).exists() for i in range(count))
    audio=verify_audio(tag,rows,hz,count)
    print(audio,flush=True)
    path=np.array([[float(r[k]) for k in ('x','y','z')] for r in rows])
    weights=np.array([[float(r[k.lower()]) for k in TITLES] for r in rows])
    assert abs(weights.sum(1)-1).max()<.00001
    pick=[int(weights[0].argmax()),int(weights[-1].argmax())]
    assert pick[0]!=pick[1],pick
    info=dict(frames=count,hz=hz,fromRegion=TITLES[pick[0]],toRegion=TITLES[pick[1]],
              walkM=round(float(np.linalg.norm(np.diff(path[:,:2],axis=0),axis=1).sum())*.01,2),
              peakStep=round(float(np.max(abs(np.diff(weights,axis=0)))),7),
              hidden=sum(int(r['hidden']) for r in rows),audio=audio)
    print({k:v for k,v in info.items() if k!='audio'},flush=True)
    dest=args.out or SAVED/'Reach/Film'/(tag+'.mp4')
    dest.parent.mkdir(parents=True,exist_ok=True)
    gain=min(4.65,.851/audio['peak'])
    length=count/hz
    mix=SAVED/'BouncedWavFiles'/(tag+'.wav')
    frames=['-i',str(raw)] if raw.is_file() else ['-framerate',str(hz),'-i',str(folder/'f%06d.png')]
    codec=['-c:v','copy'] if raw.is_file() else ['-c:v','libx264','-threads','5','-preset','fast',
                                               '-pix_fmt','yuv420p','-crf','16']
    cmd=['ffmpeg','-v','error','-y',*frames,
         '-ss',str(audio['preroll']),'-i',str(mix),'-af',
         f'volume={gain},afade=t=in:d=0.03,afade=t=out:st={length-.064}:d=0.064,apad',
         '-t',str(length),*codec,
         '-c:a','aac','-b:a','192k','-movflags','+faststart',str(dest)]
    if not args.verify_only:
        subprocess.run(cmd,check=True)
        summary=json.loads(subprocess.check_output(['ffprobe','-v','error','-show_streams','-of','json',str(dest)]))
        video,track=summary['streams']
        assert int(video['nb_frames'])==count and int(track['sample_rate'])==48000
        assert track['codec_type']=='audio' and abs(float(track['duration'])-length)<.05
        dest.with_suffix('.json').write_text(json.dumps(info,indent=2)+'\n')


if __name__=='__main__':
    cli=argparse.ArgumentParser()
    cli.add_argument('name')
    cli.add_argument('--verify-only',action='store_true')
    cli.add_argument('--capture',nargs=2,metavar=('LANE','SKIN'))
    cli.add_argument('--plan',default='framings')
    cli.add_argument('--rate',type=int,choices=[30,60],default=60)
    cli.add_argument('--out',type=Path)
    run(cli.parse_args())
