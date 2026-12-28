"""Choose and replay walkable climate joins. All distances outside Unreal use metres.

Run this with --plan, then use -NightExercise=survey -NightTravel=all -NightFly
-NightHz=30 -NightSkin=sol -nullrhi. Supply the label here to review the paths.
Render an individual pass using -NightTravel=teasnow0 and a fresh -NightOut.
"""
import argparse
import csv
import json
from pathlib import Path

import numpy as np
from shoreline import ROOT, HALF, CELL, TITLES, atlas
from transects import sample

SAVED=ROOT/'Saved'
PLAN=SAVED/'Views/travel.csv'
PLATE=ROOT/'Content/Archipelago/Lantern.pni'


def lanes(land,section):
    """Keep the central line, plus parallel paths past trees, walls and water."""
    center=np.array(section['worldM'])
    theta=np.deg2rad(section['yaw'])
    vector=np.array([np.cos(theta),np.sin(theta)])
    lateral=np.array([-vector[1],vector[0]])
    a,b=[i for i,name in enumerate(TITLES) if name in section['edge']]
    half=round(np.clip((section['width10to90M'] or 180)*.49,67,103))
    offsets=np.arange(-84,85,3)
    pos=np.arange(-half,half+1)
    xy=center+offsets[:,None,None]*lateral+pos[None,:,None]*vector
    w,c,z=sample(land,xy.reshape(-1,2))
    w=w.reshape(len(offsets),len(pos),8)
    z=z.reshape(len(offsets),len(pos))
    ix,iy=np.clip(np.rint((xy+HALF)/CELL).astype(int),0,len(land)-1).transpose(2,0,1)
    clear=land['clear'][iy,ix]*.01
    merit=(np.minimum(w[:,0,a],w[:,-1,b])*2.5
           -np.max(abs(np.diff(z)),axis=1)*.68
           -abs(w[:,half,a]-w[:,half,b])*.18
           +np.minimum(z.min(1),2)*.22
           +np.clip(clear.min(1),-4,7)*.03
           -.001*abs(offsets))
    # Always report the unshifted centre from the island guide, even if blocked.
    for j in range(4):
        k=np.argmin(abs(offsets)) if j==0 else merit.argmax()
        start=xy[k,0]*100
        yield (section['edge'].lower()+str(j),round(start[0],2),round(start[1],2),
               section['yaw'],half*200)
        merit[abs(offsets-offsets[k])<16]=-np.inf


def survey(path,land,distance):
    data=np.genfromtxt(path,names=True,delimiter=',')
    w=np.column_stack([data[name.lower()] for name in TITLES])
    xy=np.column_stack([data['x'],data['y']])*.01
    expected,_,height=sample(land,xy)
    error=abs(w-expected).max()
    assert error<.00012,(path,error)
    assert abs(w.sum(1)-1.).max()<.00001
    start,end=w[0].argmax(),w[-1].argmax()
    step=abs(np.diff(w,axis=0)).max()
    speed=data['speed'][data['seconds']>.85]
    clearance=[]
    if 'panel' in data.dtype.names:
        for panel in np.unique(data['panel'].astype(int)):
            if panel<0:continue
            when=np.flatnonzero(data['panel']==panel)
            hp=data['hp'][when].astype(int)
            # Every HP transition should follow a real swing, including
            # the one that releases the player's collision capsule.
            changes=when[np.r_[True,hp[1:]!=hp[:-1]]]
            hits=data['hp'][changes].astype(int)
            swings=data['swings'][changes].astype(int)
            assert len(hits)>1 and hits[-1]==0 and (np.diff(hits)<0).all()
            assert (np.diff(swings)==1).all(),(path,panel,hits,swings)
            clearance.append(dict(panel=int(panel),hp=hits.tolist(),
                start=round(float(data['seconds'][when[0]]),3),
                release=round(float(data['seconds'][when[-1]]),3),
                distanceAfterM=round(float(data['station'][-1]-data['station'][when[-1]])*.01,3)))
    return dict(lane=path.stem,clearing=clearance,frames=len(w),complete=bool(data['station'][-1]>=distance-.001),
                fromRegion=TITLES[start],toRegion=TITLES[end],
                shares=[round(float(w[0,start]),4),round(float(w[-1,end]),4)],
                seconds=round(float(data['seconds'][-1]),3),
                groundM=round(float(np.linalg.norm(np.diff(xy,axis=0),axis=1).sum()),3),
                lateralM=round(float(abs(data['cross']).max()*.01),3),
                peakStep=round(float(step),7),archiveError=round(float(error),8),
                hidden=int(data['hidden'].sum()),air=int(data['fall'].sum()),
                pace=round(float(np.quantile(speed,.01)*.01),3) if len(speed) else 0.,
                heightRange=list(np.round([height.min(),height.max()],2)))


def quality(d,edge):
    if not d['complete'] or d['fromRegion']+d['toRegion']!=edge:return -1.e4
    return min(d['shares'])*5.+d['pace']*.1-d['hidden']*.03-d['air']*.03-d['lateralM']*.4


def main():
    cli=argparse.ArgumentParser()
    cli.add_argument('--plan',action='store_true')
    cli.add_argument('label',nargs='?')
    cli.add_argument('--out',type=Path)
    cli.add_argument('--control',help='Recorded baseline using movement only')
    opts=cli.parse_args()
    _,land=atlas(PLATE)
    sections=json.loads((SAVED/'Reach/Shore/shore.json').read_text())['transitions']
    if opts.plan:
        PLAN.parent.mkdir(parents=True,exist_ok=True)
        with PLAN.open('w') as f:
            csv.writer(f,lineterminator='\n').writerows(row for s in sections for row in lanes(land,s))
    if not opts.label:return
    folder=SAVED/'Shots'/opts.label
    with PLAN.open() as f: distances={row[0]:float(row[-1]) for row in csv.reader(f)}
    reports=[]
    chosen=[]
    for s in sections:
        edge=s['edge']
        family=[survey(folder/(k+'.csv'),land,d) for k,d in distances.items() if k[:-1]==edge.lower()]
        reports+=family
        best=max(family,key=lambda d:quality(d,edge))
        if quality(best,edge)>0:chosen.append(best)
        print(edge,sum(d['complete'] for d in family),best['lane'],best['groundM'],
              best['shares'],best['pace'],best['hidden'],best['air'],best['lateralM'])
    result=dict(selected=chosen,all=reports,frames=sum(d['frames'] for d in reports),
                reached=sum(d['complete'] for d in reports),peakStep=max(d['peakStep'] for d in reports),
                maximumDisagreement=max(d['archiveError'] for d in reports))
    print(len(chosen),'edges',len(reports),'trials',result['frames'],'frames',result['reached'],'through',
          result['peakStep'],'step',result['maximumDisagreement'],'error')
    if opts.control:
        original=json.loads((SAVED/'Shots'/opts.control/'ramble.json').read_text())
        index={r['lane']:r for r in original['all']}
        assert sorted(index)==sorted(r['lane'] for r in reports)
        blocked={name for name,r in index.items() if not r['complete']}
        newly_opened=[]
        for r in reports:
            if r['lane'] in blocked:
                assert r['complete'] and r['clearing'] and all(p['distanceAfterM']>.75 for p in r['clearing'])
                newly_opened.append(dict(lane=r['lane'],blockedAtM=index[r['lane']]['groundM'],
                    finishedAtM=r['groundM'],clearing=r['clearing']))
        travel=round(sum(r['groundM'] for r in reports)/1000,4)
        result.update(kilometres=travel,withoutMelee=dict(trials=len(index),through=original['reached'],
                      frames=original['frames']),clearedRoutes=newly_opened,
                      panels=sum(len(r['clearing']) for r in reports))
        assert len(chosen)==len(sections) and result['reached']==len(reports)
        assert result['peakStep']<.01
    out=opts.out or folder/'ramble.json'
    out.parent.mkdir(exist_ok=True,parents=True)
    out.write_text(json.dumps(result,indent=2)+'\n')


if __name__=='__main__':main()
