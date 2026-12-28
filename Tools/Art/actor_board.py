"""Four synthetic actors on a common clock. Two Metal and two CPU Vulkan passes."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import actor_overlap
from actor_pair import artwork, ICE, LIME, PAPER, INK
from actor_crossplay import SHOTS, RATE

W,H=1920,1280
AREAS=((16,96),(960,96),(16,692),(960,692))
# Use an even-sized 16:9 frame with no cropping. A narrow inset separates columns.
WIDTH,HEIGHT=928,522


def label(path,names,shot):
    page,text,polygon,star,rect=artwork(W,H)
    rect(0,0,W,96,'#131d40')
    star(45,49,23,ICE)
    x=text(84,44,'PROMPT',48)
    x=text(x,44,'KNIGHT',48,LIME)
    rect(round(x+32),25,round(x+35),71,'#465476')
    text(x+63,48,'Motion Lab',28,PAPER,bold=False)
    for i,action in enumerate(SHOTS):
        x=668+i*156
        current=action==shot
        if current:
            polygon([(x+8,21),(x+148,21),(x+140,75),(x,75)],LIME)
        text(x+74,45,action.upper(),31,INK if current else '#b9cae8','mm')
    for i,((x,y),name) in enumerate(zip(AREAS,names)):
        x+=8
        rect(x,y,x+WIDTH,y+HEIGHT,(0,0,0,0))
        y+=HEIGHT+32
        star(x+15,y,14,LIME if i%2==0 else ICE)
        text(x+44,y-2,name.upper(),39)
        text(x+WIDTH-4,y,'Mac   /   Metal' if i%2==0 else 'Linux   /   Vulkan',23,'#aac1df','rm',False)
    page.resize((W,H),Image.Resampling.LANCZOS).save(path)


def film(mac,linux,manifest,out):
    result=actor_overlap.compare(mac,linux,manifest)
    if result['flagged'] or len(result['actors'])!=4:
        raise ValueError('Use four actors with clean paired captures')
    names=list(result['actors'])
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        cmd=['ffmpeg','-nostdin','-hide_banner','-loglevel','error']
        graph=[]
        sections=[]
        for i,(action,shot) in enumerate(SHOTS.items()):
            for j,name in enumerate(names):
                root=linux if j%2 else mac
                cmd+=['-framerate',str(RATE),'-threads','1','-i',str(root/(name+'_'+action+'_%03d.png'))]
                graph.append(f'[{5*i+j}:v]trim=end_frame={shot[3]},setpts=PTS-STARTPTS,'
                             f'scale={WIDTH}:{HEIGHT}:flags=lanczos,setsar=1[p{i}_{j}]')
            title=Path(tmp)/(action+'.png')
            label(title,names,action)
            cmd+=['-framerate',str(RATE),'-i',str(title)]
            graph.append(f'[p{i}_0]pad={W}:{H}:24:96[m{i}_0]')
            for j in range(1,4):
                x,y=AREAS[j]
                graph.append(f'[m{i}_{j-1}][p{i}_{j}]overlay={x+8}:{y}:shortest=1[m{i}_{j}]')
            graph.append(f'[m{i}_3][{5*i+4}:v]overlay=0:0:eof_action=repeat[t{i}]')
            sections.append(f'[t{i}]')
        graph.append(''.join(sections)+f'concat=n={len(sections)}:v=1:a=0,format=yuv420p[film]')
        cmd+=['-filter_complex_threads','4','-filter_complex',';'.join(graph),'-map','[film]','-an',
              '-c:v','libx264','-threads','6','-crf','16','-preset','fast','-movflags','+faststart',
              '-fps_mode','passthrough','-n',str(out)]
        subprocess.run(cmd,check=True)
    probe=json.loads(subprocess.check_output(['ffprobe','-v','error','-show_entries',
            'stream=width,height,nb_frames,avg_frame_rate','-of','json',str(out)]))['streams'][0]
    if (int(probe['nb_frames'])*4!=result['frames'] or (probe['width'],probe['height'])!=(W,H)
            or probe['avg_frame_rate']!=f'{RATE}/1'):
        raise ValueError('Incorrect dimensions or running time')
    print(probe)


if __name__=='__main__':
    os.umask(0o077)
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('manifest',type=Path)
    p.add_argument('mac',type=Path)
    p.add_argument('linux',type=Path)
    p.add_argument('out',type=Path)
    a=p.parse_args()
    film(a.mac,a.linux,a.manifest,a.out)
