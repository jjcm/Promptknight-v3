"""Review individual supports in 60 Hz Unreal animation probes.

Run -NightDetail -NightGun=1 -NightDetailGun=1 with -NightMatrix, -NightStress
and -NightScenario=12. Supply the resulting Saved/QA directory. A moving
foot is compared at the same point on its sole on consecutive poses.
"""
from pathlib import Path
from collections import defaultdict
import argparse
import hashlib
import json

import numpy as np
from matrix import ALL_PROFILES
from roster import expected_cast,ROOT


PROFILES=ALL_PROFILES+['Pivot']
DT=1/60
REPORT=ROOT/'Proof/Validation'
FIELDS=('floor','skate')
KEYS=('actor','profile','foot','frame')


def load(path,tag,profile):
    raw=path.read_bytes()
    fields=raw.partition(b'\n')[0].decode().strip().split(',')
    feet=sum(k.startswith('load') and k[4:].isdigit() for k in fields)
    numeric=['frame','seconds','speed_x','speed_y','air','cycle']
    numeric+=[f'{k}{i}' for i in range(feet) for k in ('load','slide','height','shift')]
    data=np.loadtxt(path,delimiter=',',skiprows=1,usecols=[fields.index(k) for k in numeric])
    if (not np.isfinite(data).all() or data.shape!=(720,len(numeric)) or
        not np.array_equal(data[:,0],np.arange(720)) or
        not np.allclose(data[:,1],data[:,0]*DT,rtol=0,atol=.00001)):
        raise ValueError(f'Invalid pose trace {path}')
    frame,t,x,y,air,phase=data[:,:6].T
    load,slide,height,reach=data[:,6:].reshape(720,feet,4).transpose(2,0,1)
    if (load<0).any() or (load>1.001).any() or (slide<0).any():
        raise ValueError(f'Invalid support measurement {path}')
    valid=(air==0)
    if profile in (4,6):valid&=(t<7.27)
    moving=(np.hypot(x,y)>100)|(profile==12)
    # The detail stream records loads rounded to four decimal places.
    locked=load>.96
    plant=locked & valid[:,None]
    ski=plant & np.vstack([np.zeros(feet,dtype=bool),locked[:-1]]) & moving[:,None]
    records={}
    for name,mask,values in [('floor',plant,height),('skate',ski,slide)]:
        samples=values[mask]
        peak={}
        if len(samples):
            i,j=map(int,np.unravel_index(np.argmax(np.where(mask,np.abs(values),-1)),mask.shape))
            peak=dict(actor=tag,profile=profile,foot=j,frame=i,seconds=float(t[i]),
                      phase=float(phase[i]),support=float(load[i,j]),height_cm=float(height[i,j]),
                      slide_cm=float(slide[i,j]),correction_cm=float(reach[i,j]),
                      speed_cm_s=round(float(np.hypot(x[i],y[i])),3))
        records[name]=(samples,peak)
    return records,feet,hashlib.sha256(raw).hexdigest()


def summary(items):
    result={}
    for key in FIELDS:
        mags=np.abs(np.concatenate([record[key][0] for record in items]))
        out=dict(samples=len(mags))
        if len(mags):
            out.update(dict(zip(('median','p95','p99','p999','max'),
                           np.quantile(mags,[.5,.95,.99,.999,1.]).round(5).tolist())))
            out['over_1cm']=int((mags>1).sum())
            out['over_3cm']=int((mags>3).sum())
            out['worst']=max((pair[key] for pair in items if pair[key][1]),
                             key=lambda p:np.abs(p[0]).max())[1]
        result[key]=out
    return result


def read(folder,cast,profiles=range(13)):
    groups=defaultdict(list)
    cases={}
    for tag in sorted(cast):
        rig=json.loads((REPORT/'Mallet'/(tag+'.json')).read_text())['rig']
        shots={}
        counts=set()
        for profile in profiles:
            name=tag+('-drive.csv' if not profile else f'-drive-{profile}-1.csv')
            trial,feet,digest=load(folder/name,tag,profile)
            counts.add(feet)
            shots[profile]=dict(**summary([trial]),sha256=digest)
            for group in ('all','rig/'+rig,'skin/'+tag,'action/'+str(profile)):
                groups[group].append(trial)
        if len(counts)!=1:raise ValueError(f'Foot count changed during a trial for {tag}')
        cases[tag]=dict(rig=rig,soles=feet,clips=shots)
    return dict(hz=60,weapon='SMG',skin_count=len(cases),actions={k:PROFILES[k] for k in profiles},
                frames=len(cases)*len(profiles)*720,
                method='Absolute ground error in cm under each support loaded above 96%. Slide compares the same point on the sole in two consecutive loaded poses, in world space, at speeds over 1 m/s or during a pivot. Each foot contributes separately. Values are rounded to 0.0001 cm by Unreal. Flight and the final win and loss sequences are excluded. Actors without soles have no contact samples.',
                groups={k:summary(v) for k,v in groups.items()},skins=cases)


def display(doc,count):
    for key in FIELDS:
        m=doc['groups']['all'][key]
        print(key,{a:v for a,v in m.items() if a!='worst'})
        samples=[(item[key].get('max',0),item[key]['worst']) for skin in doc['skins'].values()
            for item in skin['clips'].values() if item[key]['samples']]
        for err,s in sorted(samples,key=lambda item:-item[0])[:count]:
            print(' ',round(err,3),*(s[i] for i in KEYS),'phase',s['phase'],'step',s['slide_cm'],'floor',s['height_cm'])


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder',type=Path)
    parser.add_argument('--actors',nargs='+')
    parser.add_argument('--profiles',nargs='+',type=int,choices=range(len(PROFILES)))
    parser.add_argument('--top',type=int,default=5)
    parser.add_argument('--out',type=Path)
    args=parser.parse_args()
    skins=expected_cast()
    if args.actors and not set(args.actors)<=skins:parser.error('Unknown skin')
    content=read(args.folder,args.actors or skins,args.profiles or range(len(PROFILES)))
    display(content,args.top)
    if args.out:
        if REPORT in args.out.resolve().parents and (args.profiles or args.actors):
            parser.error('Use the entire wardrobe and profile set for publication')
        args.out.write_text(json.dumps(content,indent=2,allow_nan=False)+'\n')
