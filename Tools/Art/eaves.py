"""Measure seating and sightlines during the island vehicle run.

Use a rendered -NightExercise=survey -NightAscent -NightEaves -NightNoFrames
run. The NullRHI variant omits some architectural trim. Each lens has its
own spring state. We use the same driver path and panel health for all of
them, and test both sides of every currently standing architectural face.
"""
from pathlib import Path
import argparse, json
import numpy as np

ROOT=Path(__file__).resolve().parents[2]
def source(tag):
    folder=ROOT/'Saved/Shots'/tag
    records={}
    for path in sorted(folder.glob('*_roof.csv')):
        rows=np.loadtxt(path,delimiter=',',skiprows=1)
        assert np.isfinite(rows).all()
        chairs=1+int(max(rows[:,6]))
        times=len(np.unique(rows[:,0]))
        grid=rows.reshape(times,-1,chairs,rows.shape[-1])
        assert grid.shape[1] in (36,72)
        assert len(np.unique(grid[0,:,0,4:6],axis=0))==grid.shape[1]
        assert np.array_equal(np.unique(rows[:,0]),grid[:,0,0,0])
        records[path.stem[:-5]]=grid
    assert records,tag
    return records

def review(a):
    f,n,s,_=a.shape
    assert np.array_equal(a[0,0,:,6],np.arange(s))
    assert np.all(a[:,:,:,4:6]==a[0,:,:,4:6])
    assert np.all((a[:,:,:,15]<=a[:,:,:,14])&(a[:,:,:,14]<=a[:,:,:,13]))
    arm=a[:,:,0,7:10]
    step=np.linalg.norm(np.diff(arm,axis=0),axis=-1)
    tilt=np.abs(np.diff(a[:,:,0,10],axis=0))
    inside=a[:,:,:,13]
    seen=a[:,:,:,14]
    return dict(views=f*n,seatFrames=f*n*s,fullyOut=int((inside==0).sum()),
        noneClear=int((seen==0).sum()),trimBlocked=int((inside>seen).sum()),
        seatsClipped=int((inside<6).sum()),noHead=int((a[:,:,:,15]==0).sum()),
        cameraNear=int((a[:,:,:,16]<54.).sum()),
        someSeatLost=int((seen==0).any(axis=-1).sum()),
        allSeatsLost=int((seen==0).all(axis=-1).sum()),
        jumpsOver1m=int((step>100.).sum()),pitchOver10=int((tilt>10.).sum()),
        maxStepCm=round(float(step.max()),2),maxPitch=round(float(tilt.max()),2))

def summary(d):
    by_route={k:review(a) for k,a in d.items()}
    totals={k:(max if k.startswith('max') else sum)(v[k] for v in by_route.values()) for k in next(iter(by_route.values()))}
    return dict(overall=totals,routes=by_route)

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('tag',nargs='+')
    ap.add_argument('--out',type=Path)
    ap.add_argument('--each',action='store_true')
    args=ap.parse_args()
    runs={}
    first=None
    for tag in args.tag:
        data=source(tag)
        if first is None:first=data
        else:
            assert data.keys()==first.keys()
            for k in data:
                assert np.array_equal(data[k][:,:,:,:7],first[k][:,:,:,:7]),(tag,k,'routes changed')
        record=summary(data)
        print(tag,record['overall'])
        if args.each:
            for k,w in record['routes'].items():print(k,*(w[key] for key in ('noneClear','trimBlocked','seatsClipped','noHead','jumpsOver1m','pitchOver10','maxStepCm','maxPitch')))
        runs[tag]=record
    if args.out:args.out.write_text(json.dumps(runs,indent=2)+'\n')
