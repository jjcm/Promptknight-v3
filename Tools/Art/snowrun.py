"""One uncut practice run from the chalet door to the summit and back.

Use -NightExercise=practice -NightSandbox -NightSnowRun -NightSeed=17
-NightSkin=kiko -NightFly -NightHz=60 with a separate cache and output
name. The pilot sends only game controls after its single map visit.
"""
import argparse
import json
import re
import shutil
import numpy as np
from hills import SAVE,PROOF,publish_page
from workshop import pcm,cue_time

DEST=PROOF/'Validation/Island'


def trial(name):
    assert re.fullmatch('[a-z][a-z0-9_]+',name)
    log=(SAVE/(name+'.log')).read_text(errors='replace')
    rows=np.genfromtxt(SAVE/'Shots'/name/'drive.csv',delimiter=',',names=True)
    assert len(rows)>500 and 'Night snow run passed.' in log and 'Night snow run failed' not in log
    assert np.array_equal(rows['frame'],np.arange(len(rows)))
    rate=round(1/np.median(np.diff(rows['t'])))
    assert np.max(np.abs(np.diff(rows['t'])-1/rate))<.00001
    assert np.all(rows['hp']==460) and np.all(np.diff(rows['stage'])>=0)
    assert np.array_equal(np.unique(rows['stage']),np.arange(1,13))
    start=lambda cond:int(np.flatnonzero(cond)[0])
    stop=lambda cond:int(np.flatnonzero(cond)[-1])
    sit,up,brake,out,slide=[start(rows['stage']==i) for i in (6,7,8,9,11)]
    box=start(rows['open']==1)
    assert 0<box<sit<up<brake<out<slide and np.all(rows['open'][box:]==1)
    assert np.all((rows['seated'][sit:out]==1)) and sum(rows['seated'])==out-sit
    assert abs(rows['speed'][up])<1 and abs(rows['speed'][out])<1
    up=start((rows['stage']==7)&((rows['keys'].astype(int)&1)==1))
    gas=rows['keys'][up:brake].astype(int)&1
    assert gas.all() and np.min(rows['speed'][up+rate:brake])>200
    assert (rows['keys'][brake:out].astype(int)&8).all()
    assert np.flatnonzero(rows['keys'].astype(int)&32).tolist()==[slide]
    gliding=rows['slide']>=0
    begin,end=start(gliding),stop(gliding)
    assert 0<=begin-slide<=rate*.15 and np.all(gliding[begin:end+1])
    assert end-begin>10*rate and not np.any(rows['flight'][begin:end+1])
    assert rows['grade'][end]<.185 and end<len(rows)-rate
    # Horizontal metres exclude the capsule snapping to and from the driver's seat.
    def advance(prefix):
        return np.r_[0.,np.hypot(*[np.diff(rows[prefix+k]) for k in 'xy'])]
    drive=advance('car_')
    walk=advance('')
    seat=rows['seated']>0
    # Position is read before input and the seat flag immediately after input.
    step=np.where(np.r_[False,seat[:-1]],drive,walk)
    step[out+1]=0.
    assert step.max()/100<24./rate
    clearance=np.hypot(rows['x'][begin:end]+96515.781,rows['y'][begin:end]-78084.828)
    tags=dict(source=name,seed=int(re.search(r' -NightSeed=(\d+)',log)[1]),
              skin=re.search(r' -NightSkin=(\w+)',log)[1],fps=rate,frames=len(rows),
              seconds=round(len(rows)/rate,3),chest=box,board=sit,drive=up,brake=brake,exit=out,
              start=begin,end=end,crouch_taps=1,
              time=round((end-begin+1)/rate,3),distance=round(float(np.sum(step[begin+1:end+1]))*.01,2),
              tree_distance_m=round(float(clearance.min())*.01,2),
              climb=round(float(rows['car_z'][out]-rows['car_z'][up])*.01,2),
              drive_m=round(float(sum(drive[up:out+1]))*.01,2),
              top=round(float(np.max(rows['speed']))*.036,2),hp=int(rows['hp'].min()),
              final_slide_degrees=round(float(np.degrees(np.arcsin(rows['grade'][end]))),2))
    assert tags['tree_distance_m']>1.25 and tags['distance']>110. and tags['climb']>39.
    return tags,rows,step


def sound(info):
    name=info['source']
    rate=info['fps']
    mix=pcm(SAVE/'BouncedWavFiles'/(name+'.wav'))
    span=(len(mix)/48000)-(info['frames']+1)/rate
    offsets=[]
    attacks=[]
    for cue,action,scale in [('Coffer','chest',.998),('MotorOn','board',1.),('MotorOff','exit',1.)]:
        moment=info[action]/rate
        when,level=cue_time(mix,pcm(SAVE/'AudioSource'/(cue+'.wav')),scale,moment+span)
        offsets.append(when-moment)
        attacks.append(dict(cue=cue,frame=info[action],wave_seconds=round(when,6),level=round(level,5)))
    trim=float(np.median(offsets))
    worst=max(abs(t-trim) for t in offsets)
    assert worst<1/rate and abs(span-trim)<2./rate
    info['audio']=dict(trim=round(trim,7),worst_ms=round(worst*1e3,3),attacks=attacks)
    return trim


def record(name):
    info,a,steps=trial(name)
    assert info['skin']=='kiko' and info['fps']==60
    frames=SAVE/'Shots'/name
    n=info['frames']
    assert len(list(frames.glob('f??????.png')))==n
    assert all((frames/f'f{k:06d}.png').exists() for k in range(n))
    info['file']='Chalet'
    info['length_m']=round(float(sum(steps))*.01,2)
    here=a['seated']>0
    # Use the height of the ground under the buggy or player. A pose or
    # seat swap should never masquerade as a step in the elevation profile.
    from shoreline import atlas,ROOT
    _,land=atlas(ROOT/'Content/Archipelago/Lantern.pni')
    heights=land['z'].astype(float)
    xy=((np.column_stack([np.where(here,a['car_'+k],a[k]) for k in 'xy'])+192000.)/375.)
    i,j=xy.astype(int).T
    u,w=xy.T-[i,j]
    level=((1-np.maximum(u,w))*heights[j,i]+np.minimum(u,w)*heights[j+1,i+1]+
           abs(u-w)*heights[j+(u<=w),i+(u>w)])
    pace=np.where(here,a['speed'],a['pace'])
    stage=np.where(a['slide']>=0,11,a['stage']).astype(int)
    stage[info['exit']]=9
    stage[info['start']-1]=10
    samples=np.column_stack((np.cumsum(steps)*.01,level*.01,pace*.036,stage,a['keys'])).round(2).tolist()
    samples.append(samples[-1])
    info['samples']=samples
    return info


def main():
    import hills
    p=argparse.ArgumentParser()
    p.add_argument('video')
    p.add_argument('run',nargs='+')
    p.add_argument('--publish',action='store_true')
    p.add_argument('--reuse',action='store_true')
    args=p.parse_args()
    runs=[trial(k)[0] for k in args.run]
    assert len(set(r['source'] for r in runs))==len(runs)
    skins={'kiko','sol','dash','sumi','kite'}
    assert {r['skin'] for r in runs if r['fps']==60}==skins
    assert {r['fps'] for r in runs if r['skin']=='kiko'}>={24,30,45,60,120}
    info=record(args.video)
    trim=sound(info)
    report=dict(method='Unreal Island Practice with a fresh sandbox profile. Start at the chalet entrance using a map marker. All further movement, opening the chest, boarding, steering, braking, exiting, sprinting and crouching are keyboard and mouse inputs. The car and unopened chest must spawn in that match. Steering aims left of the pine at the top. Contact with obstacles can stop a slide.',
                measurements='Horizontal metres exclude switching between the player and seat. Climb is the change in vehicle elevation in metres. The chart reads the terrain under the player or the car at each frame, in metres. Tree distance is measured to the trunk centre. The final grade uses the last sliding frame. Audio timing matches the chest, ignition and exit sounds to the capture.',
                columns=['distance_m','elevation_m','km_h','phase','buttons'],
                buttons=dict(forward=1,right=2,left=4,brake=8,sprint=16,crouch=32),
                recording=info,trials=runs)
    print(len(runs),'complete trials',info['frames'],'frames',info['audio'])
    out=(PROOF/'Hills' if args.publish else SAVE/'QA')/'Chalet.mp4'
    if args.reuse:
        assert out.exists() and json.loads((DEST/'SnowRun.json').read_text())['recording']==info
    else:
        hills.encode(args.video,info,out,crf=16,lead=trim)
    if args.publish:
        shutil.copyfile(SAVE/'Shots'/args.video/'drive.csv',DEST/'SnowRun.csv')
        (DEST/'SnowRun.json').write_text(json.dumps(report,indent=1,ensure_ascii=False)+'\n')
        publish_page(json.loads((DEST/'Hills.json').read_text()))


if __name__=='__main__':main()
