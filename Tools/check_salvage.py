"""Two temporary Unreal processes. Send only through a loopback listen socket."""
from pathlib import Path
import argparse,json,os,re,shutil,subprocess,time

ROOT=Path(__file__).resolve().parents[1]
def publish(tag,app):
    # Fixed 1600 x 900 guest camera in the two-player check. The label
    # above the victim can be blue, so it stays outside the sample below.
    from PIL import Image
    import numpy as np
    dest=ROOT/'Saved/Tests/Salvage'/tag
    shots=(dest/'guest' if app else ROOT)/'Saved/Shots'/(tag+'guest')
    receipt=json.loads((dest/'audit.json').read_text())
    assert receipt['render_guest'] and receipt['fracture']['events']==1
    def ice(name):
        with Image.open(shots/(name+'.png')) as img:
            assert img.size==(1600,900)
            rgb=np.asarray(img.convert('RGB'),dtype=np.int16)[376:571,775:944]
            return int(((rgb[:,:,2]>rgb[:,:,0]+28)&(rgb[:,:,2]>rgb[:,:,1]+16)).sum())
    pixels={name:ice(name) for name in ('Flash','Scatter','Recovered')}
    assert pixels['Scatter']>pixels['Recovered']+700 and pixels['Flash']>pixels['Recovered']+700,pixels
    receipt['guest_blue_pixels']=pixels
    target=ROOT/'Proof/Combat'
    target.mkdir(parents=True,exist_ok=True)
    for shot,file in [('Scatter','GuestBurst'),('Flash','GuestShield'),('Recovered','Recovered')]:
        shutil.copyfile(shots/(shot+'.png'),target/(file+'.png'))
    (target/'Network.json').write_text(json.dumps(receipt,indent=2)+'\n')
    print('Rendered guest, blue pixels over the target',pixels,flush=True)

def launch(tag,port,visible,lag,app):
    dest=ROOT/'Saved/Tests/Salvage'/tag
    dest.mkdir(parents=True)
    deadline=time.monotonic()+480.
    jobs=[]
    logs=[]
    try:
        for side in ('host','guest'):
            host=side=='host'
            name=tag+side
            scene='/Engine/Maps/Entry?listen' if host else f'127.0.0.1:{port}'
            paths=dest/side
            paths.mkdir()
            log=paths/'process.log'
            logs.append(log)
            args=['bash','Tools/ue.sh','exercise']
            if app:
                args=[str(app.resolve()/'Contents/MacOS/PromptsNight'),scene,
                      '-DefaultViewportMouseCaptureMode=NoCapture','-RenderOffscreen','-NoFocus','-nosound','-NoSplash',
                      '-NoCrashReports','-unattended','-unattendedscript','-windowed','-ResX=1600','-ResY=900',
                      '-NoScreenMessages','-stdout',f'-UserDir={paths}/']
            args+=['-NightSandbox','-NightCrewDrops','-NightCrew=2','-NightSeed=1324','-NightSkin=sol','-NightLimit=240',
                   '-MULTIHOME=127.0.0.1',f'-port={port}',f'-NightCache={name}',f'-NightOut={name}',f'-NightExercise={side}',
                   '-ExecCmds=t.MaxFPS 45',f'-abslog={paths}/ue.log']
            if host or not visible:args.append('-nullrhi')
            if lag:args+=['-PktLag=55','-PktLagVariance=15','-PktLoss=2']
            with log.open('xb') as output:
                jobs.append(subprocess.Popen(args,cwd=ROOT,stdout=output,stderr=subprocess.STDOUT,
                                             env={**os.environ,'NIGHT_LEVEL':scene}))
            print(side,jobs[-1].pid,log.relative_to(ROOT),flush=True)
            if host:
                while 'Night exercise host' not in log.read_text(errors='replace'):
                    assert not jobs[0].poll() and time.monotonic()<deadline,'Could not start host'
                    time.sleep(.4)
        while any(p.poll() is None for p in jobs):
            for i,p in enumerate(jobs):
                if p.poll() not in (None,0):raise RuntimeError(f'{logs[i]} exited {p.returncode}')
            assert time.monotonic()<deadline,'Server or guest stalled'
            time.sleep(.42)
        info={'transport':'loopback','render_guest':visible,'lag_ms':55 if lag else 0,
              'lag_variance_ms':15 if lag else 0,'loss_percent':2 if lag else 0}
        for side,path in zip(('host','guest'),logs):
            raw=path.read_text(errors='replace')
            markers=[a[a.index('Salvage crew'):] for a in raw.splitlines() if 'Salvage crew' in a]
            print(side,*markers,sep='\n')
            assert 'Salvage crew passed '+side in raw and len(markers)>=4
            assert not any(k in raw for k in ('Fatal error:', 'Ensure condition failed', 'Salvage crew failed','Failed to compile Material'))
            figures=re.findall(r'Night fracture (\w+), (\d+) triangles, (\d+) plates',raw)
            if side=='guest' and visible:
                assert len(figures)==1 and figures[0][0]=='sol',('missing or duplicate guest fracture',figures)
                skin,triangles,plates=figures[0]
                assert int(triangles)>0 and int(plates)>1
                [phase]=re.findall(r'Salvage crew guest fracture at ([.\d]+) seconds',raw)
                assert .252<=float(phase)<=.52
                info['fracture']=dict(skin=skin,triangles=int(triangles),plates=int(plates),events=len(figures),
                    observed_shader_seconds=float(phase))
            else:
                assert not figures,('headless renderer built a fracture',side)
            info[side]=markers
        (dest/'audit.json').write_text(json.dumps(info,indent=2)+'\n')
    finally:
        for child in jobs:
            if child.poll() is None:
                child.terminate()
                try:child.wait(timeout=12)
                except subprocess.TimeoutExpired:child.kill();child.wait()

if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('tag')
    cli.add_argument('--port',type=int,default=17824)
    cli.add_argument('--app',type=Path,help='Development build')
    cli.add_argument('--render',action='store_true',help='Use Metal on the guest')
    cli.add_argument('--lag',action='store_true',help='Inject delay, variation and packet loss')
    cli.add_argument('--publish',action='store_true',help='Validate the captured guest images and replace the local proof')
    options=cli.parse_args()
    if options.publish and not options.render:cli.error('--publish requires --render')
    if not re.fullmatch('[a-z][a-z0-9]{0,14}',options.tag) or not 1024<=options.port<=65535:cli.error('Bad tag or port')
    launch(options.tag,options.port,options.render,options.lag,options.app)
    if options.publish:publish(options.tag,options.app)
