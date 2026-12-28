"""Record the playable Wall run, with the sound mix from the same Unreal session.
Run from the project root on Mac. Both the locker and capture area are private
to the new tag. Reuse that recording with --publish to verify and make a cut.
"""
import argparse,json,math,os,re,subprocess,sys,wave
import numpy as np
from pathlib import Path
from types import SimpleNamespace

ROOT=Path(__file__).resolve().parents[2]
SAVED=ROOT/'Saved'
sys.path.insert(0,str(ROOT/'Tools'))
import plates

def record(tag,skin,seed,width,rate):
    dest=SAVED/'Plates'/tag
    for path in (SAVED/'BouncedWavFiles'/(tag+'.wav'),SAVED/'QA'/tag,dest):
        if path.exists():raise FileExistsError(path)
    dest.mkdir(parents=True)
    os.environ.update(NIGHT_WIDTH=str(width),NIGHT_HEIGHT=str(width*9//16),NIGHT_MIXDOWN='1',NIGHT_CRF='16')
    args=SimpleNamespace(name=tag,out=dest/'raw.mp4',rate=rate,switches=[
        '-NightExercise=practice','-NightWallRun','-NightImpactTrace','-NightFly','-NightCache='+tag,
        '-NightSkin='+skin,'-NightSeed='+str(seed),'-NightLimit=180','-NightListen=160',
        '-NightBounce='+tag])
    plates.stream(dest,None,args,['-NightRoundFilm'])

def analyse(tag):
    dest=SAVED/'Plates'/tag
    log=(dest/'take.log').read_text(errors='replace')
    assert 'Night practice failed' not in log and 'Night mixer finished' in log
    assert '-NightSandbox' in log and '-NightWallRun' in log and '-NightRoundFilm' in log
    count=int(re.search(r'Night film complete (\d+) frames',log)[1])
    rate=int(re.search(r'-NightHz=(\d+)',log)[1])
    actor=re.search(r'-NightSkin=(\w+)',log)[1]
    seed=int(re.search(r'-NightSeed=(\d+)',log)[1])
    stages=[(int(n),label,float(at)) for at,n,label in re.findall(r'Night marker ([\d.]+) Wall(\d+)(\w+)',log)]
    assert [p[:2] for p in stages]==[(i,k) for i in range(4) for k in ('Map','Board','Seated','Approach','Strike','Result')]
    start=round(stages[0][-1]*rate)
    end=min(count-2,round((stages[-1][-1]+.88)*rate))
    assert start<end
    wav=SAVED/'BouncedWavFiles'/(tag+'.wav')
    with wave.open(str(wav),'rb') as wr:
        seconds=wr.getnframes()/wr.getframerate()
        assert wr.getnchannels()==2 and wr.getsampwidth()==2
        assert abs(seconds-count/rate)<.08,(seconds,count/rate)
        # A single loudness change for this listening copy. Keep all of the
        # engine's dynamics, with headroom for AAC intersample peaks.
        wr.setpos(round(start*wr.getframerate()/rate))
        pcm=wr.readframes(round((end-start)*wr.getframerate()/rate))
        peak=float(np.abs(np.frombuffer(pcm,dtype='<i2').astype(np.int32)).max())/32768.
        assert peak>.0001
        gain=round(min(14.,-3.-20*math.log10(peak)),2)
    cues=[dict(run=n+1,event=label,time=round(tm-start/rate,3)) for n,label,tm in stages]
    runs=[]
    impacts=re.findall(r'Impact contact (\d+) .*?speed ([\d.]+) shared ([\d.]+) damage (\d+) on (\d+)',log)
    for lap,panel,dist,hp,aboard in re.findall(r'Night wall run (\d+) broke panel (\d+), ([\d.]+) m from mark, (\d+) hull (\d+) aboard',log):
        hit=next(r for r in impacts if r[0]==panel)
        assert int(hit[3])>=int(hit[4])>0 and int(aboard)==4
        runs.append(dict(run=int(lap)+1,panel=int(panel),speedKmh=round(float(hit[1])*.036,2),
            damage=int(hit[3]),wallHP=int(hit[4]),hullAfter=int(hp),aboard=int(aboard)))
    assert len({r['panel'] for r in runs})==len(runs)==4
    return dict(driver=actor,seed=seed,rate=rate,sourceFrames=count,mixSeconds=round(seconds,3),listeningGainDb=gain,
                start=start,end=end,duration=round((end-start)/rate,3),runs=runs,markers=cues,
                method='One continuous offscreen Unreal practice session at a fixed time step. Scripted controls in an isolated locker. The three passengers use the game rigs in their seats. Only the driver is a contestant. Audio comes from the same Unreal mixer run.')

def publish(tag):
    data=analyse(tag)
    start=data['start']
    end=data['end']
    hz=data['rate']
    dest=SAVED/'Plates'/tag
    raw=dest/'raw.mp4'
    wav=SAVED/'BouncedWavFiles'/(tag+'.wav')
    out=dest/'WallRun.mp4'
    fade=data['duration']-.3
    subprocess.run(['ffmpeg','-loglevel','error','-y','-ss',str(start/hz),'-i',str(raw),'-ss',str(start/hz),'-i',str(wav),
        '-map','0:v:0','-map','1:a:0','-t',str((end-start)/hz),'-af',f"volume={data['listeningGainDb']}dB,afade=t=in:d=0.13,afade=t=out:st={fade:.4f}:d=0.29",
        '-c:v','libx264','-crf','16','-threads','8','-preset','fast','-g',str(hz),'-pix_fmt','yuv420p',
        '-c:a','aac','-b:a','256k','-movflags','+faststart',str(out)],check=True)
    streams=json.loads(subprocess.check_output(['ffprobe','-loglevel','error','-show_streams','-of','json',str(out)]))['streams']
    assert [s['codec_name'] for s in streams]==['h264','aac']
    assert int(streams[0]['nb_frames'])==end-start
    assert abs(float(streams[0]['duration'])-float(streams[1]['duration']))<.06
    proof=ROOT/'Proof'
    data['pixels']=[streams[0]['width'],streams[0]['height']]
    (proof/'Validation/Island/WallRun323.json').write_text(json.dumps(data,indent=2)+'\n')
    out.replace(proof/'Motors/WallRun.mp4')
    print(data['duration'],data['pixels'],data['runs'])

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('tag')
    ap.add_argument('--driver',default='kiko')
    ap.add_argument('--seed',type=int,default=1323)
    ap.add_argument('--hz',type=int,default=60,choices=[30,60])
    ap.add_argument('--width',type=int,default=1920)
    ap.add_argument('--publish',action='store_true')
    a=ap.parse_args()
    if not re.fullmatch('[a-z][a-z0-9]{1,26}',a.tag):ap.error('Use a short lowercase capture name')
    if not re.fullmatch('[a-z][a-z0-9_]{1,38}',a.driver):ap.error('Use a bundled driver')
    if a.width%32 or not 960<=a.width<=3840:ap.error('Choose a multiple of 32 between 960 and 3840')
    os.chdir(ROOT)
    if a.publish:publish(a.tag)
    else:record(a.tag,a.driver,a.seed,a.width,a.hz)
