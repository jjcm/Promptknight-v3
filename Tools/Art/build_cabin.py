"""Join paired Unreal drives into a frame-locked single video.

Both sides use the original camera and exposure. Keep a single stereo mix
from the current version, with a short fade at the six changes of crew.
"""
from pathlib import Path
import argparse
import hashlib
import json
import re
import subprocess
import tempfile
import wave
from cabin_reel import CREWS,ROOT,QA

CAST=[
    ('twins','Double act'),
    ('rays','Twin dragons'),
    ('friends','Mixed crew'),
    ('bugs','Shells and claws'),
    ('hounds','Four paws'),
    ('team','The originals'),
]
MOTORS=ROOT/'Proof'/'Motors'
BEATS=420

def run(*args):
    subprocess.run(['ffmpeg','-hide_banner','-nostdin','-loglevel','error','-y',*map(str,args)],check=True)

def probe(path):
    return json.loads(subprocess.check_output(['ffprobe','-v','error','-show_streams','-of','json',str(path)]))['streams']

def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def sequence(key,tag):
    folder=QA/key
    plate=folder/'Saved/Plates'/tag
    path=plate/'raw.mp4'
    wav=folder/'Saved/BouncedWavFiles'/(tag+'.wav')
    view=folder/'Saved/Views'/(tag+'.csv')
    video,=probe(path)
    assert int(video['nb_frames'])==BEATS and video['avg_frame_rate']=='60/1'
    assert video['width']==1600 and video['height']==900
    with wave.open(str(wav)) as source:
        assert source.getframerate()==48000 and source.getnchannels()==2
        trim=source.getnframes()-48000*7
        assert 0<=trim<48000
    rows=(plate/'take.log').read_text()
    frames=re.findall(r'Cabin shot (\d+)/\d+. (\d+) of (\d+). Steer ([-\d.]+). Speed ([-\d.]+)',rows)
    assert len(frames)>=35 and all(x==y and abs(float(speed))<5 for _,x,y,_,speed in frames)
    info=dict(key=tag,videoSha256=digest(path),audioSha256=digest(wav),cameraSha256=digest(view),
              frames=len(view.read_text().splitlines()),seats=int(frames[0][1]),leadSamples=trim)
    return path,wav,info,frames

def encode(before,after,sourceA,sourceB):
    output=MOTORS/'Riders.mp4'
    manifests=[]
    for name in [sourceA,sourceB]:
        directory=QA/name
        data=json.loads((directory/'source.json').read_text())
        for file,sha in data.items():
            assert digest(directory/'Source/PromptsNight'/file)==sha,file
        manifests.append(data)
    rows=[]
    with tempfile.TemporaryDirectory(dir=QA) as tmp:
        root=Path(tmp)
        playlist=[]
        for i,(crew,title) in enumerate(CAST):
            a,_,one,old=sequence(sourceA,crew+before)
            b,wav,two,new=sequence(sourceB,crew+after)
            assert one['cameraSha256']==two['cameraSha256']
            assert one['frames']==two['frames']==BEATS
            assert one['seats']==two['seats']==len(CREWS[crew].split('+'))
            assert old==new,crew
            dest=root/f'crew{i}.mp4'
            trim=two['leadSamples']
            chain=('[0:v][1:v]hstack=inputs=2,fps=60,setsar=1[v];'
                   f'[2:a]atrim=start_sample={trim}:end_sample={trim+336000},asetpts=PTS-STARTPTS,'
                   'afade=t=in:d=0.07,afade=t=out:st=6.9:d=0.10[a]')
            run('-threads',3,'-i',a,'-threads',3,'-i',b,'-i',wav,
                '-filter_complex',chain,'-map','[v]','-map','[a]','-c:v','libx264','-threads',10,
                '-crf',17,'-g',30,'-preset','veryfast','-pix_fmt','yuv420p','-c:a','pcm_s16le',
                '-f','mov',dest)
            assert int(probe(dest)[0]['nb_frames'])==BEATS
            playlist.append("file '"+dest.name+"'")
            rows.append(dict(name=crew,title=title,cast=CREWS[crew].split('+'),firstFrame=i*BEATS,before=one,after=two))
            print(title,crew,dest.stat().st_size,flush=True)
        order=root/'order.txt'
        order.write_text('\n'.join(playlist)+'\n')
        chapters=root/'chapters.txt'
        chapters.write_text(';FFMETADATA1\ntitle=PromptKnight | The passenger test\n'+''.join(
            '[CHAPTER]\nTIMEBASE=1/60\nSTART=%d\nEND=%d\ntitle=%s\n'%(i*BEATS,(i+1)*BEATS,title)
            for i,(_,title) in enumerate(CAST)))
        # Encode sound once so the encoder's priming samples cannot build
        # up at joins. Both pictures share one elementary video stream.
        result=root/'riders.mp4'
        run('-f','concat','-safe',1,'-i',order,'-f','ffmetadata','-i',chapters,
            '-map','0:v','-map','0:a','-map_metadata',1,'-map_chapters',1,
            '-c:v','copy','-c:a','aac','-b:a','192k','-movflags','+faststart',result)
        v,a,*rest=probe(result)
        assert int(v['nb_frames'])==BEATS*len(rows)
        assert v['width']==3200 and v['height']==900 and v['avg_frame_rate']=='60/1'
        assert a['channels']==2 and abs(float(a['duration'])-7*len(rows))<.003
        run('-xerror','-i',result,'-f','null','-')
        result.replace(output)
    frames=BEATS*len(rows)
    report=dict(duration=frames/60,hz=60,stereoHz=48000,frames=frames,width=3200,height=900,
                footage='Unreal development builds. The same scripted steering and camera on a parked vehicle. Audio from the current build.',
                source=manifests,takes=rows,sha256=digest(output))
    (ROOT/'Proof/Validation/Island/Riders321.json').write_text(json.dumps(report,indent=2)+'\n')
    run('-ss','3.35','-i',output,'-frames:v',1,'-q:v',2,MOTORS/'Riders.jpg')
    thumbs=MOTORS/'Seats'
    thumbs.mkdir(exist_ok=True)
    for i,(crew,_) in enumerate(CAST):
        # Leave the exact same camera on each chapter card as a visual cue.
        run('-ss',str(i*7+1.85),'-i',output,'-frames:v',1,'-vf',
            'crop=1600:900:1600:0,scale=576:324:flags=lanczos','-q:v',2,thumbs/(crew+'.jpg'))
    page=Path(__file__).with_name('cabin.html')
    (MOTORS.parent/'Cabin.html').write_bytes(page.read_bytes())
    print(output,frames,output.stat().st_size,flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--before',default='320b')
    p.add_argument('--after',default='321a')
    p.add_argument('--source-a',default='Cabin320')
    p.add_argument('--source-b',default='Cabin321')
    args=p.parse_args()
    encode(args.before,args.after,args.source_a,args.source_b)
