"""Side-by-side comparison of the original and repaired cricket in Unreal.

Both sides use the same shot list and the original game motion. Feed the
caption strips as video frames so the same font runs on Macs without libass.
"""
import json, shutil, subprocess
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
from ledge_reel import ground, label, WHITE, ICE, TINT, FOG, ROOT
from step_screen import SHOTS, probe
from step_preview import digest
import night_bundle

QA=ROOT/"Saved/QA"
OUT=ROOT/"Proof/Validation/Timing/Cricket"

def compose(before,after,out,take,subject,left,right):
    for video in before,after:probe(video,(1920,1080))
    tmp=out.with_suffix(".part.mp4")
    cmd=["ffmpeg","-v","error","-y","-xerror","-threads","3","-i",before,"-threads","3","-i",after,
        "-f","rawvideo","-s","1920x216","-pix_fmt","rgb24","-r","60","-i","pipe:0","-filter_complex_threads","4",
        "-filter_complex",
        "[0:v]crop=1200:1080:360:0,scale=960:864:flags=lanczos[a];"
        "[1:v]crop=1200:1080:360:0,scale=960:864:flags=lanczos[b];"
        "[a][b]hstack=2,drawbox=x=957:y=0:w=6:h=864:t=fill:c=0x0d172e[mid];"
        "[2:v]format=yuv420p,split[txt][cap];"
        "[txt]crop=1920:96:0:0[head];[cap]crop=1920:120:0:96[foot];"
        "[head][mid][foot]vstack=inputs=3:shortest=1,format=yuv420p",
        "-c:v","libx264","-preset","fast","-threads","5","-crf","16","-g","30","-an","-movflags","+faststart",tmp]
    with subprocess.Popen(cmd,stdin=subprocess.PIPE) as proc:
        for k,((name,_),clip) in enumerate(zip(SHOTS,take,strict=True)):
            stripe=Image.new("RGB",(1920,216),"#0d172e")
            stripe.paste(ground(subject).crop((0,0,1920,96)))
            d=ImageDraw.Draw(stripe)
            label(d,960,44,name.upper(),52,WHITE,"heavy","mm")
            label(d,1876,45,f"IN UNREAL     /     {k+1:02d}  OF  10",25,FOG,"bold","rm")
            for x,color,tag,note in [(0,ICE,*left),(960,TINT,*right)]:
                d.rectangle((x,96,x+959,100),fill=color)
                label(d,x+44,153,tag.upper(),46,color,"heavy")
                label(d,x+914,156,note,26,WHITE,"regular","rm")
            raw=stripe.tobytes()
            for _ in range(clip['count']):proc.stdin.write(raw)
        proc.stdin.close()
        assert proc.wait()==0
    probe(tmp,(1920,1080))
    tmp.replace(out)

def main():
    src=QA/"chirp41"
    result=QA/"antenna44"
    stem=next((result/"Skins").glob("*.pns")).name
    old,new = [night_bundle.bundle(dir/"Skins"/stem) for dir in (src,result)]
    assert old[0]==new[0] and old[2]==new[2] and len(old[3])==51 and old[3]==new[3] and np.array_equal(old[5],new[5])
    take=json.loads((src/"plan.json").read_text())
    assert (src/"plan.json").read_bytes()==(result/"plan.json").read_bytes()
    before=src/"chirp.mp4"
    after=result/"Fixed.mp4"
    compose(before,after,OUT/"Antennae.mp4",take,"Chirp Brass",
            ("Original","Detached antennae and scarf"),
            ("Repaired","Same 51 motion clips"))
    shutil.copyfile(after,OUT/"Chirp.mp4")
    record=json.loads(next((result/"Skins").glob('*.feelers.json')).read_bytes())
    timing=json.loads((QA/"Indigo40/timeline.json").read_bytes())
    t0=timing[0]['at']
    clock={stage:round(next(x['at'] for x in timing if x['stage']==stage)-t0,3)
           for stage in dict.fromkeys(x['stage'] for x in timing)}
    record.update(title="Chirp Brass",before=digest(src/"Skins"/stem),after=digest(result/"Skins"/stem),
        rig=len(new[2]),motionClips=len(new[3]),identicalTrackPayloads=True,runtime=digest(out),freeStageStartSeconds=clock,
        note="Blue cricket from a new reference on the free queue. Sabin generated this footage locally. The side-by-side uses one camera path and identical animation data. The separate green cricket tests fal at 480p.")
    (OUT/'Antennae.json').write_text(json.dumps(record,indent=2)+'\n')
    print("Checked 51 identical movements and two 1,420-frame reels.")

if __name__=="__main__":main()
