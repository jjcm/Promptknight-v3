"""Record a continuous Unreal playtest with real sound and event markers on Mac."""
from pathlib import Path
import argparse,os,json,wave,re,subprocess,math
import plates

def verify(args,folder):
    log=(folder/'take.log').read_text(errors='replace')
    raw=folder/'raw.mp4'
    audio=Path('Saved/BouncedWavFiles')/(args.name+'.wav')
    cut=folder/'match.mp4'
    count=int(re.search(r'Night film complete (\d+) frames',log)[1])
    runtime=count/args.rate
    result=re.search(r'Trial settled (\w+) rank (\d+) score (\d+) saved (\d+) blended (\d+) in progress 0',log)
    assert result and result[1]==args.skin, 'Missing match receipt'
    # Verify the simulation settings again when remuxing existing footage.
    for key,desired in (('Seed',args.seed),('Tempo',args.tempo),('Hz',args.rate)):
        assert float(re.search(r'-Night'+key+r'=([0-9.-]+)',log)[1])==desired,key
    assert (int(result[2])==1)==(result[4]=='1')
    assert (int(result[2])!=1)==(result[5]=='1')
    if args.cache:
        assert '-NightCache='+args.cache in log and 'Dressed '+args.skin+' with ' in log
    assert args.explore==('-NightExplore' in log)
    events=[{'at':float(t),'event':label} for t,label in re.findall(r'Night marker ([0-9.]+) (\w+)',log)]
    with wave.open(os.fspath(audio),'rb') as track:
        sound=track.getnframes()/track.getframerate()
        assert track.getnchannels()==2
        assert abs(sound-runtime)<.079,(sound,runtime)
    print(f'Unreal video {runtime:.4f} s, audio {sound:.4f} s. Rank {result[2]}, score {result[3]}')
    proof=dict(skin=args.skin,explore=args.explore,seed=args.seed,tempo=args.tempo,rate=args.rate,frames=count,seconds=runtime,
               mix=sound,gain_db=args.gain,place=int(result[2]),score=int(result[3]),kept=result[4]=='1',blended=result[5]=='1',events=events)
    subprocess.run(['ffmpeg','-hide_banner','-loglevel','error','-y','-i',str(raw),'-i',str(audio),
        '-map','0:v','-map','1:a','-af',f'volume={args.gain:.1f}dB,afade=t=in:d=0.18,afade=t=out:st={runtime-.51:.4f}:d=0.46',
        '-c:v','copy','-c:a','aac','-b:a','256k','-movflags','+faststart',str(cut)],check=True)
    streams=json.loads(subprocess.check_output(['ffprobe','-v','error','-show_streams','-of','json',str(cut)]))['streams']
    assert len(streams)==2 and int(streams[0]['nb_frames'])==count and streams[1]['codec_name']=='aac'
    (folder/'receipt.json').write_text(json.dumps(proof,indent=2)+'\n')
    print(cut)

def main():
    ap=argparse.ArgumentParser()
    ap.add_argument('name')
    ap.add_argument('--skin',default='sumi')
    ap.add_argument('--seed',type=int,default=36)
    ap.add_argument('--tempo',type=float,default=1.)
    ap.add_argument('--rate',type=int,default=60,choices=(30,60))
    ap.add_argument('--width',type=int,default=1920)
    ap.add_argument('--gain',type=float,default=0.)
    ap.add_argument('--cache',help='Isolated trial under Saved/QA. Requires a prompted skin id.')
    ap.add_argument('--verify',action='store_true')
    ap.add_argument('--explore',action='store_true',help='Explore camps during quiet stretches of the test round')
    args=ap.parse_args()
    assert re.fullmatch('[a-z0-9]{1,30}',args.name) and re.fullmatch('[a-z0-9_]+',args.skin)
    assert args.width%32==0 and 640<=args.width<=3840 and 1<=args.tempo<=12
    dest=Path('Saved/Plates')/args.name
    share=[]
    if args.cache:
        assert re.fullmatch('[a-z0-9_]{1,24}',args.cache)
        assert re.fullmatch('p[0-9a-f]{32}',args.skin)
        folder=Path('Saved/QA')/args.cache
        study=json.loads((folder/'study.json').read_bytes())
        package=folder/'Skins'/(args.skin+'.pns')
        import hashlib
        assert hashlib.sha256(package.read_bytes()).hexdigest()==study['bundle']
        assert re.fullmatch('[a-zA-Z0-9 ]{1,32}',study['title'])
        share=['-NightShare='+args.skin,'-NightCache='+args.cache,
               '-NightShareTitle='+study['title'].replace(' ','_')]
    if not args.verify:
        dest.mkdir(exist_ok=False,parents=True)
        assert not (Path('Saved/BouncedWavFiles')/(args.name+'.wav')).exists()
        os.environ.update(NIGHT_MIXDOWN='1',NIGHT_WIDTH=str(args.width),NIGHT_HEIGHT=str(args.width*9//16))
        args.out=dest/'raw.mp4'
        # The storm clock speeds up independently of loading, gliding,
        # strike timers and the result screen. The bounce ends on the
        # last recorded frame. Keep enough headroom at real-time speed.
        limit=130+math.ceil(935/args.tempo)
        args.switches=['-NightExercise=skipper','-NightLimit='+str(limit),'-NightListen='+str(limit+15),'-NightBounce='+args.name,
            '-NightSeed='+str(args.seed),'-NightTempo='+str(args.tempo),'-NightSkin='+args.skin]
        if args.explore:args.switches.append('-NightExplore')
        args.switches.extend(share)
        plates.stream(dest,None,args,['-NightRoundFilm'])
    verify(args,dest)

if __name__=='__main__':main()
