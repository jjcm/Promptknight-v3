"""Make a matched H3 comparison from the first two QA pairs and their receipts.

Requires FFmpeg, ImageMagick and the project fonts. Inputs come only from
the synthetic sprint fixture experiment. Do not search player job folders.
"""
import argparse
import json
from pathlib import Path
import subprocess
import sys

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import lens_sprint as sprint
from crawler_lens import digest
from lens_report import require

FONT=HERE.parents[1]/'Content/Type'
TITLE=FONT/'BarlowCondensed-ExtraBold.ttf'
COPY=FONT/'Reef-Medium.ttf'
BOLD=FONT/'Reef-Bold.ttf'
MILK='#fffdfa'
CYAN='#74e7ff'
LIME='#d8ff5c'


def movies(root,report):
    cases=('scarab','velvet')
    for slug in cases:
        folder=root/'sprint'/slug
        records=json.loads((folder/'sprint-results.json').read_text())['takes']
        for mode in sprint.MODES:
            row,=[r for r in records if r['mode']==mode and r['pair']==0]
            # Permit a receipt-only copy with just the four preview movies.
            # The other 44 movies can stay on the machine that filmed them.
            p=root/'sprint/samples'/f'{slug}-{mode}.mp4'
            if not p.is_file():
                p,=(folder/'runs').glob('*/films/'+row['label']+'.mp4')
            require(not p.is_symlink() and digest(p)==row['movie'],'Unexpected footage')
            meta=probe(p)
            require(int(meta['nb_frames'])==124 and (meta['width'],meta['height'])==(1024,576)
                    and meta['r_frame_rate']=='24/1','Changed recording format')
            yield slug,mode,p,row,report['fixtures'][slug]


def probe(path):
    cmd=['ffprobe','-v','error','-of','json','-show_entries','stream=nb_frames,width,height,r_frame_rate',path]
    info,=json.loads(subprocess.check_output(cmd))['streams']
    return info


def render(root,out):
    report=sprint.report(root)
    samples=list(movies(root,report))
    board=out/'titles.png'
    card=['magick','-size','1600x1320','xc:#0d162c','-gravity','NorthWest']
    def words(x,y,font,px,color,copy):
        card.extend(['-font',font,'-pointsize',str(px),'-fill',color,'-annotate',f'+{x}+{y}',copy])
    def rect(x,y,w,h,fill):
        card.extend(['-fill',fill,'-draw',f'rectangle {x},{y} {x+w-1},{y+h-1}'])
    words(36,16,TITLE,56,MILK,'GETTING A CLEAN SPRINT')
    words(991,38,BOLD,22,CYAN,'PROMPTKNIGHT    /    MOTION STUDY   01')
    rect(36,100,1528,2,'#354a69')
    words(36,112,TITLE,40,MILK,'ORIGINAL DIRECTION')
    words(812,112,TITLE,40,LIME,'FIXED CAMERAS  +  RUN IN PLACE')
    origins=[]
    for index,(slug,mode,_,row,stats) in enumerate(samples):
        x,y=36+776*(index%2),193+542*(index//2)
        origins.append((x,y))
        rect(x,y-3,752,3,CYAN if index%2==0 else LIME)
        rect(x,y+422,752,82,'#1c2b47')
        if slug=='scarab':
            metric=f"{row['clip']} of 124 frames touch the edge"
            if not row['clip']:metric='No frames touch the edge'
            label='BEETLE   /   SIX FEET'
        else:
            metric=f"Cycle error {row['motion']['cycle_error']:.3f}   ·   Limit 0.370"
            label='SPIDER   /   EIGHT FEET'
        passed=stats['both_pass']+stats['regressed' if mode=='original' else 'cleared']
        words(x+16,y+438,BOLD,20,CYAN,label)
        words(x+16,y+464,COPY,21,MILK,metric)
        words(x+514,y+438,TITLE,33,LIME if passed==12 else MILK,f'{passed} / 12 PASSED')
    words(36,1266,COPY,21,'#b3c6dd','First paired seed shown per rig. Totals count all 12 seeds per rig. Both directions use the same starting image.')
    subprocess.run([*card,'-depth','8',board],check=True)
    dest=out/'CrawlerSprint.mp4'
    cmd=['ffmpeg','-nostdin','-v','error','-n','-i',board]
    for _,_,movie,_,_ in samples:cmd.extend(['-stream_loop','1','-i',movie])
    filters=['[0:v]loop=loop=247:size=1:start=0,setpts=N/(24*TB),fps=24[bg]']
    tail='bg'
    for n,(x,y) in enumerate(origins):
        filters.append(f'[{n+1}:v]scale=752:424:flags=lanczos,setsar=1,setpts=PTS-STARTPTS[v{n}]')
        filters.append(f'[{tail}][v{n}]overlay={x}:{y}:shortest=1[p{n}]')
        tail='p'+str(n)
    subprocess.run([*cmd,'-filter_complex',';'.join(filters),'-map',f'[{tail}]','-frames:v','248','-an',
                    '-c:v','libx264','-crf','16','-preset','veryfast','-threads','6','-pix_fmt','yuv420p',
                    '-movflags','+faststart','-map_metadata','-1',dest],check=True)
    require(int(probe(dest)['nb_frames'])==248,'Expected two passes through the first pair')
    print('Verified two loops of four matched clips')


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--root',type=Path,required=True)
    ap.add_argument('--out',type=Path,required=True)
    args=ap.parse_args()
    args.out.mkdir(exist_ok=False,parents=True)
    render(args.root.resolve(strict=True),args.out)


if __name__=='__main__':main()
