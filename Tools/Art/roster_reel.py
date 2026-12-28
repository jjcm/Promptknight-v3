"""Film all playable and comparison models in the Motion Lab at half speed.

The phase marks are emitted only if the encoded clip agrees with the matching
independent screenshots from roster_fracture.py. There is no frame interpolation.
"""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import numpy as np
from PIL import Image
from roster_fracture import actors,cues,ROOT,SAVED,PROOF,TIMES

RATE=60
SPEED=.5
SPAN=178
MARKS={'Intact':.34,'Cracks':.593,'Split':.711,'Scatter':.84}
SAMPLES=[round(t*RATE/SPEED) for t in TIMES]

def plan():
    frames=[]
    for view in cues()[::len(TIMES)]:
        frames.append(dict(view,at=0,speed=SPEED,count=SPAN,warmup=60 if not frames else 10))
    return frames

def render(tag):
    dest=SAVED/'Plates'/tag
    if (SAVED/'QA'/tag).exists():raise FileExistsError(tag)
    dest.mkdir(exist_ok=False,parents=True)
    shots=dest/'plan.json'
    shots.write_text(json.dumps(plan(),indent=2)+'\n')
    subprocess.run([sys.executable,'Tools/plates.py',tag,'--cache',tag,'--plan',str(shots),
        '--rate',str(RATE),'--pipe','--cuts',str(SPAN),'--out',str(dest/'Lab.mp4')],
        cwd=ROOT,check=True,env=dict(os.environ,NIGHT_WIDTH='1920',NIGHT_HEIGHT='1080',NIGHT_CRF='16'))

def verify(movie,reference):
    assert re.fullmatch('[a-z][a-z0-9]{1,26}',reference)
    probe=json.loads(subprocess.check_output(['ffprobe','-v','error','-show_streams','-of','json',str(movie)]))
    stream=probe['streams'][0]
    assert stream['codec_name']=='h264' and len(probe['streams'])==1
    assert (stream['width'],stream['height'],stream['r_frame_rate'])==(1920,1080,'60/1')
    assert int(stream['nb_frames'])==len(actors())*SPAN
    sample='+'.join(f'eq(mod(n\\,{SPAN})\\,{s})' for s in SAMPLES)
    pixels=subprocess.check_output(['ffmpeg','-v','error','-threads','4','-i',str(movie),
        '-vf','select='+sample+',scale=480:270','-pix_fmt','rgb24','-fps_mode','passthrough','-f','rawvideo','-'])
    frames=np.frombuffer(pixels,dtype=np.uint8).reshape(len(actors()),len(TIMES),270,480,3)
    scores=[]
    for i,key in enumerate(actors()):
        # Compare against the independent 960 × 540 stills resized to the
        # same grid. The moving facets can be up to half a frame apart.
        ref=[]
        for j in range(len(TIMES)):
            path=SAVED/'Plates'/reference/f'{i*len(TIMES)+j:06d}.png'
            with Image.open(path) as f:
                ref.append(np.asarray(f.convert('RGB').resize((480,270))))
        expected=np.array(ref,dtype=np.int16)
        actual=frames[i].astype(np.int16)
        def mask(image):
            return np.max(np.abs(image[:3]-image[3]),axis=3)>42
        a,b=mask(actual),mask(expected)
        iou=(a&b).sum(axis=(1,2))/(a|b).sum(axis=(1,2)).clip(min=1)
        delta=np.abs(actual-expected).mean(axis=(1,2,3))
        print(f'{key:22} overlap {iou.round(2)}    mean pixel deltas {delta.round(2)}',flush=True)
        assert all(iou>=[.72,.59,.47]) and float(delta.max())<12.,(key,iou,delta)
        scores.extend(iou)
    return round(float(min(scores)),3)

def publish(tag):
    dest=SAVED/'Plates'/tag
    roster=json.loads((PROOF/'Roster.json').read_text())
    assert list(actors())==list(roster['skins'])
    assert json.loads((dest/'plan.json').read_text())==plan()
    log=(dest/'take.log').read_text(errors='replace')
    assert all(k in log for k in ('-NightSandbox','-NightFilm','-NightExercise=cinema',f'Night film complete {SPAN*len(actors())} frames'))
    assert not any(k in log for k in ('Error:','ensure condition failed','Failed to compile Material','Fatal error:'))
    captures=re.findall(r'Night fracture (\w+), (\d+) triangles, (\d+) plates,',log)
    assert [c[0] for c in captures]==list(actors())
    marks={}
    for index,(key,tri,parts) in enumerate(captures):
        model=roster['skins'][key]
        assert model['triangles']==int(tri) and model['plates']==int(parts)
        marks[key]=dict(start=index*SPAN,**{k:index*SPAN+round(t*RATE/SPEED) for k,t in MARKS.items()})
    movie=dest/'Lab.mp4'
    lowest=verify(movie,roster['source'])
    report=dict(engine='Unreal Engine',source=tag,rate=RATE,speed=SPEED,resolution=[1920,1080],
        frames=len(marks)*SPAN,duration=round(len(marks)*SPAN/RATE,3),framesPerSkin=SPAN,
        reference=roster['source'],minSilhouetteIoU=lowest,
        method='60 Hz Motion Lab at half speed. All cue positions are zero-based video frame indices. Compared the intact, split and scatter silhouettes against an independent set of fixed frames for every model.',
        markers=marks)
    movie.replace(PROOF/movie.name)
    (PROOF/'Lab.json').write_text(json.dumps(report,indent=2)+'\n')
    print(len(marks),'verified Motion Lab chapters',report['duration'],'seconds')

if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('tag')
    cli.add_argument('--render',action='store_true')
    args=cli.parse_args()
    if not re.fullmatch('[a-z][a-z0-9]{1,26}',args.tag):cli.error('invalid tag')
    if args.render:render(args.tag)
    publish(args.tag)
