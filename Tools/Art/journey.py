"""Build a local field replay from an actual Unreal take and match receipt.

The map, chapter bar and optional summary edit refer to source frames. No
simulation is re-run to infer where a player was or who won. Match times
come from the frame counter (the test clock accumulates float drift).
"""
import argparse
from collections import Counter
import hashlib
import json
import math
from pathlib import Path
import re
import subprocess

import numpy as np
from shoreline import atlas, ROOT, CELL, HALF
from island import FIELDS

HERE=Path(__file__).resolve().parent
PROOF=ROOT/'Proof'
SAVED=ROOT/'Saved'
WIDTH=HALF*200
STAMP=r'\[\s*(\d{1,3})\]LogTemp: Display: Night '
SECOND=re.compile(STAMP+r'exercise skipper (\d+)s phase (\d+) dt [\d.]+ roster \d+ alive (\d+) position (-?\d+) (-?\d+) (-?\d+) hp (\d+) gliding (\d+)')
QUARTER=re.compile(STAMP+r'journey ([\d.]+) ((?:-?\d+ ){17}-?\d+)\s*$')
MARKER=re.compile(STAMP+r'marker ([\d.]+) (\w+)')
NUM=['One','Two','Three','Four','Five','Six','Seven','Eight','Nine','Ten','Eleven','Twelve','Thirteen','Fourteen','Fifteen']


def digest(p):
    with p.open('rb') as f:
        h=hashlib.sha256()
        while part:=f.read(1<<20):h.update(part)
    return h.hexdigest()


def video_info(path):
    return json.loads(subprocess.check_output(['ffprobe','-loglevel','error','-show_streams','-of','json',path]))['streams']


def put(p,data):
    p.parent.mkdir(exist_ok=True,parents=True)
    p.write_text(json.dumps(data,ensure_ascii=False,indent=2)+'\n')


def read(path):
    return json.loads(path.read_bytes())


def find_frame(rate,stamp,clock):
    predicted=clock*rate
    frame=int(stamp)+1000*round((predicted-int(stamp))/1000.)
    assert frame>=0 and abs(frame-predicted)<rate*.65,(frame,clock)
    return frame


def telemetry(path,rate):
    seconds=[]
    quarter=[]
    marks={}
    for line in path.open(errors='replace'):
        if m:=MARKER.search(line):
            marks[m[3]]=find_frame(rate,m[1],float(m[2]))
        elif m:=SECOND.search(line):
            tick,sec,phase,alive,x,y,z,hp,air=map(int,m.groups())
            if phase not in (3,4) or not hp:continue
            frame=find_frame(rate,tick,sec-1)
            seconds.append([frame,x,y,z,hp,alive,air])
        elif m:=QUARTER.search(line):
            frame=find_frame(rate,m[1],float(m[2]))
            x,y,z,hp,shield,n,k,air,g,ammo,tool,tide,a,b,r,c,d,goal=map(int,m[3].split())
            if hp:quarter.append([frame,x,y,z,hp,n,air,shield,k,g,ammo,tool,tide,a,b,r,c,d,goal])
    track=quarter or seconds
    assert len(track)>2
    gap=rate/(4 if quarter else 1)
    # Sampling begins on spawn, which can be partway through a period.
    assert 0<track[1][0]-track[0][0]<=gap+2
    assert max(abs(y[0]-x[0]-gap) for x,y in zip(track[1:],track[2:]))<=2
    return track,marks


def climate(tiles,x_cm,y_cm):
    # Mirror NightAtlas::FLookup. Every square is split SW to NE, so
    # interpolation crosses exactly the same diagonal as ground contact.
    size=len(tiles)-1
    u=min(size,max(0,(x_cm*.01+HALF)/CELL))
    v=min(size,max(0,(y_cm*.01+HALF)/CELL))
    i,j=min(int(u),size-1),min(int(v),size-1)
    dx,dy=u-i,v-j
    p=tiles[j,i]
    q=tiles[j,i+1] if dx>dy else tiles[j+1,i]
    r=tiles[j+1,i+1]
    w=p*(1.-max(dx,dy))+q*abs(dx-dy)+r*min(dx,dy)
    return w/max(1.,w.sum())


def survey(track,rate):
    _,land=atlas(ROOT/'Content/Archipelago/Lantern.pni')
    last=None
    road=0.
    fly=0.
    waits=[]
    stopped=None
    boundary=[]
    blends=[]
    segments=[]
    region=None
    interval=None
    areas=Counter()
    path=[]
    moving=[]
    for raw in track:
        frame,x,y,z,hp,n,drop,*detail=raw
        if last:
            step=math.hypot(x-last[1],y-last[2])*.01
            dt=(frame-last[0])/rate
            if last[6]:fly+=step
            else:
                road+=step
                moving.append(step/dt)
                if step<dt*.1:
                    if stopped is None:stopped=last[0]
                elif stopped is not None:
                    if last[0]-stopped>=6*rate:waits.append([stopped,last[0]])
                    stopped=None
            assert step<dt*(29 if last[6] else 14)+2,(step,dt,raw)
        w=climate(land['w'],x,y)
        dominant=int(w.argmax())
        # Keep the place name stable if two weights are nearly tied.
        # This has no effect on the exact weights displayed on the bar.
        if region is None or drop or w[dominant]-w[region]>.03:region=dominant
        field=region
        blends.append(w.round(5).tolist())
        if not drop and max(w)<.55:
            pair=sorted(map(int,w.argsort()[-2:]))
            if interval is None or pair!=interval[2:]:
                interval=[frame,frame,*pair]
                segments.append(interval)
            interval[1]=frame
        else:interval=None
        if not drop:
            areas[field]+=1
            if not boundary or field!=boundary[-1][1]:
                boundary.append([frame,field])
        # x points north on the illustrated chart. Keep source centimetres
        # in the validation file so a plotted position is reproducible.
        path.append([frame,x,y,hp,n,drop,field,round(road),*detail])
        last=raw
    if stopped is not None and last[0]-stopped>=6*rate:waits.append([stopped,last[0]])
    return dict(path=path,biomes=list(areas.keys()),borders=boundary,blends=blends,
                crossings=[s for s in segments if s[1]-s[0]>=rate*3],waits=waits,run=round(road),
                glide=round(fly),wait=round(sum(b-a for a,b in waits)/rate,1),medianMps=round(float(np.median(moving)),2))


def combat(marks,route):
    # The game can resolve the last shot and leave the play phase on
    # the same tick. Use the score samples only when a marker is absent.
    kills={int(k.split('_')[-1]):v for k,v in marks.items() if k.startswith('Elimination_')}
    for a,b in zip(route['path'],route['path'][1:]):
        if len(b)>9 and a[9]<b[9]:kills.setdefault(b[9],b[0])
    return sorted(kills.items())


def landmarks(marks,route,rate,frames,score=None):
    path=route['path']
    items=[]
    def add(frame,label,kind,space=0):
        if frame is None:return
        f=max(0,min(frames-1,int(frame)))
        if not any(abs(i['frame']-f)<=space*rate for i in items):
            items.append(dict(frame=f,label=label,kind=kind))
    add(0,'The trial','locker')
    add(marks.get('Sky',path[0][0])-rate,'Above the island','glide')
    if 'Land' in marks:
        add(marks['Land']-rate,'Touchdown','drop')
    if 'FirstChest' in marks:
        add(marks['FirstChest']-rate*2,'First chest','loot')
    for number,f in combat(marks,route):
        label='Elimination '+str(number)
        if score==number+1 and 0<=marks.get('Report',0)-f<rate*3:
            label='Final two eliminations'
        add(f-4*rate,label,'duel')
    if 'Report' in marks:
        # The last fight often ends the round on the damage frame, before
        # the in-play camera can issue another elimination marker.
        add(marks['Report']-5*rate,'Closing seconds','final',3)
        late=marks.get('Result',0)-marks['Report']>9*rate
        add(marks['Report']-.51*rate,'Placement' if late else 'Match result','rank')
        if late:add(marks['Result']-rate,'Match result','rank')
    for a,b in zip(path,path[1:]):
        if a[4]>b[4] and b[4] in (2,3,5,8):
            add(b[0],NUM[b[4]-1]+' left','last',8)
    for k,(f,i) in enumerate(route['borders']):
        nxt=route['borders'][k+1][0] if k+1<len(route['borders']) else frames
        if k and nxt-f>rate*5:add(f,FIELDS[i],'land',8)
    if len(path[0])>10:
        for start,end,i,j in sorted(route['crossings'],key=lambda r:r[1]-r[0],reverse=True):
            if not any(q['kind']=='blend' for q in items):
                add((start+end)/2,'On the boundary','blend',7)
        swings=0
        for a,b in zip(path,path[1:]):
            if not a[12] and b[12] and swings<3:
                length=len(items)
                add(b[0]-rate,'Tidebreaker'+(' · '+str(swings+1) if swings else ''),'swing',4)
                swings+=int(len(items)>length)
        for a,b in zip(path,path[1:]):
            if a[13]<b[13]:add(b[0],'Tide '+str(b[13]),'zone',15)
    for a,b in route['waits']:
        alive=next((row[4] for row in path if row[0]>=b),0)
        if b-a>rate*41 and alive>0:add(b-rate,'Moving · '+str(alive)+' left','run',13)
    return sorted(items,key=lambda x:x['frame'])


def short_list(marks,route,rate,frames):
    # Non-overlapping source intervals. Keep the original time scale and
    # audio. Individual fights get enough lead time to show the approach.
    plan=[]
    def piece(start,end):
        first=max(0,round(start*rate))
        last=min(frames,round(end*rate))
        if last-first>=rate:plan.append((first,last))
    if 'Menu' in marks:piece(.32,marks['Menu']/rate+.94)
    if 'Sky' in marks:piece(marks['Sky']/rate-.8,marks['Sky']/rate+5.75)
    if 'Land' in marks:piece(marks['Land']/rate-2.3,marks['Land']/rate+3.6)
    if 'FirstChest' in marks:piece(marks['FirstChest']/rate-3.4,marks['FirstChest']/rate+3.25)
    for number,f in combat(marks,route):piece(f/rate-5.1,f/rate+2.55)
    cuts=0
    for i,(frame,k) in enumerate(route['borders'][1:],1):
        next_frame=route['borders'][i+1][0] if i+1<len(route['borders']) else frames
        if len(route['path'][0])>8 and next_frame-frame<rate*18:continue
        piece(frame/rate-2.5,frame/rate+3.3)
        cuts+=1
        if cuts==3:break
    if len(route['path'][0])>8 and route['crossings']:
        # Show the two longest approaches to different blended areas,
        # then a second tool sequence away from the first building.
        for start,end,i,j in sorted(route['crossings'],key=lambda r:r[1]-r[0],reverse=True)[:2]:
            mid=.5*(start+end)/rate
            piece(mid-3.2,mid+3.2)
        tools=[b[0] for a,b in zip(route['path'],route['path'][1:]) if not a[12] and b[12]]
        if len(tools)>1:piece(tools[-1]/rate-1.67,tools[-1]/rate+3.26)
    for a,b in zip(route['path'],route['path'][1:]):
        if len(a)>12 and not a[12] and b[12]:
            piece(b[0]/rate-1.6,b[0]/rate+4.1)
            break
    end=marks.get('Report',frames-4*rate)
    # A runner-up may watch the last two competitors for a while. Keep
    # their approach and the decision, and leave the wait in the full take.
    decision=marks.get('Result',end)
    if decision-end>9*rate:
        piece(end/rate-4.75,end/rate+2.6)
        piece(decision/rate-1.8,frames/rate)
    else:piece(end/rate-4.75,frames/rate)
    spans=[]
    for a,b in sorted(plan):
        if spans and a<spans[-1][1]+rate:spans[-1][1]=max(spans[-1][1],b)
        else:spans.append([a,b])
    return spans


def export_short(src,dest,spans,rate):
    args=['ffmpeg','-y','-nostdin','-v','error']
    chain=[]
    for k,(a,b) in enumerate(spans):
        length=(b-a)/rate
        args+=['-ss',f'{a/rate:.8f}','-t',f'{length+.125:.8f}','-threads','2','-i',str(src)]
        chain.append(f'[{k}:v]trim=end_frame={b-a},setpts=PTS-STARTPTS[v{k}]')
        chain.append(f'[{k}:a]atrim=duration={length:.9f},asetpts=PTS-STARTPTS,afade=t=in:d=0.045,afade=t=out:st={length-.085:.9f}:d=0.075[a{k}]')
    chain.append(''.join(f'[v{k}][a{k}]' for k in range(len(spans)))+f'concat=n={len(spans)}:v=1:a=1[v][a]')
    args+=['-filter_complex_threads','2','-filter_complex',';'.join(chain),'-map','[v]','-map','[a]',
        '-c:v','libx264','-threads','7','-preset','fast','-crf','16','-pix_fmt','yuv420p','-r',str(rate),
        '-c:a','aac','-b:a','256k','-movflags','+faststart',str(dest)]
    subprocess.run(args,check=True)
    check_media(dest,sum(b-a for a,b in spans),rate)


def check_media(file,count,rate):
    video,audio=video_info(file)
    assert video['codec_name']=='h264' and (video['width'],video['height']) in ((1600,900),(1920,1080))
    assert int(video['nb_frames'])==count and abs(float(video['duration'])-count/rate)<.02
    assert audio['codec_name']=='aac' and audio['channels']==2 and abs(float(audio['duration'])-count/rate)<.08


def edition(explore,spike=False,encore=False):
    if encore:
        assert spike and explore
        return ('Encore','Encore','Encore')
    if spike:return ('Spike','Spike','Spike')
    return ('Outing','Outing','Outing') if explore else ('Match','Lantern','Journey')


def compile(args):
    assert re.fullmatch('[a-z0-9]{1,30}',args.tag)
    src=SAVED/'Plates'/args.tag
    receipt=read(src/'receipt.json')
    rate=receipt['rate']
    count=receipt['frames']
    assert rate==60 and receipt['tempo']==1
    assert receipt['kept']==(receipt['place']==1) and receipt['blended']!=receipt['kept']
    actors=read(SAVED/'QA'/args.cache/'study.json')
    log=src/'take.log'
    raw=log.read_text(errors='replace')
    assert '-NightCache='+args.cache in raw and '-NightSandbox' in raw
    assert 'Dressed '+receipt['skin']+' with ' in raw and 'Trial settled '+receipt['skin']+' rank ' in raw
    assert actors['bundle']==digest(SAVED/'QA'/args.cache/'Skins'/(receipt['skin']+'.pns'))
    if args.spike:
        trial=read(PROOF/'Validation/Timing/SpikeCap/Motion.json')
        assert trial['actor']==receipt['skin'] and actors['title']==trial['title']
        assert actors['bundle']==trial['selected']['trial']['bundle']
        assert trial['count']==42 and trial['selected']['trial']['tracks']==51
    check_media(src/'match.mp4',count,rate)
    track,marks=telemetry(log,rate)
    deployed=re.findall(r'Night deployed with (\w+) \((\d+) in match\)',raw)
    assert len(deployed)==1 and deployed[0][0]==receipt['skin']
    field=int(deployed[0][1])
    if args.spike:assert field==100
    assert field==max(x[5] for x in track) and field>1 and max(marks.values())<count
    if 'FirstChest' in marks:
        assert marks['Land']<=marks['FirstChest']<marks['Report']
    assert {'Sky','Land','Report'}.issubset(marks)
    route=survey(track,rate)
    stops=landmarks(marks,route,rate,count,receipt['score'])
    edit=short_list(marks,route,rate,count)
    out=src/'Show'
    out.mkdir(exist_ok=True)
    movie=out/'Match.mp4'
    # Keep the original sound effects, ambience and music at the same
    # relative volume. Apply one fixed gain to the complete mixer bounce.
    gain=args.gain
    if not args.reuse:
        wave=SAVED/'BouncedWavFiles'/(args.tag+'.wav')
        subprocess.run(['ffmpeg','-hide_banner','-loglevel','error','-nostdin','-y','-i',str(src/'raw.mp4'),'-i',str(wave),
            '-map','0:v','-map','1:a','-af',f'volume={gain:.2f}dB,afade=t=in:d=0.14,afade=t=out:st={count/rate-.49:.5f}:d=0.45',
            '-c:v','copy','-c:a','aac','-b:a','256k','-movflags','+faststart',str(movie)],check=True)
    else:
        previous=read(out/'Journey.json')
        assert previous['gainDb']==gain and previous['tag']==args.tag
        assert previous['frames']==count and previous['sha']==digest(movie)
        edit=previous['spans']
    check_media(movie,count,rate)
    short=out/'Highlights.mp4'
    if not args.reuse:export_short(movie,short,edit,rate)
    check_media(short,sum(b-a for a,b in edit),rate)
    poster=out/'Start.jpg'
    picture=args.poster or (marks['Land']/rate+1.6)
    subprocess.run(['ffmpeg','-v','error','-y','-ss',str(picture),'-i',str(movie),'-frames:v','1','-q:v','2',str(poster)],check=True)
    data=dict(tag=args.tag,skin=actors['title'],prompt=actors['prompt'],bundle=actors['bundle'],
        field=field,catalogue=actors.get('catalogue'),
        gainDb=gain,rate=rate,frames=count,seconds=receipt['seconds'],mix=receipt['mix'],tempo=receipt['tempo'],
        place=receipt['place'],score=receipt['score'],kept=receipt['kept'],blended=receipt['blended'],
        seed=receipt['seed'],explore=receipt.get('explore',False),fields=FIELDS,width=WIDTH,
        markers=marks,chapters=stops,spans=edit,summaryFrames=sum(b-a for a,b in edit),
        sha=digest(movie),summarySha=digest(short),mapSha=digest(ROOT/'Content/Archipelago/Lantern.pni'),
        mediaBytes=movie.stat().st_size,**route)
    if args.spike:
        if args.encore:data.update(encore=True)
        data.update(spike=True,trial=trial['model'],sourceVideos=trial['count'],version=args.version)
    put(out/'Journey.json',data)
    page,folder,report=edition(data['explore'],data.get('spike'),data.get('encore'))
    template(out)
    print({k:data[k] for k in ('skin','frames','place','score','run','wait','biomes','borders','summaryFrames')})
    if args.publish:
        play=PROOF/'Play'/folder
        play.mkdir(parents=True,exist_ok=True)
        for s,target in [(movie,play/'Match.mp4'),(short,play/short.name),(poster,play/poster.name),
                         (out/'Journey.json',PROOF/'Validation'/(report+'.json')),(out/'Match.html',PROOF/(page+'.html'))]:
            if target.exists() and digest(s)==digest(target):continue
            temp=target.with_suffix('.pending')
            # Keep media and reports independent of the source directory.
            subprocess.run(['cp','-c',str(s),str(temp)],check=True)
            assert digest(temp)==digest(s)
            temp.replace(target)


def template(out):
    data=read(out/'Journey.json')
    brief={k:v for k,v in data.items() if k not in ('prompt','markers','sha','summarySha','mapSha','bundle')}
    markup=Path(__file__).with_suffix('.html').read_text().replace('/*JOURNEY*/',json.dumps(brief,ensure_ascii=False,separators=(',',':')).replace('<',r'\u003c'))
    page,folder,report=edition(data['explore'],data.get('spike'),data.get('encore'))
    other='Match' if data['explore'] else 'Outing'
    label='Watch the first round' if data['explore'] else 'Watch the roaming round'
    if data.get('spike'):
        other='Spike' if data.get('encore') else 'Encore'
        label='First round' if data.get('encore') else 'Second round'
    if alias:=data.get('catalogue'):
        assert re.fullmatch('[a-z0-9_]+',alias)
        base=PROOF/'Validation/Live'/alias
        key=read(base/'catalog.json')['shipped_as']
        assert re.fullmatch('[a-z0-9_]+',key) and (base/'portrait.png').is_file()
        markup=markup.replace('<!--PORTRAIT-->',f'Validation/Live/{alias}/portrait.png')
        markup=markup.replace('<!--POSE-->',f'Travel.html#{key}/sol/119')
    else:
        markup=markup.replace('<!--PORTRAIT-->','Studio/Crab/Edition3.png').replace('<!--POSE-->','Crab.html#7/3')
    link=f'<a href="{other}.html">{label} ↗</a>' if (PROOF/(other+'.html')).is_file() else ''
    markup=markup.replace('<!--OTHER-->',link).replace('Play/Lantern/',f'Play/{folder}/').replace('Validation/Journey.json',f'Validation/{report}.json')
    if data['explore']:
        markup=markup.replace('One life on Lantern Shoals','Across Lantern Shoals').replace('One life as ','On the move with ').replace('Field replay','Roaming replay')
        markup=markup.replace('The complete match includes travel and waiting inside the circle.','Follow the solid circle as the tide closes. The dashed circle shows where it will end up.')
    if data.get('spike'):
        number=2 if data.get('encore') else 1
        markup=(markup.replace('Across Lantern Shoals',f'Spike Cap · Solo 100 · Round {number}')
            .replace('On the move with ','').replace('Roaming replay',f'Solo 100 · fal trial {number}')
            .replace('The color bar shows',f"The {data['sourceVideos']} source videos were made in parallel on fal. Sabin fitted the motion to this TRELLIS.2 skin. Recorded in Unreal {data['version']}. The color bar shows")
            .replace('Local trial profile · Sabin motion capture','fal video · Sabin motion tracking')
            .replace('<nav class="meta"><a href="../Docs/Play.md">','<nav class="meta"><a href="Validation/Timing/SpikeCap/Runtime.mp4">Compare motion ↗</a><a href="../Docs/Play.md">'))
    if data.get('encore') and (PROOF/'Play/Encore/Roving.mp4').is_file():
        markup=markup.replace('<a href="Validation/Timing/SpikeCap/Runtime.mp4">Compare motion ↗</a>',
                              '<a href="Play/Encore/Roving.mp4">Third-person cut ↗</a><a href="Validation/Timing/SpikeCap/Runtime.mp4">Compare motion ↗</a>')
    (out/'Match.html').write_text(markup)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('tag')
    p.add_argument('--cache',default='reefa3')
    p.add_argument('--poster',type=float)
    p.add_argument('--gain',type=float,default=0.)
    p.add_argument('--reuse',action='store_true')
    p.add_argument('--publish',action='store_true')
    p.add_argument('--spike',action='store_true',help='Verify against the 42-film trial and publish separately.')
    p.add_argument('--version',choices=['0.3.18','0.3.19'],default='0.3.18')
    p.add_argument('--encore',action='store_true',help='Publish a second Solo replay without replacing the first match.')
    args=p.parse_args()
    if args.encore:args.spike=True
    compile(args)
