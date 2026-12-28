"""Show the same normalized animation frames from long and short Sabin training in Unreal."""
from pathlib import Path
import argparse
import csv
import json
import subprocess
import shutil
import numpy as np
from reader_clips import ROOT, QA, REPORT, sha, read

OUT=ROOT/'Proof/Studio/Starclaw'
SOURCES=[('berryread60','berry','cut2',6),('tenread60','berryten','cut1',8)]
LENSES=[('reload_smg','SMG reload',1,-16,11),('run','Running',0,-23,16),('glide','Gliding',0,-15,13),
        ('heal','Healing',0,-19,10),('aim_rifle','Rifle aim',2,-34,9),('win','Victory',0,-24,8)]


def write(path,value):
    path.write_text(json.dumps(value,indent=2)+'\n')


def edition(tag,cache,take,feet):
    report=read(REPORT/(tag+'.json'))
    comp=report['comparison']
    key=comp['key']
    a=QA/cache/'Skins'/(key+'.pns')
    b=QA/tag/take/'Export'/(key+'.pns')
    assert sha(a)==comp['before']['bundle']!=comp['after']['bundle']==sha(b)
    return report,[(f'match{feet}base',a),(f'match{feet}fast',b)]


def stage(case):
    report,pair=edition(*case)
    by={r['action']:r for r in report['clips']}
    for side,(name,skin)in enumerate(pair):
        folder=QA/name
        bank=folder/'Skins'
        bank.mkdir(exist_ok=True,parents=True)
        dest=bank/skin.name
        if not dest.exists():shutil.copyfile(skin,dest)
        assert sha(dest)==sha(skin)
        angles=[]
        for action,label,gun,yaw,pitch in LENSES:
            row=by[action]
            length=row['trial_length' if side else 'length']
            count=row['frames']
            speed=60*length/(count-int(not row['loop']))
            angles.append(dict(actor=skin.stem,clip=action,gun=gun,view='cleanmeasure',
                count=count,angle=yaw,pitch=pitch,arc=0,zoom=1.10,warmup=72 if not angles else 7,speed=speed))
        write(folder/'angles.json',angles)
        print(name,len(angles),sum(c['count'] for c in angles),skin.stem)


def check_reel(path,count):
    stream=json.loads(subprocess.check_output(['ffprobe','-loglevel','error','-show_streams',
                           '-select_streams','v','-of','json',path]))['streams'][0]
    assert int(stream['nb_frames'])==count and stream['r_frame_rate']=='60/1'
    return stream['width'],stream['height']


def finish(case,render):
    tag,cache,take,feet=case
    report,pair=edition(*case)
    clips={r['action']:r for r in report['clips']}
    sequences=[]
    movies=[]
    hashes=[]
    for n,(name,skin) in enumerate(pair):
        location=QA/name
        assert sha(location/'Skins'/skin.name)==sha(skin)
        scene=ROOT/'Saved/Plates'/name
        log=(scene/'take.log').read_text(errors='replace')
        assert f'Dressed {skin.stem} with {10+3*feet} bones, 51 tracks' in log
        path=scene/'contacts.csv'
        rows=list(csv.DictReader(path.open()))
        assert len(rows)==sum(clips[k]['frames'] for k,*_ in LENSES)
        assert [int(r['frame']) for r in rows]==list(range(len(rows)))
        assert all(int(r['paired'])==1 for r in rows)
        def point(key):return np.array([[float(r[key+j])for j in 'XYZ']for r in rows])
        pts=np.stack([point(side)-point('root') for side in ('right','left')],axis=1)
        assert np.isfinite(pts).all()
        j=0
        for action,*_ in LENSES:
            info=clips[action]
            sample=rows[j:j+info['frames']]
            assert all(x['clip']==action for x in sample)
            times=np.array([float(x['time']) for x in sample])
            target=info['trial_length' if n else 'length']*np.arange(info['frames'])/(info['frames']-int(not info['loop']))
            assert np.max(np.abs(times-target))<.0015,(name,action,np.max(np.abs(times-target)))
            j+=len(sample)
        hashes.append(dict(skin=sha(skin),contacts=sha(path),cues=sha(scene/'cues.txt')))
        sequences.append(pts)
        mp4=location/(name+'.mp4')
        check_reel(mp4,len(rows))
        movies.append(mp4)
    diff=np.linalg.norm(sequences[0]-sequences[1],axis=-1)
    dest=OUT/f'Reader{feet}.mp4'
    if render:
        cmd=['ffmpeg','-y','-loglevel','error']
        for m in movies:cmd.extend(['-i',m])
        cmd.extend(['-filter_complex','[0:v]scale=960:540:flags=lanczos[a];[1:v]scale=960:540:flags=lanczos[b];[a][b]hstack=inputs=2',
                  '-c:v','libx264','-threads','4','-g','15','-preset','slow','-crf','15','-pix_fmt','yuv420p','-movflags','+faststart','-an',dest])
        subprocess.run(cmd,check=True)
    assert check_reel(dest,len(rows))==(1920,540)
    start=0
    scenes=[]
    for action,title,*_ in LENSES:
        item=clips[action]
        stop=start+item['frames']
        curve=diff[start:stop]
        scenes.append(dict(clip=action,title=title,frame=start,frames=len(curve),median=round(float(np.median(curve)),3),
            peak=round(float(curve.max()),3),crest=int(np.argmax(curve)//2),side='RL'[np.argmax(curve)%2],
            track=np.round(curve,3).tolist()))
        start=stop
    assert start==len(rows)
    return dict(tag=tag,feet=feet,design=report['design'],summary=report['summary'],hashes=hashes,shots=scenes,
                file=dest.relative_to(ROOT/'Proof').as_posix(),sha=sha(dest),frames=start)


def payload():
    data=read(REPORT/'grips.json')
    assert len(data)==2
    for record,case in zip(data,SOURCES):
        report=read(REPORT/(case[0]+'.json'))
        assert record['tag']==case[0] and record['feet']==case[-1]
        assert record['design']==report['design'] and record['summary']==report['summary']
        assert record['sha']==sha(ROOT/'Proof'/record['file'])
        assert [e['skin'] for e in record['hashes']]==[report['comparison'][s]['bundle'] for s in ('before','after')]
        assert [c['clip'] for c in record['shots']]==[r[0] for r in LENSES]
        assert record['frames']==sum(c['frames'] for c in record['shots'])
        for shot in record['shots']:
            assert len(shot['track'])==shot['frames'] and max(map(max,shot['track']))==shot['peak']
    return data


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--render',action='store_true')
    ap.add_argument('--stage',action='store_true')
    args=ap.parse_args()
    if args.stage:
        for item in SOURCES:stage(item)
    else:
        results=[finish(item,args.render) for item in SOURCES]
        write(REPORT/'grips.json',results)
        for r in payload():
            print(r['tag'],r['frames'],[(s['clip'],s['peak']) for s in r['shots']])
