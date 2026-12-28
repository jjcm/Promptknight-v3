"""Assemble four simultaneous Unreal views of an occupied Rover at Beacon Hill.

Run Tools/check_crew.py with --ride-wall --ride-views --ride-film, --render-host
and --render-guests. The ride proof is captured in the private test profile.
No render interpolation. Each output frame is the closest original viewport
sample on that client's event clock. The server supplies collision damage.
"""
import argparse
from pathlib import Path
import json
import re
import subprocess
import tempfile
import numpy as np
from PIL import Image

ROOT=Path(__file__).resolve().parents[2]
SAVE=ROOT/'Saved'
PROOF=ROOT/'Proof'
OUT=PROOF/'Motors'
LABELS=['Driver','Front right','Rear left','Rear right']
RATE=30
BEFORE=3.25
AFTER=2.
FRAMES=round((BEFORE+AFTER)*RATE*2)
TIMES=np.arange(FRAMES)/(RATE*2)-BEFORE

def load(path):
    return json.loads(path.read_text())

def export(tag, report, run):
    rows=sorted((r for r in report['rideViews']['beacon'] if r['round']==run),key=lambda r:r['seat'])
    assert [r['seat'] for r in rows]==list(range(4))
    seed=rows[0]['seed']
    takes=[]
    crew=[]
    for row in rows:
        participant=report['seats'][row['client']]
        # A winner keeps their trial. Other players draw from the Blender.
        wear=participant if run==1 else participant['rematch']
        name=load(PROOF/'Validation/Live'/wear['model']/'bundle.json')['title']
        folder=SAVE/'Plates'/f"{tag}{row['client']}"/str(seed)
        timing=load(folder/'frames.json')
        w,h=timing['width'],timing['height']
        assert (w,h)==(1280,720)
        frames=np.memmap(folder/'raw.bgra','uint8','r',shape=(timing['frames'],h,w,4))
        source=timing['samples']
        zero=next(r['time'] for r in source if not r['standing'])
        assert abs(zero-row['breakAtSeconds'])<=.001
        times=np.array([r['time'] for r in source])-zero
        assert times[0]<=TIMES[0] and times[-1]>TIMES[-1]
        indices=np.argmin(abs(times[None,:]-TIMES[:,None]),axis=1)
        assert all(source[i]['riders']==4 for i in indices)
        takes.append((frames,indices))
        crew.append(dict(seat=row['seat'],label=LABELS[row['seat']],name=name,player=participant['alias'],
                         samples=len(source),used=len(set(indices)),seenAt=zero,
                         furthestMs=round(float(abs(times[indices]-TIMES).max())*1e3,2)))
    movie='Convoy'+('' if run==1 else str(run))
    # Tiles use seat order, independent of the packages each rider uploaded.
    canvas=np.empty((2*h,2*w,4),np.uint8)
    with tempfile.TemporaryDirectory(dir=OUT) as folder:
        clip=Path(folder)/(movie+'.mp4')
        stream=subprocess.Popen(['ffmpeg','-hide_banner','-loglevel','error','-nostdin','-f','rawvideo',
            '-s',f'{w*2}x{h*2}','-pix_fmt','bgra','-framerate',str(RATE),'-i','-','-an','-c:v','libx264',
            '-threads','5','-preset','veryfast','-crf','16','-g','15','-pix_fmt','yuv420p','-movflags','+faststart',
            str(clip)],stdin=subprocess.PIPE)
        try:
            for i in range(FRAMES):
                for slot,(frames,indices) in enumerate(takes):
                    y=slot//2*h
                    x=slot%2*w
                    canvas[y:y+h,x:x+w]=frames[indices[i]]
                if i==round((BEFORE-.22)*RATE*2):
                    Image.fromarray(canvas[:,:,2::-1]).save(Path(folder)/(movie+'.jpg'),quality=94,subsampling=0)
                stream.stdin.write(memoryview(canvas))
        finally:
            stream.stdin.close()
            rc=stream.wait()
        if rc:raise RuntimeError(f'ffmpeg failed with code {rc}')
        media=json.loads(subprocess.check_output(['ffprobe','-v','error','-show_streams','-of','json',str(clip)]))
        video=media['streams'][0]
        assert int(video['nb_frames'])==FRAMES and video['width']==2*w and video['height']==2*h
        assert video['codec_name']=='h264' and video['r_frame_rate']==f'{RATE}/1'
        for f in Path(folder).iterdir():f.replace(OUT/f.name)
    first=rows[0]
    return dict(name=movie,seed=seed,crew=crew,damage=first['damage'],hp=first['wallHP'],kmh=first['authoritativeKmh'],
                wallSeenSpreadMs=round(1000*np.ptp([r['seenAt'] for r in crew]),2),
                metres=round(first['advanceCm']/100,2),inGear=first['peakCmPerSec'])

def main(tag):
    if not re.fullmatch('[a-z][a-z0-9_]{1,15}',tag):raise ValueError(tag)
    report=load(SAVE/'QA'/(tag+'.json'))
    assert report['renders_host'] and report['renders_guests']
    assert report['processes']==4 and report['rounds'] in (1,2)
    trips=[export(tag,report,run+1) for run in range(report['rounds'])]
    summary=dict(trips=trips,checks=len(report['checks']),rate=RATE,frames=FRAMES,contact=BEFORE*2,
        method='Half speed. Nearest captured frame on each client, aligned on the first observed loss of the exterior timber panel. No sound or interpolated motion. Seat order follows the boarding in each run.')
    report['clips']=summary
    (PROOF/'Validation/Island/Convoy322.json').write_text(json.dumps(report,indent=2)+'\n')
    render(summary)
    print(json.dumps(summary,indent=2))

def render(summary):
    html=Path(__file__).with_name('convoy.html').read_text()
    assert html.count('/*TRIPS*/')==1
    (PROOF/'Convoy.html').write_text(html.replace('/*TRIPS*/',json.dumps(summary).replace('</','<\\/')))

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('tag',nargs='?')
    ap.add_argument('--page-only',action='store_true')
    args=ap.parse_args()
    if args.page_only:render(load(PROOF/'Validation/Island/Convoy322.json')['clips'])
    else:main(args.tag)
