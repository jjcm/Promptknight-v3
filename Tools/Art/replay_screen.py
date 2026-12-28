"""Capture four matched Unreal takes per sculpt. Pairwise measurements use unrounded per-frame game sockets."""
import argparse
import csv
import json
import shutil
import subprocess
import numpy as np
from reader_retime import BASE, TABLE, matched
from reader_clips import ROOT, REPORT, QA, sha, read
from reader_screen import check_reel, write, OUT

# The fifth sculpt has six walking feet, like the first. Both have two additional gripping arms.
CASES = {
    5: ('clock88ref', 6, ['turn', 'carry_sniper', 'heal', 'fall', 'sniper', 'glide', 'reload_smg', 'run']),
    1: ('berryread60', 6, ['reload_smg', 'glide', 'heal', 'win', 'left', 'run', 'turn', 'jump']),
    2: ('tenread60', 8, ['run', 'glide', 'win', 'left', 'heal', 'fall', 'reload_smg', 'turn'])
}
VIEWS = {
    'turn': ('Quick turn', 0, -17, 15),
    'carry_sniper': ('Sniper carry', 4, -31, 11),
    'heal': ('Healing', 0, -22, 10),
    'fall': ('Falling', 0, -23, 10),
    'sniper': ('Scope up', 4, -36, 11),
    'glide': ('Gliding', 0, -15, 13),
    'reload_smg': ('SMG reload', 1, -21, 11),
    'run': ('Running', 0, -23, 16),
    'win': ('Victory', 0, -24, 8),
    'left': ('Sidestep', 0, -14, 11),
    'jump': ('Jumping', 0, -19, 12)
}


def setup(cast):
    name, feet, actions=CASES[cast]
    spec=next(spec for spec in TABLE if spec[0]==name)
    report=matched(*spec)
    _,cut,cache,ref,trial=spec
    file=report['actor']+'.pns'
    skins=[QA/cache/'Skins'/file, QA/name/cut/'Export'/file,
           BASE/ref/'teacher'/'Export'/file, BASE/trial/name/'Export'/file]
    assert list(map(sha,skins))==report['skins']
    cases=[]
    for n,skin in enumerate(skins):
        folder=QA/f'focus{cast}{n}'
        angles=[]
        for action in actions:
            row=report['clips'][action]['previous' if n<2 else 'revised']
            length=row['trial_length' if n%2 else 'length']
            count=row['frames']
            _,weapon,yaw,pitch=VIEWS[action]
            angles.append(dict(actor=skin.stem,clip=action,gun=weapon,view='cleanmeasure',count=count,
                angle=yaw,pitch=pitch,arc=0,zoom=1.10,warmup=72 if not angles else 7,
                speed=60*length/(count-int(not row['loop']))))
        cases.append((folder,skin,angles))
    return report,cases


def stage(cast):
    _,cases=setup(cast)
    for folder,skin,angles in cases:
        bank=folder/'Skins'
        bank.mkdir(parents=True,exist_ok=True)
        dest=bank/skin.name
        if not dest.exists():shutil.copyfile(skin,dest)
        assert sha(dest)==sha(skin)
        write(folder/'angles.json',angles)
        print(folder.name,sum(r['count'] for r in angles),skin.stem)


def validate(cast,entry):
    folder,skin,angles=entry
    instance=folder.name
    assert sha(folder/'Skins'/skin.name)==sha(skin)
    assert read(folder/'angles.json')==angles
    source=ROOT/'Saved/Plates'/instance
    log=(source/'take.log').read_text(errors='replace')
    feet=CASES[cast][1]
    assert f'Dressed {skin.stem} with {10+3*feet} bones, 51 tracks' in log
    assert f'-NightCache={instance} ' in log
    data=source/'contacts.csv'
    with data.open() as f:
        rows=list(csv.DictReader(f))
    total=len(rows)
    assert [int(r['frame']) for r in rows]==list(range(total))
    assert all(int(r['paired'])==1 for r in rows)
    def pts(key):
        return np.array([[float(r[key+i]) for i in 'XYZ'] for r in rows])
    root=pts('root')
    grips=np.stack([pts(key)-root for key in ('right','left')],axis=1)
    assert np.isfinite(grips).all()
    index=0
    for shot in angles:
        stop=index+shot['count']
        segment=rows[index:stop]
        assert all(r['clip']==shot['clip'] for r in segment)
        times=np.array([float(r['time']) for r in segment])
        target=np.arange(shot['count'])*shot['speed']/60
        assert np.max(np.abs(times-target))<.0015,(instance,shot['clip'],times[-1],target[-1])
        index=stop
    assert index==total
    movie=folder/(instance+'.mp4')
    assert check_reel(movie,total)==(1920,1080)
    hashes=dict(contacts=sha(data),cues=sha(source/'cues.txt'),skin=sha(skin),movie=sha(movie))
    return movie,grips,hashes


def combine(inputs,dest,total):
    target=dest.with_suffix('.new.mp4')
    cmd=['ffmpeg','-nostdin','-y','-loglevel','error']
    for movie in inputs:
        cmd.extend(['-threads','2','-i',movie])
    grid=''.join(f'[{i}:v]scale=960:540:flags=lanczos[{i}p];' for i in range(4))
    grid+='[0p][1p][2p][3p]xstack=inputs=4:layout=0_0|960_0|0_540|960_540'
    cmd.extend(['-filter_complex_threads','3','-filter_complex',grid,'-c:v','libx264','-threads','5',
                '-g','12','-preset','medium','-crf','14','-pix_fmt','yuv420p','-movflags','+faststart','-an',target])
    subprocess.run(cmd,check=True)
    assert check_reel(target,total)==(1920,1080)
    target.replace(dest)


def finish(cast,render):
    report,cases=setup(cast)
    name,feet,actions=CASES[cast]
    assert read(REPORT/'Replay.json')['studies'][name]==report
    movies,sockets,checks=zip(*(validate(cast,e) for e in cases),strict=True)
    s=np.stack(sockets)
    diff=np.linalg.norm(s[::2]-s[1::2],axis=-1)
    assert diff.shape[0]==2 and diff.shape[2]==2
    start=0
    scenes=[]
    for action in actions:
        n=report['clips'][action]['previous']['frames']
        end=start+n
        track=diff[:,start:end].round(3)
        peaks=track.max(axis=2)
        scenes.append(dict(id=action,title=VIEWS[action][0],frame=start,frames=n,
            peaks=peaks.max(axis=1).tolist(),crest=peaks.argmax(axis=1).tolist(),track=track.tolist()))
        start=end
    assert start==diff.shape[1]
    movie=OUT/f'Repeat{cast}.mp4'
    if render:combine(movies,movie,start)
    assert check_reel(movie,start)==(1920,1080)
    result=dict(cast=cast,feet=feet,reader=name,checks=checks,actor=report['actor'],frames=start,
                file=movie.relative_to(ROOT/'Proof').as_posix(),sha=sha(movie),shots=scenes)
    write(REPORT/f'Repeat{cast}.json',result)
    print(name,start,[(r['id'],r['peaks'])for r in scenes])


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('casts',nargs='*',type=int)
    opt=p.add_mutually_exclusive_group()
    opt.add_argument('--stage',action='store_true')
    opt.add_argument('--render',action='store_true')
    args=p.parse_args()
    for cast in args.casts or CASES:
        if args.stage:stage(cast)
        else:finish(cast,args.render)


if __name__=='__main__':
    main()
