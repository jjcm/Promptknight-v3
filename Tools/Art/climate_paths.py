"""Find long on-foot takes across all touching climate pairs on Lantern Shoals.

The pathfinder only sees cooked terrain. Run the additional paths with
-NightTravel=all on a standalone player to check vegetation, walls, camera
visibility, movement and lighting before recording any videos.
"""
import argparse
import csv
import json
from pathlib import Path
import numpy as np
from scipy.ndimage import gaussian_filter
from ramble import atlas, PLATE, PLAN, SAVED, HALF, CELL, TITLES, lanes, survey

VIEWS=PLAN.parent/'trails.json'
SECTIONS=SAVED/'Reach/Shore/shore.json'


def proposals(land,weights,dominant,join,n=10):
    a,b=[i for i,name in enumerate(TITLES) if name in join['edge']]
    A=dominant==a
    B=dominant==b
    boundary=A & ((np.roll(B,1,0)|np.roll(B,-1,0))|(np.roll(B,1,1)|np.roll(B,-1,1)))
    iy,ix=np.where(boundary & (land['z']>120) & (land['clear']>200))
    start=np.stack((ix,iy),axis=1)*CELL-HALF
    gy,gx=np.gradient(gaussian_filter(weights[:,:,b]-weights[:,:,a],5.),CELL)
    yaw=np.arctan2(gy[iy,ix],gx[iy,ix])
    # Test several headings across each local normal. A beach, cliff or a
    # third region along the normal can leave a straight-on path unwalkable.
    shifts=np.deg2rad([0,12,-12,23,-23,35,-35,48,-48,62,-62])
    yaw=(yaw[:,None]+shifts).reshape(-1)
    start=np.repeat(start,len(shifts),0)
    direction=np.stack((np.cos(yaw),np.sin(yaw)),axis=-1)
    groups=[]
    for lo in range(0,len(start),400):
        cut=slice(lo,lo+400)
        origin=start[cut]
        d=direction[cut]
        outcomes=[]
        for sign,which in [(-1,a),(1,b)]:
            steps=np.arange(0,296,2)
            lane=origin[:,None]+d[:,None]*(sign*steps[:,None])
            X,Y=np.clip(np.rint((lane+HALF)/CELL).astype(int),0,len(land)-1).transpose(2,0,1)
            z=land['z'][Y,X]*.01
            cover=land['clear'][Y,X]*.01
            share=weights[Y,X,which]
            steep=np.maximum.accumulate(abs(np.diff(z,prepend=z[:,:1],axis=1))/2,axis=1)
            water=np.minimum.accumulate(z,axis=1)
            clear=np.minimum.accumulate(cover,axis=1)
            third=1-weights[Y,X,a]-weights[Y,X,b]
            # Prefer 98% or better at both ends. On narrow joins bound this
            # by the need for dry land, view range and an unfenced start.
            merit=12*np.minimum(.988,share)-.003*steps-1.15*steep
            merit-=np.maximum.accumulate(third,axis=1)*2.42
            merit+=.006*np.minimum(clear,15)+.035*np.minimum(water,4)
            merit-=np.maximum(0,np.maximum.accumulate(share,axis=1)-share).max(1)[:,None]*.05
            merit[(steps[None,:]<65)|(water<.85)|(clear<.5)|(steep>.99)]=-100
            idx=merit.argmax(1)
            j=np.arange(len(idx))
            outcomes.append((steps[idx],share[j,idx],merit[j,idx],steep[j,idx]))
        left,right=outcomes
        offset=np.linalg.norm(origin-join['worldM'],axis=1)
        quality=left[2]+right[2]-.00014*offset
        quality+=.22*np.abs(np.sin(yaw[cut]-np.deg2rad(join['yaw'])))
        quality-=np.maximum(0,(left[0]+right[0])-370)*.01
        for j in np.where(quality>0)[0]:
            score=float(quality[j])
            # Give the player several metres to reach full speed before
            # the transition, with room to slow down on the way out.
            length=int(left[0][j]+right[0][j])
            record=dict(merit=round(score,4),share=[round(float(q[1][j]),4) for q in outcomes],
                mid=origin[j].tolist(),yaw=round(float((np.rad2deg(yaw[lo+j])+180)%360-180),3),
                length=length,start=(origin[j]-d[j]*left[0][j]).round(3).tolist())
            groups.append(record)
    chosen=[]
    for rec in sorted(groups,key=lambda r:-r['merit']):
        if any(np.linalg.norm(np.subtract(rec['mid'],q['mid']))<21 and
               abs((rec['yaw']-q['yaw']+180)%360-180)<16 for q in chosen):continue
        chosen.append(rec)
        if len(chosen)==n:break
    if not chosen:raise ValueError('No course at '+join['edge'])
    return chosen


def plan(n):
    _,land=atlas(PLATE)
    w=land['w'].astype(np.float32)
    w/=w.sum(axis=2,keepdims=True)
    regions=w.argmax(2)
    joins=json.loads(SECTIONS.read_bytes())['transitions']
    courses=[row for s in joins for row in lanes(land,s)]
    extra={}
    for join in joins:
        edge=join['edge']
        results=proposals(land,w,regions,join,n)
        sizes=[]
        for j,r in enumerate(results):
            key=f'foot{edge.lower()}{j:02d}'
            courses.append((key,*(round(t*100,2) for t in r['start']),r['yaw'],100*r['length']))
            extra[key]=dict(r,edge=edge)
            sizes.append(r['length'])
        print(edge,len(sizes),min(sizes),max(sizes),results[0]['share'],flush=True)
    PLAN.parent.mkdir(parents=True,exist_ok=True)
    with PLAN.open('w') as f:
        csv.writer(f,lineterminator='\n').writerows(courses)
    VIEWS.write_text(json.dumps(extra,indent=2)+'\n')


def analyse(label):
    _,land=atlas(PLATE)
    extra=json.loads(VIEWS.read_bytes())
    folder=SAVED/'Shots'/label
    all_rows=[]
    edges={}
    for name,plan in extra.items():
        path=folder/(name+'.csv')
        data=survey(path,land,100*plan['length'])
        data.update(mid=plan['mid'],angle=plan['yaw'])
        all_rows.append(data)
        if not data['complete'] or data['fromRegion']+data['toRegion']!=plan['edge']:continue
        edges.setdefault(plan['edge'],[]).append(data)
    def weight(data):
        return 10*min(data['shares'])-.17*min(80,data['hidden'])-.12*data['air']-.2*data['lateralM']-.18*len(data['clearing'])-.004*data['groundM']
    best={}
    for edge,routes in edges.items():
        ordered=sorted(routes,key=weight,reverse=True)
        top=ordered[0]
        print(edge,len(ordered),top['lane'],top['groundM'],top['shares'],top['hidden'],
              top['air'],len(top['clearing']))
        best[edge]=[r['lane'] for r in ordered]
    result=dict(candidates=best,all=all_rows,through=sum(d['complete'] for d in all_rows),
                km=round(sum(r['groundM'] for r in all_rows)/1000,4),
                frames=sum(r['frames'] for r in all_rows))
    print(len(best),'joins',result['through'],'through of',len(all_rows),
          result['km'],'km',result['frames'],'frames')
    (folder/'trails.json').write_text(json.dumps(result,indent=2)+'\n')
    assert set(best)=={r['edge'] for r in extra.values()}


if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('--plan',action='store_true')
    ap.add_argument('--options',type=int,default=10)
    ap.add_argument('label',nargs='?')
    args=ap.parse_args()
    if args.plan:plan(args.options)
    if args.label:analyse(args.label)
