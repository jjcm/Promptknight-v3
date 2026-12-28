"""Audit live weapon contact. A wrist pin by itself cannot detect a floating glove."""
from pathlib import Path
import numpy as np
import argparse,json,hashlib
from measure import REPORTS,ROOT,digest
from matrix import PROFILES,ARMS

def stats(lines):
    if not len(lines):return None
    far=lines[:,8].argmax();deep=lines[:,8].argmin()
    def pick(j):
        hz,profile,gun,frame,weapon=map(int,lines[j,:5])
        return dict(scenario=PROFILES[profile],starting_weapon=ARMS[gun],visible=ARMS[weapon],
                    frame=frame,hz=hz,time=round(frame/hz,5),distance_cm=float(lines[j,8]))
    return dict(samples=len(lines),farthest=pick(far),deepest=pick(deep),
            separated=int(np.sum(lines[:,8]>.7)),deep_area_cm2_p95=round(float(np.percentile(lines[:,10],95)),2),
            contact_cm2_median=round(float(np.median(lines[:,9])),2),
            depth_cm_p95=round(float(np.percentile(-lines[:,8],95)),3))

def summarize(path,scope):
    with path.open() as f:
        header=f.readline().strip()
        count=len(header.split(','))-1
        assert count in (12,16) and header.split(',')[6:13]==['release','hand','count','min_cm','touch_cm2','deep_cm2','scale']
        key=f.readline().split(',')[0]
    lines=np.loadtxt(path,delimiter=',',skiprows=1,usecols=range(1,count+1))
    assert lines.shape[1]==count and np.isfinite(lines).all()
    assert len(lines)%2==0 and (lines[:,6]==np.arange(len(lines))%2).all()
    assert (lines[::2,:6]==lines[1::2,:6]).all()
    assert np.all((lines[:,6:8]>=0)&(lines[:,7:8]>0))
    seen=np.unique(lines[:,:3],axis=0)
    rates=np.unique(lines[:,0]).astype(int)
    complete=len(seen)==len(rates)*len(PROFILES)*5 and (lines[:,1].max()==len(PROFILES)-1) and (lines[:,2].max()==4)
    if scope and not complete:raise ValueError('Incomplete weapon rehearsal for '+key)
    full=np.array([lines[lines[:,4]==k,11].max(initial=0.) for k in range(5)])
    scale=lines[:,11]/full[lines[:,4].astype(int)]
    frames=lines[::2]
    record=dict(key=key,rates=rates.tolist(),scenarios=len(seen),armed_frames=len(frames),raw=digest(path))
    for hand,label in enumerate(['trigger','support']):
        grab=lines[:,6]==hand
        deployed=scale>.992
        holding=grab&deployed&((hand==0)|(lines[:,5]<.012))
        assert np.all(lines[grab,7]==lines[grab,7][0])
        record[label]=dict(vertices_per_frame=int(lines[grab,7][0]),
             held=stats(lines[holding]),release=stats(lines[grab&deployed&~holding]),
             forming=stats(lines[grab&~deployed]))
        if count==16 and hand:
            assert ((lines[:,12:14]>=0.)&(lines[:,12:14]<=1.)).all()
            engaged=grab&deployed&(lines[:,12]>.18)
            cell=lines[engaged].copy()
            if len(cell):
                cell[:,8:10]=cell[:,14:16]
                # Deep area for the carrier alone isn't present in the replay.
                record['reload']=stats(cell)
                del record['reload']['deep_area_cm2_p95']
                print(key,'carrier',len(cell),'gaps',record['reload']['separated'],'furthest',record['reload']['farthest']['distance_cm'],
                    'deepest',record['reload']['deepest']['distance_cm'])
        h=record[label]['held']
        print(key,label,h['samples'],'gaps',h['separated'],'furthest',h['farthest']['distance_cm'],
              'depth',h['deepest']['distance_cm'],'p95',h['depth_cm_p95'],'p95 area',h['deep_area_cm2_p95'],
              'at',h['deepest']['scenario'],h['deepest']['visible'],h['deepest']['time'])
    return record
if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('label',nargs='+')
    ap.add_argument('--publish')
    args=ap.parse_args()
    folder=ROOT/'Saved/QA'
    out=dict(cell_cm=.217,field=digest(folder/'Sockets.bin'),distance_precision_cm=.0625,
             method='Skinned wrist and palm or last four tentacle links. Positive is outside. '
             'A held frame needs at least 99.2% of deployed scale. Support release begins at 0.012. '
             'Reload samples measure only the moving carrier above 18% of travel. '
             'A gap exceeds 0.7 cm on every sampled vertex. Deep area uses the bind area of vertices more than 1 cm inside.',
             trials=[])
    for label in args.label:
        files=sorted(folder.glob(label+'-*-touch.csv'))
        assert files,label
        out['trials'].extend(summarize(p,args.publish) for p in files)
    if args.publish:
        (REPORTS/(args.publish+'.json')).write_text(json.dumps(out,indent=2)+'\n')
