"""Audit full Unreal hill transits and publish synchronized playable recordings."""
from pathlib import Path
import argparse,csv,json,subprocess,re,math
import numpy as np

BASE=Path(__file__).resolve().parents[2]
SAVE=BASE/'Saved'
PROOF=BASE/'Proof'
NAMES=['Tea Terraces','Snowcap Ridge','Blossom Wood','Maple Vale','Saffron Dunes','Goldwind Downs','Mirror Flats','Moonlit Marsh']
def load(p):
    with p.open() as f:return list(csv.DictReader(f))

def run(folder,key,drive,plan,fps,movie=False):
    src=SAVE/'Shots'/folder/(('travel' if movie else key)+'.csv')
    a=np.genfromtxt(src,names=True,delimiter=',')
    n=len(a)-1
    assert n>0 and np.array_equal(a['frame'],np.arange(n+1))
    assert np.max(abs(a['seconds']-a['frame']/fps))<.003,src
    reach=float(plan['sustained_cm'])+1750.
    start=('ex','ey') if drive else ('x','y')
    assert math.dist((a['x'][0],a['y'][0]),[float(plan[k]) for k in start])<25,src
    assert a['station'][-1]>=reach and np.max(a['fall'])==0,src
    press=np.flatnonzero((a['motor']>.1) if drive else (a['slide']>=0))
    assert len(press)>fps and np.all(np.diff(press)==1),src
    i,j=press[0],press[-1]
    if drive:
        assert np.min(a['integrity'])==460 and j==n and i<fps,src
        assert np.min(a['motor'][a['seconds']>1.2])>175,src
        velocity=a['motor']
    else:
        # The initial sprint ends after 5.48 m. The measured fall line
        # begins at 6.25 m. Allow two metres for the collision surface
        # to diverge from the analytic slope at the toe of the hill.
        assert 530<=a['station'][i]<660 and a['station'][j]>=reach-1325.,src
        assert np.min(a['speed'][press])>155 and a['station'][j]-a['station'][i]>1500.,src
        assert j<n or a['grade'][-1]<.185,src
        velocity=a['speed']
    data=dict(frames=n,seconds=round(float(a['seconds'][-1]),3),start=int(i),end=int(j),
              distance=round(float(a['station'][j]-a['station'][i])*.01,2),
              time=round(len(press)/fps,3),top=round(float(np.max(velocity))*.036,1),
              grade=round(float(np.degrees(np.arctan(np.max(abs(a['grade']))))),1))
    if movie:
        assert key in (SAVE/(folder+'.log')).read_text()
        data.update(fps=fps,samples=np.round(np.column_stack((a['station']*.01,a['z']*.01,
                    velocity*.036,np.degrees(np.arctan(a['grade'])*(-1 if drive else 1)))),2).tolist())
    return data

def encode(tag,info,out,crf=16,lead=None):
    rate=info['fps']
    n=info['frames']
    stamp=re.search('Night mixer finished '+tag+r' at ([\d.]+)s',(SAVE/(tag+'.log')).read_text())
    first=(round(rate*float(stamp[1]))-n-1)/rate
    if lead is None:
        assert abs(first-1.5)<.055
        lead=first
    else:
        assert abs(first-lead)<2./rate
    t=n/rate
    track=SAVE/'BouncedWavFiles'/(tag+'.wav')
    volume=subprocess.run(['ffmpeg','-i',track,'-af','volumedetect','-f','null','-'],capture_output=True,text=True,check=True)
    gain=min(17.5,-2.-float(re.search(r'max_volume: ([-\d.]+)',volume.stderr)[1]))
    filt=f'atrim=start={lead:.6f},asetpts=PTS-STARTPTS,volume={gain}dB,afade=t=in:d=.055,afade=t=out:st={t-.18:.5f}:d=.17'.replace('d=.','d=0.')
    tmp=out.with_suffix('.draft.mp4')
    subprocess.run(['ffmpeg','-nostdin','-v','error','-y','-threads','4','-framerate',str(rate),'-i',
        SAVE/'Shots'/tag/'f%06d.png','-i',track,'-map','0:v','-map','1:a','-af',filt,'-t',f'{t:.6f}',
        '-c:v','libx264','-threads','4','-pix_fmt','yuv420p','-g',str(rate),'-crf',str(crf),
        '-preset','fast','-c:a','aac','-b:a','192k','-movflags','+faststart',tmp],check=True)
    streams=json.loads(subprocess.check_output(['ffprobe','-v','error','-show_streams','-of','json',tmp]))['streams']
    assert len(streams)==2 and all(abs(float(q['duration'])-t)<.05 for q in streams) and int(streams[0]['nb_frames'])==n
    tmp.replace(out)
    subprocess.run(['ffmpeg','-nostdin','-y','-v','error','-ss',str(t*.43),'-i',out,'-frames:v','1',
                    '-q:v','2',out.with_suffix('.jpg')],check=True)

def main():
    cmd=argparse.ArgumentParser(description=__doc__)
    cmd.add_argument('up');cmd.add_argument('down');cmd.add_argument('--fps',type=int,default=60)
    cmd.add_argument('--films',nargs=2,metavar=('UP','DOWN'))
    cmd.add_argument('--key',default='peak100')
    cmd.add_argument('--publish',action='store_true')
    cmd.add_argument('--encode',action='store_true')
    cmd.add_argument('--plan',default='hills')
    args=cmd.parse_args()
    groups={};films=[]
    plans=load(SAVE/'Views'/(args.plan+'.csv'))
    for q in plans:
        key=q['key']
        assert key not in groups
        groups[key]=dict(region=NAMES[int(key[4])],span=round(.01*float(q['sustained_cm'])+17.5,2),
                         rise=round((float(q['z'])-float(q['ez']))*.01,2),
                         xy=[round(float(q[k])) for k in ('x','y','ex','ey')])
        for src,drive in [(args.up,True),(args.down,False)]:
            groups[key]['up' if drive else 'down']=run(src,key,drive,q,args.fps)
    assert len(set(g['region'] for g in groups.values()))==8
    print(len(groups),'paired slopes',sum(v[k]['frames']for v in groups.values() for k in ('up','down')),'frames',
          round(sum(v['span']for v in groups.values())*.002,2),'km')
    if not args.publish:return
    report=PROOF/'Validation/Island/Hills.json'
    out=PROOF/'Hills'
    out.mkdir(exist_ok=True)
    data=dict(hills=groups,rate=args.fps,key=args.key,films=films)
    if args.films:
        q=next(plan for plan in plans if plan['key']==args.key)
        for tag,drive in zip(args.films,(True,False)):
            name='Climb' if drive else 'Slide'
            stats=run(tag,args.key,drive,q,30,True)
            if args.encode:encode(tag,stats,out/(name+'.mp4'))
            assert (out/(name+'.mp4')).exists()
            films.append(dict(file=name,**stats))
    else:
        before=json.loads(report.read_text())
        assert before['key']==args.key
        data['films']=before['films']
    publish_page(data)


def publish_page(data):
    report=PROOF/'Validation/Island/Hills.json'
    runs=report.with_name('Approaches.json')
    if runs.is_file():
        result=json.loads(runs.read_text())
        data['starts']={name:result[name] for name in ('all','entry','rate')}
    trip=report.with_name('SnowRun.json')
    if trip.is_file():
        data['films']=data['films'][:2]+[json.loads(trip.read_text())['recording']]
    page=Path(__file__).with_suffix('.html').read_text().replace('__DATA__',json.dumps(data,separators=(',',':')))
    report.write_text(json.dumps(data,indent=1)+'\n')
    (PROOF/'Hills.html').write_text(page)
    print(report)

if __name__=='__main__':main()
