"""Record eight unobstructed, real-time paths to stocked upper rooms in UE."""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import time

from roster import ROOT


SAVED=ROOT/'Saved'
OUT=ROOT/'Proof/Lookouts'
HEROES=['kiko','sol','sumi','dash','guest_shellseek','guest_viper','kite','guest_fox']
FPS=30
REV=1


def digest(src):
    return hashlib.sha256(src.read_bytes()).hexdigest()


def read(k):
    return json.loads((ROOT/'Proof/Validation/Island/Terraces.json').read_text())['lots'][f'{k}.0']['route']


def shoot(k,series,width,repack=False):
    tag=f'{series}{k}'
    actor=HEROES[k-40]
    plan=read(k)
    walk=plan['walk']
    prefix=f'raids02_{k}_0'
    source=SAVED/f'Approaches/{prefix}.csv'
    row=next(csv.reader(source.open()))
    assert int(row[0])==walk and tuple(map(float,row[1:4]))==tuple(plan['origin'])
    env=dict(os.environ,NIGHT_WIDTH=str(width),NIGHT_HEIGHT=str(width*9//16),NIGHT_MIXDOWN='1')
    cmd=['bash','Tools/ue.sh','exercise','-NightSandbox','-NightExercise=survey',f'-NightVisit={walk}',
         '-NightFly','-NightSampleEvery=1',f'-NightHz={FPS}',f'-NightBounce={tag}','-NightListen=50',
         f'-NightOut={tag}',f'-NightSkin={actor}',f'-NightCache={tag}','-NoVSync',f'-NightRunUp={prefix}']
    log=SAVED/f'{tag}.log'
    folder=SAVED/f'Shots/{tag}'
    track=SAVED/f'BouncedWavFiles/{tag}.wav'
    print('Recording',actor,'at',k,'approach',walk,flush=True)
    start=time.time_ns()
    if repack:
        # Re-encode an intact take without touching the original frames.
        lines=log.read_text(errors='replace')
        assert 'PreExit Game.' in lines and 'Night visit passed.' in lines
        assert f'Dressed {actor} with ' in lines
        start=0
    for attempt in range(0 if repack else 5):
        with log.open('wb') as f:
            completed=subprocess.run(cmd,cwd=ROOT,env=env,stdout=f,stderr=subprocess.STDOUT)
        lines=log.read_text(errors='replace')
        if completed.returncode==0 or 'conflicting instance' not in lines:break
        log.rename(log.with_suffix(f'.wait{attempt}.log'))
        time.sleep(15.)
    assert (repack or completed.returncode==0) and 'Night check failed' not in lines,tag
    result=re.search(r'Night visit passed. (\d+) frames, ([\d.]+) cm climb, ([\d.]+)s to chest',lines)
    end=re.search(r'Night mixer finished '+tag+r' at ([\d.]+)s',lines)
    assert result and end and f'Night visit walk {walk} to room ' in lines,tag
    n=int(result[1])
    assert 120<n<900 and float(result[2])>295
    with (folder/'walk.csv').open() as f:
        rows=list(csv.DictReader(f))
    assert len(rows)==n+1 and rows[-1]['open']=='1'
    assert all(int(v['frame'])==i and abs(i/FPS-float(v['seconds']))<.001 and v['hidden']=='0' for i,v in enumerate(rows))
    assert track.stat().st_mtime_ns>start and all((folder/f'f{i:06d}.png').stat().st_mtime_ns>start for i in range(n))
    opened=next(i for i,v in enumerate(rows) if v['open']=='1')
    # The rehearsal pauses after entering interaction range so the
    # lid animation can be seen. The success line logs arrival time.
    unlocked=re.search(r'Night visit opened room \d+ at ([\d.]+) s',lines)
    assert unlocked and abs(opened/FPS-float(unlocked[1]))<.002
    assert .455<opened/FPS-float(result[3])<.46+1/FPS+.006
    lead=(round(float(end[1])*FPS)-n-1)/FPS
    assert abs(lead-1.5)<.05,lead
    t=n/FPS
    aux=f'atrim=start={lead:.6f},asetpts=PTS-STARTPTS,volume=18dB,afade=t=in:d=0.055,afade=t=out:st={t-.18:.5f}:d=0.17'
    temp=folder/'route.mp4'
    subprocess.run(['ffmpeg','-nostdin','-y','-v','error','-threads','3','-framerate',str(FPS),'-i',folder/'f%06d.png',
                    '-i',track,'-map','0:v:0','-map','1:a:0','-af',aux,'-t',f'{t:.6f}','-c:v','libx264',
                    '-threads','4','-pix_fmt','yuv420p','-crf','16','-preset','fast','-c:a','aac','-b:a','192k',
                    '-movflags','faststart',temp],check=True)
    info=json.loads(subprocess.check_output(['ffprobe','-v','error','-show_streams','-of','json',temp]))
    v,a=info['streams']
    assert int(v['nb_frames'])==n and int(v['width'])==width and int(a['channels'])==2
    assert abs(float(v['duration'])-float(a['duration']))<.045
    temp.replace(OUT/f'{k}.mp4')
    data=dict(revision=REV,kind=k,actor=actor,width=width,walk=walk,fps=FPS,frames=n,opened=opened,
              climb_cm=float(result[2]),sha256=digest(OUT/f'{k}.mp4'),
              path=[[round(.01*float(r[d]),2)for d in 'xyz']for r in rows[:n]])
    (OUT/f'{k}.json').write_text(json.dumps(data,separators=(',',':'))+'\n')
    print('Verified',tag,actor,n,'frames, opens on',opened,flush=True)


def main():
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('series')
    cli.add_argument('places',nargs='*',type=int)
    cli.add_argument('--width',type=int,default=1280)
    cli.add_argument('--resume',action='store_true')
    cli.add_argument('--repack',action='store_true')
    args=cli.parse_args()
    assert re.fullmatch('[a-z0-9]{1,10}',args.series) and args.width%32==0
    OUT.mkdir(parents=True,exist_ok=True)
    for k in args.places or range(40,48):
        assert 40<=k<=47
        meta,movie=OUT/f'{k}.json',OUT/f'{k}.mp4'
        if args.resume and meta.is_file() and movie.is_file():
            d=json.loads(meta.read_text())
            if d['sha256']==digest(movie) and d['revision']==REV and d['width']==args.width and d['actor']==HEROES[k-40]:continue
        shoot(k,args.series,args.width,args.repack)


if __name__=='__main__':main()
