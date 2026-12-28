"""Film UE's offscreen stunt course. Retain the engine's frame numbers and stereo mix."""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import time
from types import SimpleNamespace

from roster import expected_cast, ROOT
sys.path.insert(0,str(ROOT/'Tools'))
import plates

OUT = ROOT / 'Proof' / 'Travel'
SAVED = ROOT / 'Saved'
HZ = 30
REVISION = 2  # Moving seat and assist grippers


def run(key, label, index, cache='', file_key=None):
    dest = SAVED / 'Plates' / label
    dest.mkdir(parents=True, exist_ok=True)
    movie = dest/'take.mp4'
    sound = SAVED / 'BouncedWavFiles' / (label+'.wav')
    trace = SAVED / 'Shots' / label / 'travel.csv'
    old = tuple(p.stat().st_mtime_ns if p.is_file() else -1 for p in (sound,trace))
    switches = ['-NightFly','-NightSandbox','-NightTrialRun','-NightSkin='+key,'-NightPaint='+str(index%6),
                '-NightBounce='+label,'-NightListen=20','-NightStride=1','-NightCache='+(cache or label)]
    cfg = SimpleNamespace(name=label, rate=HZ, switches=switches, out=movie)
    n = plates.stream(dest,0,cfg,['-NightExercise=survey'])
    assert all(p.stat().st_mtime_ns > t for p,t in zip((sound,trace),old))
    log = (dest/'take.log').read_text(errors='replace')
    done = re.search(r'Outing complete (\w+) frames (\d+) skid ([\d.]+) pulley ([\d.]+) peak ([\d.]+)',log)
    assert done and done[1]==key and int(done[2])==n
    assert float(done[3])>.55 and float(done[4])>.16 and float(done[5])>1190
    complete = re.search('Night mixer finished '+label+r' at ([\d.]+)s',log)
    assert complete
    with trace.open() as f:
        rows=[{k:float(v) for k,v in r.items()} for r in csv.DictReader(f)]
    assert len(rows)==n and all(r['frame']==i and abs(r['t']-i/HZ)<.0001 for i,r in enumerate(rows))
    assert all(0<=r['energy']<=100 for r in rows)
    phases={}
    for name in ['skid','pull','drive']:
        ids=[i for i,r in enumerate(rows) if r[name]>=0 and (name!='drive' or r[name])]
        assert ids==list(range(ids[0],ids[-1]+1))
        phases[name]=[ids[0],ids[-1]]
    assert 0<phases['skid'][1]<phases['pull'][0]<phases['pull'][1]<phases['drive'][0]<phases['drive'][1]<n-1
    assert max(r['z'] for r in rows)>235 and rows[-1]['z']<10
    os.makedirs(OUT,exist_ok=True)
    base=file_key or key
    target=OUT/(base+'.mp4')
    temp=dest/'deliver.mp4'
    duration=n/HZ
    audio_in=round((float(complete[1])-duration)*HZ-1)/HZ
    assert abs(audio_in-1.5)<.04, audio_in
    sound_fx=(f'atrim=start={audio_in:.5f},asetpts=PTS-STARTPTS,volume=18dB,'
              f'afade=t=in:d=0.055,afade=t=out:st={duration-.20:.5f}:d=0.17')
    subprocess.run(['ffmpeg','-nostdin','-y','-v','error','-i',movie,'-i',sound,
                    '-map','0:v:0','-map','1:a:0','-c:v','copy','-af',sound_fx,
                    '-c:a','aac','-b:a','192k','-t',f'{duration:.6f}','-movflags','faststart',temp],check=True)
    data=json.loads(subprocess.check_output(['ffprobe','-v','error','-show_streams','-of','json',temp]))
    v,a=data['streams']
    assert int(v['nb_frames'])==n and a['codec_name']=='aac' and int(a['channels'])==2
    assert abs(float(v['duration'])-float(a['duration']))<.05
    subprocess.run(['ffmpeg','-nostdin','-y','-v','error','-ss','1.10','-i',temp,'-frames:v','1',
                    '-vf','scale=640:-2','-q:v','2',dest/'cover.jpg'],check=True)
    stats=dict(actor=base,revision=REVISION,width=int(v['width']),frames=n,fps=HZ,events=phases,media_sha256=hashlib.sha256(temp.read_bytes()).hexdigest(),
               speed=[round((r['motor'] if r['drive'] else r['speed'])/100,2) for r in rows],
               energy=[int(r['energy']) for r in rows],steer=[round(r['steer'],2) for r in rows])
    temp.replace(target)
    (dest/'cover.jpg').replace(OUT/(base+'.jpg'))
    (OUT/(base+'.json')).write_text(json.dumps(stats,separators=(',',':'))+'\n')
    print(base,phases,'verified',flush=True)


def main():
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('tag')
    cli.add_argument('cast',nargs='*')
    cli.add_argument('--width',type=int,default=1152)
    cli.add_argument('--resume',action='store_true')
    args=cli.parse_args()
    assert re.fullmatch('[a-z0-9]{1,9}',args.tag)
    assert args.width%32==0
    roster=sorted(expected_cast())
    os.chdir(ROOT)
    os.environ.update(NIGHT_WIDTH=str(args.width),NIGHT_HEIGHT=str(args.width*9//16),NIGHT_MIXDOWN='1')
    for actor in args.cast or roster:
        i=roster.index(actor)
        if args.resume and all((OUT/(actor+ext)).is_file() for ext in ('.json','.mp4','.jpg')):
            stats=json.loads((OUT/(actor+'.json')).read_text())
            if (stats.get('revision')==REVISION and stats.get('width')==args.width and stats['actor']==actor
                    and stats['media_sha256']==hashlib.sha256((OUT/(actor+'.mp4')).read_bytes()).hexdigest()):
                continue
        label=f'{args.tag}{i:02}'
        for attempt in range(3):
            try:
                run(actor,label,i)
                break
            except RuntimeError:
                dest=SAVED/'Plates'/label
                log=dest/'take.log'
                info=log.read_text(errors='replace') if log.is_file() else ''
                # A simultaneous editor build can defer the SDK check.
                # Only retry startup failures. Preserve actual gameplay errors.
                if (attempt==2 or 'LogInit: Display: Starting Game.' in info
                    or 'conflicting instance' not in info):
                    raise
                log.rename(dest/f'waiting-{attempt}.log')
                time.sleep(10)


if __name__=='__main__':
    main()
