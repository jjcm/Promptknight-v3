"""Align verified eye movements with final body edits, in the edit's own time."""
import argparse,json
from pathlib import Path
import numpy as np
from scipy.interpolate import PchipInterpolator
from scipy.ndimage import gaussian_filter1d
import faceview,readface

def recover(source,shot,folder,answers,edit):
    evidence=readface.read(folder/(shot+'.json'))
    data=np.load(folder/(shot+'.npz'))
    curve=data['curve']
    timeline=data['timeline']
    movie=source/'films'/(shot+'.mp4')
    sha=readface.sha(movie)
    assert edit['film']==evidence['source']==sha
    assert len(curve)==len(timeline)==124
    selected=[]
    stitched=np.zeros_like(curve)
    for e in evidence['events']:
        image=e['view']
        verdict=answers.get(image)
        if not verdict:continue
        assert sha==verdict['source'] and verdict['digest']==readface.sha(folder/image)
        ballots=verdict['shut']
        passed=(ballots.count(1)>=2 or (ballots.count(1)==1 and 0 not in ballots and e['loss']>.84))
        if not passed:continue
        i,j=max(0,e['start']-2),min(len(curve),e['end']+3)
        piece=curve[i:j].copy()
        piece[[0,-1]]=0.
        stitched[i:j]=np.maximum(stitched[i:j],piece)
        selected.append(dict(**e,observations=ballots,camera=verdict['digest']))
    if not selected:return None,[]
    raw=PchipInterpolator(np.arange(len(curve)),stitched)
    time=np.asarray(edit['clock']['frames'])
    sample=np.interp(time,np.arange(len(curve)),timeline).clip(0.,len(curve)-1)
    level=raw(sample)
    rate=edit['frames']/edit['length']
    level=gaussian_filter1d(level,max(.47,.018*rate),mode='wrap' if edit['loop'] else 'nearest')
    if not edit['loop']:
        # Intro and outro disappear with the animator's crossfade.
        level*=readface.smooth(np.minimum(np.arange(len(level)),np.arange(len(level))[::-1])/max(1,.042*rate))
    if shot in ('idle','heal','crouch','glide','turn','swap'):
        level=readface.condense(level,rate,edit['loop'])
    if level.max()<.317:return None,[]
    return np.clip(level,0.,1.),selected

def bake(key):
    a=faceview.actor(key)
    role=a.key+('_meshy' if a.folder.parent.name=='Meshy' else '')
    home=Path('Expressions')/key
    folder=home/'evidence'
    source=a.folder.parents[2]/'runs'/role
    path=folder/'answers.json'
    answers=readface.read(path) if path.is_file() else {}
    result={};report={}
    for shot in ('idle','win','hit','heal','jump','landing','down','turn','glide','crouch','swap'):
        if not (folder/(shot+'.json')).is_file():continue
        edit=source/'cut'/(shot+'.json')
        data=readface.read(edit)
        levels,approved=recover(source,shot,folder,answers,data)
        if levels is None:continue
        assert len(levels)==data['frames']
        result[shot]=levels.astype('f')
        report[shot]=dict(film=data['film'],edit=readface.sha(edit),events=approved,frames=len(levels),
                          seconds=data['length'],peak=round(float(levels.max()),4))
    out=home/'shutter.npz'
    if result:np.savez_compressed(out,**result)
    else:out.unlink(missing_ok=True)
    faceview.write(home/'shutter.json',report)
    print(key,'timed lids',{k:[e['peak'] for e in rec['events']] for k,rec in report.items()},flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('actors',nargs='+')
    for k in p.parse_args().actors:bake(k)
