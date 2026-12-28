"""Capture the six Motion Lab surfaces and check the rendered pose against the gameplay probe."""
import argparse,csv,hashlib,json,math,os,shutil,subprocess,sys
from pathlib import Path

from roster import expected_cast
from gallery import ROOT,PROOF,REPORTS,INK,GEAR,LEADS,read
from practice import PANELS,require

HERE=Path(__file__).resolve().parent
SAVED=ROOT/'Saved'
SCRATCH=SAVED/'QA'/'Practice'
STUDIO=PROOF/'Studio'/'Practice'
FPS=60
SECONDS=12
FRAMES=SECONDS*FPS
POINTS='aimX aimY tipX tipY markX markY handX handY ax ay bx by cx cy dx dy'.split()
GRADES=['Straight ahead at 90 cm','In close at 38 cm','Turned 34° at 90 cm','Up 24° at 132 cm',
        'Down 31° at 132 cm','Underfoot at 65 cm']
SHAPES=dict(biped='Biped',quadruped='Four legs',ray='Wings',hover='Hover',radial='Eight arms',
            crawler='Crawler',serpent='Serpent')


def roster():
    data={r['id']:(r['name'],LEADS[r['id']])for r in read(ROOT/'Art/Briefs/cast.json')}
    for line in (GEAR/'Samples.pnt').read_text().splitlines():
        if line:
            key,name,role,_=line.split('\t')
            data[key]=(name,role)
    cast={}
    for key,(name,role) in data.items():
        main=key in LEADS
        for k in ([key,key+'_meshy'] if main else [key]):
            take=read(REPORTS/'Mallet'/(k+'.json'))
            assert (INK/(k+'.png')).is_file() and (GEAR/(k+'.pns')).is_file()
            cast[k]=dict(name=name,role=role,shape=SHAPES[take['rig']],base=key,
                         source='Meshy' if k!=key else 'TRELLIS.2',main=main)
    assert set(cast)==expected_cast()
    return cast


def shot(key,surface):
    guest=key.startswith('guest_')
    ext=key.endswith('_meshy')
    view='clean'+('meshy' if ext else '' if guest else 'local')+'_mark'+str(surface)
    yaw=[0,62,53,79,64,67,54][surface]
    pitch=[0,11,14,11,8,16,20][surface]
    zoom=1.04
    return dict(actor=key.removesuffix('_meshy'),clip='swing',view=view,at=0.,gun=0,count=FRAMES,
                angle=yaw,pitch=pitch,zoom=zoom,warmup=5)


def cue(key,station):
    return f'{key}_{station}'


def digest(path):
    with path.open('rb') as inp:return hashlib.file_digest(inp,'sha256').hexdigest()


def capture(tag,keys,mode):
    dest=SAVED/'Plates'/tag
    dest.mkdir(parents=True,exist_ok=True)
    plan=[]
    cuts=[]
    for k in keys:
        for station in range(1,7):
            sample=shot(k,station)
            if mode=='scout':
                # Catch the highest point of each backswing, both still
                # impacts and the strike while crossing at full speed.
                for i,at in enumerate((.415,.5723333,1.348,1.5003333,3.165,3.3563333,4.2843333,8.9243333)):
                    plan.append(dict(sample,count=1,at=at,warmup=0 if i else 4))
            else:plan.append(sample)
            cuts.append([k,station])
    plan[0]['warmup']=53
    target=dest/'plan.json'
    target.write_text(json.dumps(plan,indent=2)+'\n')
    movie=dest/'replay.mp4'
    sight=dest/'sight.csv'
    if sight.exists():sight.unlink()
    env=dict(os.environ,NIGHT_WIDTH='1920',NIGHT_HEIGHT='1080',NIGHT_CRF='16' if mode=='capture' else '18')
    subprocess.run([sys.executable,'-B','-u','Tools/plates.py',tag,'--plan',target,'--out',movie,
                    '--pipe','--cuts',str(FRAMES)],cwd=ROOT,env=env,check=True)
    count=sum(s['count']for s in plan)
    rows=csv.DictReader(sight.open())
    last=-1
    for idx,row in enumerate(rows):
        key,station=cuts[idx//(FRAMES if mode=='capture' else 8)]
        assert (int(row['frame']),row['actor'],int(row['surface']))==(idx,key,station),(idx,row)
        last=idx
    assert last+1==count,(last,count)
    (dest/'cuts.json').write_text(json.dumps(dict(plan=digest(target),sight=digest(sight),movie=digest(movie),
                                                mode=mode,clips=cuts,frames=count),indent=2)+'\n')
    return dest


def footage(file,frames):
    raw=subprocess.check_output(['ffprobe','-v','error','-show_streams','-of','json',file])
    streams=json.loads(raw)['streams']
    assert len(streams)==1
    v=streams[0]
    assert (v['codec_name'],v['width'],v['height'],v['r_frame_rate'])==('h264',1920,1080,'60/1')
    assert int(v['nb_frames'])==frames and abs(float(v['duration'])-frames/FPS)<.001
    assert abs(float(v['start_time']))<.001,file


def read_capture(tag):
    dest=SAVED/'Plates'/tag
    cert=read(dest/'cuts.json')
    assert cert['mode']=='capture'
    assert cert['plan']==digest(dest/'plan.json') and cert['sight']==digest(dest/'sight.csv')
    assert cert['movie']==digest(dest/'replay.mp4')
    footage(dest/'replay.mp4',cert['frames'])
    return dest,cert


def split(dest,cert):
    files=dest/'segments'
    files.mkdir(exist_ok=True)
    # Encode once. All boundaries must fall on an independently decodable
    # frame, verified again after resetting timestamps for local playback.
    # Preserve the negative decode lead of the first B-frames. Otherwise
    # the first segment's display timestamps start two frames late.
    subprocess.run(['ffmpeg','-v','error','-y','-i',dest/'replay.mp4','-map','0:v','-c','copy',
                    '-avoid_negative_ts','disabled','-f','segment','-segment_frames',','.join(str(i) for i in range(FRAMES,cert['frames'],FRAMES)),
                    '-reset_timestamps','1','-segment_format','mp4','-segment_format_options','movflags=+faststart:use_editlist=1',
                    files/'%04d.mp4'],check=True)
    for i in range(len(cert['clips'])):
        src=files/f'{i:04d}.mp4'
        footage(src,FRAMES)
    return files


def audit(tag,probe,write=False,actors=None):
    # On a partial recapture a reel can mix superseded and current takes.
    # Still verify the entire container and all frame identities in order.
    proof_hash=digest(SAVED/(probe+'.csv'))
    rows=list(csv.DictReader((SAVED/(probe+'.csv')).open()))
    moments={(r['skin'],int(r['station']),int(r['stroke'])):r for r in rows}
    poses={}
    with (SAVED/(probe+'-poses.csv')).open() as f:
        for r in csv.DictReader(f):
            idx=(r['skin'],int(r['station']),int(r['tick']))
            poses[idx]=[float(r[p])for p in ('phase','gap','offset')]
    dest,cert=read_capture(tag)
    plan=read(dest/'plan.json')
    clips=cert['clips']
    assert len(clips)==len(plan) and FRAMES*len(clips)==cert['frames']
    actors=set(actors or (k for k,_ in clips))
    assert actors and actors<={k for k,_ in clips}
    files=split(dest,cert)
    if write:STUDIO.mkdir(exist_ok=True,parents=True)
    with (dest/'sight.csv').open() as data:
        samples=csv.DictReader(data)
        receipts={}
        for i,(k,surface) in enumerate(clips):
            title=cue(k,surface)
            worst=0.
            off=[]
            sight=[]
            impacts=[]
            for tick in range(FRAMES):
                row=next(samples)
                assert (int(row['frame']),row['actor'],int(row['surface']))==(i*FRAMES+tick,k,surface)
                assert abs(float(row['time'])-tick/FPS)<.00001
                if k not in actors:continue
                current=[float(row[a])for a in ('phase','gap','offset')]
                expected=poses[k,surface,tick]
                drift=max(abs(a-b)for a,b in zip(current,expected))
                assert drift<.035,(k,surface,tick,current,expected)
                worst=max(worst,drift)
                phase,gap,offset=current
                stroke=int(row['stroke'])
                along,up=[float(row[p])for p in ('u','v')]
                assert abs(math.hypot(along,up)-offset)<.015
                coords=[round(float(row[p])*4)for p in POINTS]
                assert all(abs(x/4)<6000 for x in coords)
                if not (2<=coords[2]/4<=1598 and 2<=coords[3]/4<=898):off.append(tick)
                if .2<=phase<=.8:
                    assert gap>=-.5,(title,tick,gap)
                sight.append([round(gap*1000),round(along*10),round(up*10)]+coords)
                if len(impacts)==stroke and phase>=26./60.:
                    event=moments[k,surface,stroke]
                    assert abs(gap)<=.5 and abs(float(event['frame_gap_cm'])-gap)<.035
                    assert abs(tick-math.ceil(float(event['at'])*FPS))<=1
                    impacts.append(tick)
            if k not in actors:continue
            assert len(impacts)==12
            if off:print('Tool outside camera',title,len(off),'frames',off[:4])
            cuts=files/f'{i:04d}.mp4'
            script='window.showTake('+json.dumps(title)+','+json.dumps(sight,separators=(',',':'))+');\n'
            info=dict(key=k,station=surface,checks=impacts,frames=len(sight),probe_rows=proof_hash,projection=hashlib.sha256(script.encode()).hexdigest(),
                      movie=digest(cuts),camera=plan[i],offscreen=off,delta=round(worst,6))
            assert title not in receipts
            receipts[title]=info
            if write:
                assert not off,(title,off[:5])
                shutil.copyfile(cuts,STUDIO/(title+'.mp4'))
                (STUDIO/(title+'.js')).write_text(script)
                (STUDIO/(title+'.json')).write_text(json.dumps(info,indent=2)+'\n')
        assert next(samples,None) is None
        print(tag,len(receipts),'tapes',len(receipts)*FRAMES,'frames',
              'worst mismatch',max(r['delta']for r in receipts.values()),'outside',sum(len(r['offscreen'])for r in receipts.values()))


def publish(keys,preview=False):
    roster_data=roster()
    casts={k:roster_data[k]for k in keys}
    directory=SCRATCH/'Player' if preview else PROOF
    directory.mkdir(parents=True,exist_ok=True)
    clips={}
    for key,data in casts.items():
        for n,name in enumerate(PANELS,1):
            group=cue(key,n)
            capture=read(STUDIO/(group+'.json'))
            assert (capture['key'],capture['station'])==(key,n)
            assert capture['frames']==FRAMES and not capture['offscreen'] and capture['delta']<.035
            assert capture['movie']==digest(STUDIO/(group+'.mp4'))
            assert capture['projection']==digest(STUDIO/(group+'.js'))
            times=capture['checks']
            assert len(times)==12 and sorted(set(times))==times
            if 'hits' in data:assert data['hits']==times
            data['hits']=times
            clips[group]=capture
    root=Path(os.path.relpath(ROOT,directory))
    if not preview:
        assert casts==roster_data
        tests=read(REPORTS/'Practice.json')
        assert tests['actors']==len(casts) and tests['summary']['swings']==12*len(clips)
        assert not any(tests['summary'][k]for k in ('misses','through','slid'))
        assert all(c['probe_rows']==tests['rows_sha256'] for c in clips.values()),'Re-audit clips against the published exercise'
        shared=REPORTS/'Practice'
        shared_record=dict(clips=clips,assets=len(casts),frames=FRAMES*len(clips),swings=12*len(clips),
                           probe=tests['rows_sha256'],fps=FPS)
        shared.with_name('PracticeReels.json').write_text(json.dumps(shared_record,indent=2)+'\n')
    info=dict(cast=casts,moving=[i for i in range(12) if 2.61<.23+i*.928+.79*26/60<5.535],panels=PANELS,grades=GRADES,rate=FPS,count=FRAMES,
              prefix=Path(os.path.relpath(PROOF,directory)).as_posix()+'/')
    source=(HERE/'practice.html').read_text()
    source=source.replace('%%DATA%%',json.dumps(info,separators=(',',':')).replace('<',r'\u003c'))
    source=source.replace('%%ROOT%%',root.as_posix()).replace('%%PROOF%%',info['prefix'])
    assert '%%' not in source
    page=directory/'Practice.html'
    page.write_text(source)
    print(page,len(casts),'actors',len(clips),'takes')


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('action',choices=['scout','capture','audit','publish','preview'])
    p.add_argument('tag')
    p.add_argument('--probe')
    p.add_argument('--save',action='store_true')
    p.add_argument('actors',nargs='*')
    args=p.parse_args()
    assert args.tag.isascii() and args.tag.replace('_','').isalnum()
    cast=roster()
    keys=args.actors or list(cast)
    assert len(set(keys))==len(keys) and set(keys)<=cast.keys()
    if args.action in ('publish','preview'):
        publish(keys,args.action=='preview')
        return
    if args.action!='audit':capture(args.tag,keys,args.action)
    if args.action=='audit' and not args.probe:p.error('audit needs --probe')
    if args.action!='scout' and args.probe:audit(args.tag,args.probe,args.save,args.actors)


if __name__=='__main__':main()
