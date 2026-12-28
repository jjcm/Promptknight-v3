"""Review Flicker Fiddle's shipped weapons in the Unreal Motion Lab."""
from pathlib import Path
import json,os,sys,subprocess as sp
from PIL import Image,ImageDraw
from ledge_reel import ROOT,ground,label,TINT,WHITE,ICE,FOG
from cricket_repeat import QA,DEST,read
from step_preview import digest

fps=60
count=180
groups=[('Pistol','pistol'),('SMG','smg'),('Rifle','rifle'),('Shotgun','shotgun'),('Sniper','sniper')]
work=QA/'CricketArms'
work.mkdir(exist_ok=True,parents=True)
source=ROOT/'Content/Wardrobe/guest_fiddle.pns'
export,=(QA/'Cricket40/Export').glob('*.pns')
library=read(export.with_suffix('.sources.json'))['library']

def shot(i,kind,camera):
    name,suffix=groups[i]
    action=kind+'_'+suffix
    if action=='reload_rifle':action='reload'
    item=library[action]
    assert item['weapon']==i
    turns=5 if kind=='carry' else 1
    length=item['duration']
    speed=turns*length*fps/(count if item['loop'] else count-1)
    angle,arc,pitch,zoom,view=camera
    return dict(actor='guest_fiddle',clip=action,gun=i,count=count,angle=angle,arc=arc,
                pitch=pitch,zoom=zoom,view=view,warmup=12,speed=speed,y=36 if kind=='fire' else 0)
def plan():
    from night_bundle import bundle
    assert bundle(source)[2:4]==bundle(export)[2:4]
    views=[]
    for i in range(len(groups)):
        views.extend([shot(i,'reload',(-72,50,15,.94 if i<2 else .89,'clean')),
            shot(i,'carry',(26,49,8,.93,'clean')),
            shot(i,'fire',(-78,0,13,.89,'clean_grip'))])
    views[0]['warmup']=78
    return views
def run(trim=False):
    target=work/('preview.mp4' if trim else 'full.mp4')
    path=work/'plan.json'
    path.write_text(json.dumps(plan(),indent=2))
    cmd=[sys.executable,'-u','Tools/plates.py','fiddleweapons','--plan',path,
         '--rate',str(fps),'--pipe','--out',target]
    if trim:cmd.append('--trim')
    sp.run(cmd,cwd=ROOT,env=dict(os.environ,NIGHT_WIDTH='1920',NIGHT_HEIGHT='1080',
           NIGHT_CRF='14'),check=True)
    if not trim:(work/'input.sha').write_text(digest(path)+':'+digest(source))


def panel(i,shots):
    base=Image.new('RGB',(1920,1080),'#0c142c')
    base.paste(ground('Flicker Fiddle'))
    d=ImageDraw.Draw(base)
    label(d,968,44,groups[i][0].upper(),55,WHITE,'heavy','mm')
    label(d,1882,46,'UNREAL    /    WEAPON MOTION',23,FOG,'bold','rm')
    for x,y,width,name,cut in zip([28,1162,1162],[114,114,564],[1106,730,730],
                                 ['Reload','Carry','Recoil'],shots):
        d.ellipse((x,y-6,x+12,y+6),fill=TINT if name=='Reload' else ICE)
        label(d,x+28,y,name.upper(),23,WHITE)
        label(d,x+width,y,f"{cut['speed']:.2f}×",22,ICE,'bold','rm')
    for j,(name,_) in enumerate(groups):
        tx=202+379*j
        d.rounded_rectangle((tx-175,1019,tx+175,1065),radius=9,fill=TINT if i==j else '#192b49')
        label(d,tx,1042,f'{j+1:02}   '+name,23,'#111c32' if i==j else WHITE,'bold','mm')
    path=work/f'panel{i}.png'
    base.save(path)
    return path

def assembly_for(i,shots):
    plate=panel(i,shots)
    out=work/f'weapon{i}.mp4'
    cmd=['ffmpeg','-hide_banner','-loglevel','error','-y','-filter_complex_threads','3',
         '-loop','1','-framerate',str(fps),'-i',plate]
    for j in range(3):
        cmd+=['-ss',str((i*3+j)*count/fps),'-i',work/'full.mp4']
    filters=[
        '[1:v]scale=1536:864:flags=lanczos,crop=1112:864,setsar=1[a]',
        '[2:v]scale=736:414:flags=lanczos,setsar=1[b]',
        '[3:v]scale=736:414:flags=lanczos,setsar=1[c]',
        '[0:v][a]overlay=26:138:shortest=1[large]',
        '[large][b]overlay=1158:138:shortest=1[stack]',
        '[stack][c]overlay=1158:588:shortest=1[out]']
    cmd+=['-filter_complex',';'.join(filters),'-map','[out]','-frames:v',str(count),
          '-an','-c:v','libx264','-preset','fast','-crf','15','-threads','5','-pix_fmt','yuv420p',out]
    sp.run(cmd,check=True)
    print(groups[i][0],out.stat().st_size,flush=True)
    return out

def assemble():
    path=work/'plan.json'
    assert (work/'input.sha').read_text()==digest(path)+':'+digest(source)
    views=plan()
    assert read(path)==views
    selected=read(export.with_suffix('.sources.json'))
    records=[]
    files=[]
    for i,(name,_) in enumerate(groups):
        shots=views[i*3:i*3+3]
        files.append(assembly_for(i,shots))
        for s in shots:
            entry=library[s['clip']]
            take=entry['source']
            records.append(dict(gun=name,start=i*count,track=s['clip'],playback=s['speed'],
                 camera=take,sourceSHA256=selected['films'][take]['film'],gameFrames=entry['frames']))
    listing=work/'assembly.txt'
    listing.write_text(''.join(f"file '{p.name}'\n" for p in files))
    movie=DEST/'Weapons.mp4'
    sp.run(['ffmpeg','-v','error','-y','-f','concat','-safe','1','-i',listing,'-c','copy','-movflags','+faststart',movie],check=True)
    params=json.loads(sp.check_output(['ffprobe','-v','error','-select_streams','v:0',
        '-show_entries','stream=width,height,avg_frame_rate,nb_frames','-of','json',movie]))['streams'][0]
    assert (params['width'],params['height'],params['avg_frame_rate'],int(params['nb_frames']))==(1920,1080,'60/1',count*5)
    result=dict(actor='Flicker Fiddle',rosterKey='guest_fiddle',rigSHA256=digest(source),
                frames=count*len(groups),fps=fps,movieSHA256=digest(movie),
                method='Three simultaneous, independently sampled Unreal views per gun. One reload, five cycles of the running carry and one recoil. Each is retimed to three seconds. All 51 motion tracks and rest bones match the original 480p study.',
                shots=records)
    (DEST/'Weapons.json').write_text(json.dumps(result,indent=2,allow_nan=False)+'\n')
    print(movie,'verified',result['frames'],'frames')

if __name__=="__main__":
    if '--trim' in sys.argv:run(True)
    elif '--render' in sys.argv:run()
    else:assemble()
