"""Capture a shot list in the actual Unreal Motion Lab at a fixed sample rate."""
from pathlib import Path
import argparse,json,sys,re,subprocess,math,os,time

def series(plan,dest,rate,trim):
    frames=[];count=0
    for i,cut in enumerate(plan):
        key,clip=cut['actor'],cut['clip']
        paired=(Path('Content/Wardrobe')/(key+'_meshy.pns')).is_file()
        mode=cut.get('view','pair' if paired else 'single')
        if 'pair' in mode and not paired:raise ValueError('No second model for '+key)
        n=int(cut.get('count',1))
        select=cut.get('at',0.)
        speed=cut.get('speed',1.)
        angle=cut.get('angle',38.)
        arc=cut.get('arc',0.)
        pitch=cut.get('pitch',6.)
        zoom=cut.get('zoom',1.)
        gun=cut.get('gun',1)
        frames_left=int(cut.get('warmup',36 if not i else 7))
        if trim:frames_left=12 if not i else 3
        # A first change to the diagnostic material can take several
        # draws while Metal builds its pipeline for this skeleton.
        if 'zones' in mode and not any('zones' in prev.get('view','') for prev in plan[:i]):
            frames_left=max(frames_left,31)
        for j in range(-frames_left,n):
            f=max(j,0)/max(n-1,1)
            sweep=f*f*(3.-2.*f)
            time=select+speed*max(0,j)/rate
            if trim and j>=0 and j not in (0,(n-1)//2,n-1):continue
            assert all(re.fullmatch('[a-z0-9_]+',k) for k in [key,clip,mode])
            def move(name,initial):
                return initial+(cut.get('to_'+name,initial)-initial)*sweep
            focus=move('zoom',zoom)
            tilt=move('pitch',pitch)
            header=f'{key} {clip} {mode} {time:.7f} {angle+arc*sweep:.4f} {tilt:.4f} {focus:.4f} {gun}'
            line=header+' '+str(count if j>=0 else -1)
            if any(p in cut for p in ('x','y','to_x','to_y')):
                line+=f" {move('x',cut.get('x',0)):.3f} {move('y',cut.get('y',0)):.3f}"
            frames.append(line)
            if j>=0:count+=1
    (dest/'cues.txt').write_text('\n'.join(frames)+'\n')
    return count

def shaders(dest):
    for line in (dest/'take.log').read_text(errors='replace').splitlines():
        if any(x in line for x in ('Failed to compile Material /Game/', 'Wardrobe rejected ', 'LogTemp: Error:', 'No motion in ')):
            raise RuntimeError(line)
def main():
    ap=argparse.ArgumentParser()
    ap.add_argument('name')
    ap.add_argument('--plan',type=Path,required=True)
    ap.add_argument('--cache',type=str)
    ap.add_argument('--cuts',type=int,help='force an independent access point every N frames when streaming')
    ap.add_argument('--eye',type=float)
    ap.add_argument('--trim',action='store_true',help="capture the first, middle and last frame for review")
    ap.add_argument('--rate',type=int,default=60)
    ap.add_argument('--out',type=Path,help='optional MP4 output')
    ap.add_argument('--pipe',action='store_true',help='feed the Unreal back buffer directly to FFmpeg on macOS')
    args=ap.parse_args()
    assert re.fullmatch('[a-z0-9_]+',args.name) and 24<=args.rate<=120
    dest=Path('Saved/Plates')/args.name
    dest.mkdir(parents=True,exist_ok=True)
    plan=json.loads(args.plan.read_text())
    count=series(plan,dest,args.rate,args.trim)
    print(f'{args.name}   {count} frames   {len(plan)} camera setups',flush=True)
    switches=[]
    if args.cache:
        assert re.fullmatch('[a-z0-9_]+',args.cache)
        switches+=['-NightCache='+args.cache]
    if args.eye is not None:switches+=['-NightEye='+str(args.eye)]
    args.switches=switches
    if args.pipe:
        if not args.out:ap.error('--pipe needs --out')
        return stream(dest,count,args)
    start=(dest/'cues.txt').stat().st_mtime_ns
    with (dest/'take.log').open('w') as output:
        p=subprocess.run(['bash','Tools/ue.sh','exercise','-NightExercise=cinema','-NightSandbox',*args.switches,
            '-NightFilm','-NightOut='+args.name,'-NightHz='+str(args.rate),'-NoVSync'],stdout=output,stderr=subprocess.STDOUT)
    shaders(dest)
    if p.returncode:
        print((dest/'take.log').read_text(errors='replace')[-910:])
        raise SystemExit(p.returncode)
    for i in range(count):
        path=dest/f'{i:06d}.png'
        if not path.exists() or path.stat().st_mtime_ns<start or path.stat().st_size<4000:
            raise RuntimeError(f'Capture failed or stale frame {path}')
    if args.out:
        args.out.parent.mkdir(parents=True,exist_ok=True)
        subprocess.run(['ffmpeg','-hide_banner','-loglevel','error','-y','-framerate',str(args.rate),'-i',str(dest/'%06d.png'),
                        '-frames:v',str(count),'-an','-c:v','libx264','-threads','5','-crf',os.getenv('NIGHT_CRF','15'),'-preset','fast',
                        '-pix_fmt','yuv420p','-movflags','+faststart',str(args.out)],check=True)
        observed=subprocess.check_output(['ffprobe','-v','error','-show_entries','stream=nb_frames','-of','csv=p=0',str(args.out)])
        assert int(observed.strip())==count
    print(args.out or dest,'verified',count,'frames',flush=True)
def stream(dest,count,args,round_args=None):
    width=int(os.environ.get('NIGHT_WIDTH','1600'))
    height=int(os.environ.get('NIGHT_HEIGHT','900'))
    args.out.parent.mkdir(parents=True,exist_ok=True)
    temp=args.out.with_name(args.out.stem+'.part.mp4')
    start=time.time()
    pipe=dest/'pixels.fifo'
    os.mkfifo(pipe,mode=0o600)
    try:
        reader=os.open(pipe,os.O_RDONLY | os.O_NONBLOCK)
        hold=os.open(pipe,os.O_WRONLY)
        os.set_blocking(reader,True)
        with os.fdopen(reader,'rb',buffering=0) as src,(dest/'export.log').open('w') as errors:
            proc=subprocess.Popen(['ffmpeg','-hide_banner','-loglevel','warning','-y',
                '-f','rawvideo','-pixel_format','bgra','-video_size',f'{width}x{height}',
                '-framerate',str(args.rate),'-i','pipe:0',*(['-frames:v',str(count)] if count else []),'-an',
                '-c:v','libx264','-threads','6','-crf',os.getenv('NIGHT_CRF','15'),'-preset','fast','-g',str(args.rate//2),
                *(['-force_key_frames',f'expr:gte(n,n_forced*{int(args.cuts)})'] if getattr(args,'cuts',0) else []),
                '-pix_fmt','yuv420p','-movflags','+faststart',str(temp)],stdin=src,stderr=errors)
            src.close()
            try:
                with (dest/'take.log').open('w') as log:
                    p=subprocess.run(['bash','Tools/ue.sh','exercise',*(round_args or ['-NightExercise=cinema','-NightFilm']),
                        '-NightSandbox',*args.switches,'-NightPipe','-NightOut='+args.name,'-NightHz='+str(args.rate),'-NoVSync'],
                        stdout=log,stderr=subprocess.STDOUT)
            finally:
                os.close(hold)
                try:proc.wait(timeout=55)
                except subprocess.TimeoutExpired:proc.kill();proc.wait()
        shaders(dest)
        text=(dest/'take.log').read_text(errors='replace')
        if round_args:
            done=re.search(r'Night film complete (\d+) frames',text)
            if done:count=int(done[1])
        if proc.returncode or p.returncode or ('Night film complete '+str(count)+' frames') not in text:
            print(text[-974:])
            print((dest/'export.log').read_text(errors='replace')[-758:])
            raise RuntimeError(f'Capture or encoder stopped. Unreal {p.returncode}. FFmpeg {proc.returncode}')
        stats=json.loads(subprocess.check_output(['ffprobe','-v','error','-show_streams','-of','json',str(temp)]))['streams'][0]
        assert (int(stats['nb_frames']),stats['width'],stats['height'],stats['r_frame_rate'])==(count,width,height,f'{args.rate}/1')
        temp.replace(args.out)
        print(args.out,'verified',count,'frames in',round(time.time()-start,1),'seconds',flush=True)
        return count
    finally:
        pipe.unlink(missing_ok=True)

if __name__=='__main__':main()
