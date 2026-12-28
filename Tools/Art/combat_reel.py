"""Record and trim real, fixed-step Unreal takes with their own sound.

This only drives -NightSandbox in a Development editor session. Each call
needs a fresh tag to keep the original movie and validation log intact.
"""
import argparse,json,math,os,re,subprocess,sys,wave
from pathlib import Path
from types import SimpleNamespace
import numpy as np

ROOT=Path(__file__).resolve().parents[2]
SAVED=ROOT/'Saved'
OUT=ROOT/'Proof'/'Combat'
sys.path.insert(0,str(ROOT/'Tools'))
import plates
import check_fracture

def record(tag,mode,skin,rival,width,rate):
    dest=SAVED/'Plates'/tag
    for path in (SAVED/'BouncedWavFiles'/(tag+'.wav'),SAVED/'QA'/tag,dest):
        if path.exists():raise FileExistsError(path)
    dest.mkdir(parents=True)
    os.environ.update(NIGHT_WIDTH=str(width),NIGHT_HEIGHT=str(width*9//16),NIGHT_MIXDOWN='1',NIGHT_CRF='15')
    args=SimpleNamespace(name=tag,out=dest/'raw.mp4',rate=rate,switches=[
        '-NightExercise=sights','-NightFinishes' if mode=='finishes' else '-NightCombatVisit',
        '-NightFly','-ShowHud','-NightCache='+tag,'-NightRival='+rival,
        '-NightSkin='+skin,'-NightSeed=1324','-NightLimit=170','-NightListen=160','-NightBounce='+tag])
    if mode=='shatter':args.switches.append('-NightShatter')
    return plates.stream(dest,None,args,['-NightRoundFilm'])

def probe(path):
    return json.loads(subprocess.check_output(['ffprobe','-loglevel','error','-show_streams','-of','json',str(path)]))['streams']

def publish(tag,mode):
    base=SAVED/'Plates'/tag
    log=(base/'take.log').read_text(errors='replace')
    assert all(k in log for k in ('-NightSandbox','-NightRoundFilm','-DeterministicAudio'))
    assert all(k not in log for k in ('Error:','ensure condition failed','Failed to compile Material','Combat check failed'))
    rank=mode=='finishes'
    assert ('-NightFinishes' in log)==rank
    count=int(re.search(r'Night film complete (\d+) frames',log)[1])
    hz=int(re.search(r'-NightHz=(\d+)',log)[1])
    points={label:float(clock) for clock,label in re.findall(r'Night marker ([\d.]+) (\w+)',log)}
    fracture=mode=='shatter'
    assert ('-NightShatter' in log)==fracture
    if fracture:
        metrics=check_fracture.logged(log)
        names=check_fracture.NAMES
        cuts=[f'Fracture_{name}_{t:02d}' for name in names for t in (4,23,30,33,35,37,39,42,47,60)]
        assert all(mark in points for mark in cuts)
        start=round((points[cuts[0]]-.083)*hz)
        end=round((points[cuts[-1]]+.16)*hz)
        result='Shatter'
    elif rank:
        cuts=['Finish_2_'+str(i)+'_34' for i in range(5)]+['Finish_'+str(k)+'_4_34' for k in (0,1,3,4)]
        assert all(mark in points for mark in cuts)
        start=round((points[cuts[0]]-.55)*hz)
        end=round((points[cuts[-1]]+.53)*hz)
        result='Finishes'
    else:
        assert 'Combat check passed' in log and 'Combat live fire, 1 shots' in log
        cuts=['Duel','Ward','Crack','Wound','Return','Shatter','Direct','Burst','Scatter','Stardust','Spoils','Collect','Gold','Farewell']
        assert all(mark in points for mark in cuts)
        start=round((points['Duel']-.18)*hz)
        end=round((points['Farewell']+.52)*hz)
        result='Duel'
    assert 0<start<end<=count
    wav=SAVED/'BouncedWavFiles'/(tag+'.wav')
    with wave.open(str(wav),'rb') as w:
        rate=w.getframerate()
        assert w.getnchannels()==2 and w.getsampwidth()==2
        assert abs(w.getnframes()/rate-count/hz)<.09,(w.getnframes(),count)
        w.setpos(round(start*rate/hz))
        levels=np.frombuffer(w.readframes(round((end-start)*rate/hz)),dtype='<i2').astype(np.float32)/32768.
        peak=float(np.abs(levels).max())
        assert peak>.0001
        gain=round(min(15.,-2.6-20*math.log10(peak)),2)
    length=(end-start)/hz
    movie=base/(result+'.mp4')
    subprocess.run(['ffmpeg','-v','error','-y','-ss',str(start/hz),'-i',str(base/'raw.mp4'),
                    '-ss',str(start/hz),'-i',str(wav),'-map','0:v:0','-map','1:a:0','-t',str(length),
                    '-af',f'volume={gain}dB,afade=t=in:d=.12,afade=t=out:st={length-.17}:d=.16'.replace('d=.','d=0.'),
                    '-c:v','libx264','-threads','5','-pix_fmt','yuv420p','-preset','medium','-crf','16',
                    '-c:a','aac','-b:a','224k','-movflags','+faststart','-metadata','title=PromptKnight • '+result,str(movie)],check=True)
    picture,audio=probe(movie)
    assert (picture['codec_name'],audio['codec_name'])==('h264','aac')
    assert int(picture['nb_frames'])==end-start
    assert abs(float(picture['duration'])-float(audio['duration']))<.05
    report=dict(engine='Unreal Engine',rate=hz,resolution=[picture['width'],picture['height']],
                frames=end-start,duration=round(length,3),audioGainDb=gain,source=tag,
                markers={k:round(points[k]-start/hz,3) for k in cuts})
    if fracture:
        report['check']=re.search(r'Fracture check passed.*',log)[0]
        report['triangles']={key:m['triangles'] for key,m in metrics.items()}
        report['plates']={key:m['plates'] for key,m in metrics.items()}
        check_fracture.movie_test(movie,report)
    elif not rank:
        report['check']=re.search(r'Combat check passed.*',log)[0]
        report['hit']=re.search(r'Combat live fire.*',log)[0]
    print(report,flush=True)
    OUT.mkdir(exist_ok=True,parents=True)
    dst=OUT/movie.name
    movie.replace(dst)
    dst.with_suffix('.json').write_text(json.dumps(report,indent=2)+'\n')

if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('tag')
    cli.add_argument('take',choices=['finishes','duel','shatter'])
    cli.add_argument('--skin',default='sol')
    cli.add_argument('--rival',default='sumi')
    cli.add_argument('--width',type=int,default=1920)
    cli.add_argument('--rate',type=int,choices=(30,60),default=60)
    cli.add_argument('--publish',action='store_true')
    args=cli.parse_args()
    if not re.fullmatch('[a-z][a-z0-9]{1,26}',args.tag):cli.error('Use a fresh lowercase tag')
    if args.publish:publish(args.tag,args.take)
    else:record(args.tag,args.take,args.skin,args.rival,args.width,args.rate)
