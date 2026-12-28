"""Combine four matched 60 fps Unreal renders with measured phase and pose error."""
from pathlib import Path
import subprocess as sp
from PIL import Image,ImageDraw
from ledge_reel import ground,label,WHITE,ICE,TINT,FOG
from cricket_sprint import SOURCES,QA,DEST,FPS,COUNT,read,digest,assess,unpack,np

WIDTH=320
FRAMES=COUNT*3

def pair(i):
    x,y=[assess(QA/q) for q in SOURCES[2*i:2*i+2]]
    points=[unpack(b,t['sprint'])[0][:64] for b,t,m in (x,y)]
    err=np.linalg.norm(points[0]-points[1],axis=-1)
    return np.max(err,axis=1),x[1]['sprint'][0]

def main():
    report=read(DEST/'Stride.json')
    background=Image.new('RGB',(1920,1080),'#0c142c')
    background.paste(ground('Flicker Fiddle'),(0,0))
    d=ImageDraw.Draw(background)
    label(d,984,45,"SIX-LEG SPRINT",51,WHITE,"heavy","mm")
    label(d,1877,46,"UNREAL     /     0.2× SPEED",25,ICE,"bold","rm")
    for x,s in [(717,"TRACKER TRAINING  01"),(1518,"TRACKER TRAINING  02")]:
        label(d,x,103,s,24,FOG,"bold","mm")
    orange='#ffbb63'
    lines=[]
    for i,which in enumerate(['before','after']):
        color=[orange,TINT][i]
        row=report[which]
        y=125+i*458
        label(d,29,y+56,["FIRST CUT","REVISED CUT"][i],49,color,"heavy")
        label(d,30,y+114,"Joint difference",24,WHITE,"bold")
        label(d,30,y+148,"95th percentile",21,FOG,"regular")
        label(d,29,y+214,f"{row['sprint']['cm']['p95']:.2f} cm",62,WHITE,"heavy")
        label(d,30,y+284,"Largest gap per frame",21,FOG,"regular")
        err,length=pair(i)
        x0=30
        path=[(x0+j*257./63,y+400-96.*v/30) for j,v in enumerate(err)]
        for line in [0,1,2]:
            yy=y+400-48*line
            d.line((x0,yy,286,yy),width=1,fill="#4a6089")
        d.line(path,width=3,fill=color,joint='curve')
        label(d,30,y+422,"One stride",19,FOG,"regular")
        label(d,286,y+422,"0–30 cm",19,FOG,"regular","rm")
        lines.append((path,length,color))
    d.rectangle((320,575,1919,582),fill="#101934")
    label(d,1116,1058,"Same 42 videos and rig in both runs. Follow the middle feet during the turn.",23,WHITE,"regular","mm")
    support=QA/"sprint-panel.png"
    background.save(support)
    args=['ffmpeg','-loglevel','error','-y','-filter_complex_threads','4','-loop','1','-framerate','60','-i',support]
    for q in SOURCES:
        folder=QA/('sprint'+q.lower())
        assert digest(next((QA/q/'Export').glob('*.pns')))==(folder/'source.sha').read_text()
        args+=['-i',folder/'sprint.mp4']
    args+=['-f','rawvideo','-pix_fmt','rgb24','-s','320x1080','-r','60','-i','pipe:0']
    nodes=[f'[{k}:v]scale=800:450:flags=lanczos,setsar=1[s{k}]'for k in range(1,5)]
    for k in range(4):
        x,y=320+(k%2)*800,125+(k//2)*458
        nodes.append(f'[{("v"+str(k))if k else "0:v"}][s{k+1}]overlay={x}:{y}:shortest=1[v{k+1}]')
    nodes.append('[v4][5:v]overlay=0:0:shortest=1,drawbox=x=1117:y=125:w=6:h=908:color=0x0c142c:t=fill,format=yuv420p[out]')
    out=DEST/'Stride.mp4'
    args+=['-filter_complex',';'.join(nodes),'-map','[out]','-threads','5','-frames:v',str(FRAMES),'-c:v','libx264','-crf','16','-preset','fast','-g','30','-an','-movflags','+faststart',out]
    panel=background.crop((0,0,WIDTH,1080))
    with sp.Popen(args,stdin=sp.PIPE) as video:
        for f in range(FRAMES):
            time=(f%COUNT)/FPS*.2
            overlay=panel.copy()
            pen=ImageDraw.Draw(overlay)
            for i,(curve,length,color)in enumerate(lines):
                x,y=curve[int(time/length*64+.5)%64]
                r=6
                pen.line((x,430+i*458,x,526+i*458),fill='#8fa3bf',width=1)
                pen.ellipse((x-r,y-r,x+r,y+r),fill=WHITE,outline=color,width=2)
            video.stdin.write(overlay.tobytes())
    assert video.returncode==0
    assert int(sp.check_output(['ffprobe','-v','error','-select_streams','v:0','-show_entries','stream=nb_frames','-of','csv=p=0',out]))==FRAMES
    print('Checked',FRAMES,'frames',digest(out))

if __name__=='__main__':main()
