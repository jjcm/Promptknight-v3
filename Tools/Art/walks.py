"""Build the in-motion island guide from Unreal's own film and telemetry.

Pass all fourteen capture tags to publish. For a private player test use
--preview and one or more tags. Every film starts at logged frame zero.
"""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess

import numpy as np
from island import FIELDS, locate
from ramble import PLATE, PLAN, SAVED, ROOT, TITLES, atlas, sample

PROOF=ROOT/'Proof'
FILMS=SAVED/'Reach/Film'
PARTS=PROOF/'Validation/Island'
ACTORS={'sol':'Sol','kiko':'Kiko','sumi':'Sumi','dash':'Dash','kite':'Kite'}
with (ROOT/'Content/Wardrobe/Samples.pnt').open() as roster:
    ACTORS.update((key,name) for key,name,*_ in csv.reader(roster,delimiter='\t'))


def digest(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f,'sha256').hexdigest()


def bring(what,dest):
    if not dest.exists() or digest(dest)!=digest(what):
        temp=dest.with_suffix('.new')
        shutil.copyfile(what,temp)
        temp.replace(dest)


def shot(label,land,folder,expected,release):
    assert re.fullmatch('[a-z0-9]{1,32}',label)
    entry=FILMS/(label+'.json')
    clip=entry.with_suffix('.mp4')
    meta=json.loads(entry.read_bytes())
    log=(SAVED/(label+'.log')).read_text(errors='replace')
    lane=re.search(r'Night crossing (\w+) ran ',log)[1]
    actor=re.search(r'-NightSkin=(\w+)',log)[1]
    assert actor in ACTORS and '-NightTravel='+lane in log
    assert 'Dressed '+actor+' with ' in log and '-NightFly' in log
    assert not 'Night crossing failed.' in log
    raw=SAVED/'Shots'/label/'travel.csv'
    recorded=np.genfromtxt(raw,names=True,delimiter=',')
    record=recorded[:-1]
    n=len(record)
    hz=meta['hz']
    assert n==meta['frames'] and np.all(record['frame']==np.arange(n))
    assert abs(record['seconds']-np.arange(n)/hz).max()<.028
    x,y=recorded['x'],recorded['y']
    W=np.column_stack([recorded[k.lower()] for k in TITLES])
    reference,_,height=sample(land,np.stack([x,y],axis=-1)*.01)
    mismatch=float(np.max(np.abs(reference-W)))
    assert mismatch<.00012 and np.max(np.abs(W.sum(1)-1.))<.00001
    i,j=W[0].argmax(),W[-1].argmax()
    key=TITLES[i]+TITLES[j]
    assert key in expected and key==meta['fromRegion']+meta['toRegion']
    if release:
        assert min(W[0,i],W[-1,j])>.9
        assert lane.startswith('foot'+key.lower()) and hz==60
        assert meta['peakStep']<.01 and meta['hidden']<n*.05
    # Pick the real frame of closest equal contribution, including third
    # colours when the route crosses the confluence of several landscapes.
    mixture=W[:-1]
    joint=int(np.argmin(abs(mixture[:,i]-mixture[:,j])+np.maximum(0.,.7-mixture[:,i]-mixture[:,j])))
    assert .07*n<joint<.93*n
    distances=np.r_[0.,np.cumsum(np.hypot(np.diff(x),np.diff(y)))]*.01
    assert abs(distances[-1]-meta['walkM'])<.01
    points=[locate(x[k],y[k]) for k in range(0,n,6)]+[locate(x[-1],y[-1])]
    # Percentages quantised to hundredths. Distribute any final rounding
    # error to the largest climate so that every frame adds up to 100.
    quant=np.rint(mixture*10000).astype(int)
    quant[np.arange(n),np.argmax(quant,axis=1)]+=10000-quant.sum(1)
    assert np.abs(quant*.0001-mixture).max()<.00025
    timeline=np.column_stack([np.rint(distances[:-1]*100),np.rint(height[:-1]*100),quant]).astype(int)
    data=json.loads(subprocess.check_output(['ffprobe','-v','error','-show_streams','-of','json',str(clip)]))
    picture,sound=data['streams']
    assert picture['codec_name']=='h264' and sound['codec_name']=='aac'
    if release:assert (picture['width'],picture['height'])==(1920,1080)
    assert int(picture['nb_frames'])==n and abs(float(sound['duration'])-n/hz)<.05
    assert abs(float(picture['duration'])-n/hz)<.05
    audio=meta['audio']
    assert audio['steps']>=audio['verifiedSteps']>.55*audio['steps']
    assert audio['stepJitter95ms']<45
    if release:
        assert audio['verifiedSteps']>.92*audio['steps'] and audio['waveformP05']>.5
        assert audio['footingErrorP95']<.18
    movie=folder/(key+'.mp4')
    bring(clip,movie)
    totals=dict(key=key,tag=label,route=lane,actor=actor,character=ACTORS[actor],
                pair=[int(i),int(j)],joinFrame=joint,startFraction=round(float(W[0,i]),6),
                endFraction=round(float(W[-1,j]),6),maxDisagreement=round(mismatch,8),
                csvSha256=digest(raw),filmSha256=digest(movie),**meta)
    # Use full-size captures directly, without interpolating video frames.
    from PIL import Image
    for name,f in [('Start',0),('Center',joint),('End',max(0,n-1-hz))]:
        frame=raw.parent/f'f{f:06d}.png'
        if not frame.is_file() and (SAVED/'Plates'/label/'raw.mp4').is_file():
            # The pipe stores a single continuous, uncut take. Seek to the
            # same numbered frames used by a lossless screenshot capture.
            subprocess.run(['ffmpeg','-v','error','-y','-ss',f'{f/hz:.8f}','-i',str(clip),
                            '-an','-frames:v','1',str(frame)],check=True)
        dest=folder/(key+name+'.jpg')
        if not dest.is_file() or max(frame.stat().st_mtime,Path(__file__).stat().st_mtime)>dest.stat().st_mtime:
            with Image.open(frame) as src:
                img=src.convert('RGB')
                img.thumbnail({'Start':(1920,1080),'Center':(960,540),'End':(640,360)}[name])
                img.save(dest,quality=93,subsampling=0,optimize=True)
    print(key,actor,n,'frames',int(distances[-1]),'m',audio['verifiedSteps'],'steps',joint,'join')
    return dict(totals,points=points,rows=timeline.tolist()),totals


def build(tags,preview):
    _,land=atlas(PLATE)
    if preview:
        base=SAVED/'QA/Walks'
        proof=base/'Proof'
        proof.mkdir(exist_ok=True,parents=True)
        for link,dest in [(base/'Content',ROOT/'Content'),(proof/'Island',PROOF/'Island')]:
            if not link.exists():link.symlink_to(dest,target_is_directory=True)
    else:proof=PROOF
    folder=proof/'Walks'
    folder.mkdir(exist_ok=True)
    viewer=proof/'Walks.html'
    expected=[d['edge'] for d in json.loads((SAVED/'Reach/Shore/shore.json').read_bytes())['transitions']]
    videos,metrics={},{}
    for tag in tags:
        movie,details=shot(tag,land,folder,expected,not preview)
        assert details['key'] not in videos
        movie['atlasIndex']=1+expected.index(details['key'])
        videos[details['key']]=movie
        metrics[details['key']]=details
    sequence=[k for k in expected if k in videos]
    assert len(sequence)>0 and (preview or len(sequence)==len(expected)==14)
    survey=json.loads((PARTS/'Traverse.json').read_bytes())
    checks=dict(sha256=digest(PLATE),fps=sorted({m['hz'] for m in metrics.values()}),
                frames=sum(m['frames'] for m in metrics.values()),
                walkM=round(sum(m['walkM'] for m in metrics.values()),2),
                duration=round(sum(m['frames']/m['hz'] for m in metrics.values()),3),
                peakStep=max(m['peakStep'] for m in metrics.values()),
                samples=sum(m['audio']['verifiedSteps'] for m in metrics.values()),
                hidden=sum(m['hidden'] for m in metrics.values()),
                coverage=len(survey['all']),cleared=len(survey['clearedRoutes']))
    record=dict(**checks,method='A continuous third-person traversal per biome join. Each film frame is paired with a fresh sample of the terrain archive at the recorded feet. Step timing uses the normalized correlation of the mixed waveform with the pitch-shifted recording. A separate fit of the foot and both surface layers checks the material gains at the detected onset.',
                fields=FIELDS,films=[metrics[k] for k in sequence])
    target=proof/'Validation/Island/Films.json'
    target.parent.mkdir(parents=True,exist_ok=True)
    target.write_text(json.dumps(record,indent=2,ensure_ascii=False)+'\n')
    bundle=dict(fields=FIELDS,runs=[videos[k] for k in sequence],all=checks)
    script=json.dumps(bundle,ensure_ascii=False,separators=(',',':')).replace('</','<\\/')
    source=Path(__file__).with_suffix('.html').read_text()
    if preview:
        # The private viewer lives in Saved. Open the published pages from
        # their own directory so all paths inside those pages still resolve.
        for name in ('index.html','Island.html','Rooms.html','Validation/Island/Traverse.json'):
            source=source.replace('href="'+name,'href="'+(PROOF/name).resolve().as_uri())
    tmp=viewer.with_suffix('.tmp')
    tmp.write_text(source.replace('/*TRAILS*/',script))
    tmp.replace(viewer)
    print(viewer,checks)


if __name__=='__main__':
    cli=argparse.ArgumentParser()
    cli.add_argument('tags',nargs='+')
    cli.add_argument('--preview',action='store_true')
    args=cli.parse_args()
    build(args.tags,args.preview)
