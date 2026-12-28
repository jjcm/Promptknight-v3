"""Matched camera replays. The two sides share a recorded movement path."""
from pathlib import Path
import argparse
import subprocess
import numpy as np

BASE=Path(__file__).resolve().parents[2]
SHOTS=BASE/'Saved/Shots'
WIDTH=896
HEIGHT=504
TITLE=96
CAST=[
    ('veldescent','06','Star Jumper','Grass ridge',24,8,76,18,49),
    ('dashdescent','05','Dash','Orchard',24,171,250,197,232),
    ('raydescent','06','Kite','Dune bank',24,36,120,61,95),
    ('stairhead','01','Sumi','Stairwell',10,41,91,52,81),
    ('rayhead','01','Kite','Corner landing',10,81,123,96,112),
]
def command(args):
    subprocess.run([str(x) for x in args],check=True)

def measured(directory,fps):
    a=np.loadtxt(directory/('walk.csv' if fps==10 else 'travel.csv'),delimiter=',',skiprows=1)
    return a[:,:11] if fps==10 else a[:,:9]

def title(path,name,place,n,total,slowed):
    font='/System/Library/Fonts/Supplemental/Verdana Bold.ttf'
    cmd=['magick','-size',f'{WIDTH*2}x{TITLE}','xc:#14141c','-font',font,'-gravity','NorthWest']
    def label(x,y,size,hue,word):
        cmd.extend(['-pointsize',size,'-fill',hue,'-annotate',f'+{x}+{y}',word])
    label(26,13,17,'#f8ce70',f'PROMPTKNIGHT    /    {n:02}    OF    {total:02}')
    label(25,41,29,'#fffaee',name+'     /     '+place)
    label(WIDTH-164,41,25,'#d1ced6','BEFORE')
    label(WIDTH+32,41,25,'#86e4c9','AFTER')
    label(1510,40,23,'#fffaee','1/3   SPEED' if slowed else 'FULL SPEED')
    command(cmd+['-depth','8',path])

def main():
    cli=argparse.ArgumentParser()
    cli.add_argument('hill')
    cli.add_argument('stairs')
    cli.add_argument('--slides-only',action='store_true')
    cli.add_argument('--canopy',action='store_true',help='Compare two tyre captures on the same drive')
    cli.add_argument('--drive',action='store_true',help='Compare updated default driving views at a tree and on the ridge')
    cli.add_argument('--seat',action='store_true',help='Compare matched driver visibility captures from the overhead orbit')
    cli.add_argument('--out',type=Path,default=BASE/'Proof'/'Camera.mp4')
    args=cli.parse_args()
    stage=BASE/'Saved/QA/CameraCuts'
    stage.mkdir(exist_ok=True,parents=True)
    pieces=[]
    actors=CAST[:3] if args.slides_only else CAST
    if args.canopy:
        actors=[('tyres',args.stairs,'Snowcap Ridge','Low branches',30,46,145,83,109)]
    if args.drive:
        actors=[('posts','01','Dash','Tree on the shoulder',30,11,114,11,46),
                ('tyres','01','Frost Pouch','Snowcap Ridge',30,44,145,82,105)]
    if args.seat:
        actors=[('keepseat',args.stairs,'Paw Bell','Overhead camera',30,11,82,16,69)]
    for i,(stem,before,name,place,fps,start,end,l,r) in enumerate(actors,1):
        clips=[SHOTS/(stem+s) for s in (before,args.stairs if fps==10 or stem=='posts' else args.hill)]
        paths=[measured(c,fps) for c in clips]
        assert np.allclose(paths[0],paths[1],atol=.01,rtol=0),stem
        for slow,(a,b) in enumerate(((start,end),(l,r))):
            out=stage/(stem+str(slow)+'.mp4')
            bar=out.with_suffix('.png')
            title(bar,name,place,i,len(actors),slow)
            inputs=[]
            for clip in clips:
                inputs+=['-framerate',str(fps),'-start_number',str(a),'-i',clip/'f%06d.png']
            n=b-a
            crop='crop=448:252:416:298,' if args.seat and slow else ''
            filters=''.join(f'[{k}:v]{crop}trim=end_frame={n},setpts={1+slow*2}*(PTS-STARTPTS),scale={WIDTH}:{HEIGHT}:flags=lanczos,setsar=1,format=rgb24[i{k}];' for k in (0,1))
            filters+='[i0][i1]hstack,drawbox=x=894:y=0:w=4:h=ih:color=0x14141c:t=fill[pair];'
            filters+=f'[2:v]format=rgb24[bar];[bar][pair]vstack=inputs=2:shortest=1,fps=30,format=yuv420p[video]'
            command(['ffmpeg','-v','error','-y',*inputs,'-loop','1','-framerate','30','-i',bar,
                '-filter_complex',filters,'-map','[video]','-an','-c:v','libx264','-preset','veryfast',
                '-threads','4','-crf','16','-pix_fmt','yuv420p','-video_track_timescale','90000',out])
            pieces.append(out)
    parts=stage/('canopy.txt' if args.canopy else 'drivers.txt' if args.seat else 'drive.txt' if args.drive else 'segments.txt')
    parts.write_text(''.join(f"file '{p.name}'\n" for p in pieces))
    command(['ffmpeg','-y','-v','error','-f','concat','-safe','1','-i',parts,
             '-map','0:v','-c','copy','-movflags','+faststart',args.out])
    command(['ffprobe','-v','error','-show_entries','stream=duration,nb_frames,width,height',args.out])

if __name__=='__main__':main()
