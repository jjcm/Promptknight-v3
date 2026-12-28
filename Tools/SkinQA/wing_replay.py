"""Compare two verified chicken exports without altering the historical cast."""
import argparse
import json
from pathlib import Path
import sys
from types import SimpleNamespace

import numpy as np

sys.path.insert(0,str(Path(__file__).resolve().parent))
import report
import study
from finish_compare import decode
from production_checkpoint import write
import beats
import inspect_motion
import palmfit
from production_quality import EDGE_MIN,EDGE_MAX


def summary(records):
    return dict(checked=len(records),lowest_p01=min(q['p01'] for q in records.values()),
                highest_p99=max(q['p99'] for q in records.values()),
                warnings=[k for k,row in records.items()
                          if row['p01']<EDGE_MIN[0] or row['p99']>EDGE_MAX[0]],
                holds={k:v for k,v in records.items()
                       if k.startswith('aim_') or k in ('sniper','carry_sniper')})


def compare(root,baseline,candidate):
    item=study.cases()['chicken']
    key=study.request(item)['id']
    def fetch(suffix):
        record=report.measure(root,item,suffix)
        if record['status']!='ready' or not all(k in record for k in ('drive','hammer','unreal')):
            raise ValueError('Verify the synthetic chicken and its native tests first')
        folder=root/'cases'/record['run']
        return folder,record,decode(folder,key)
    source,left,(bones,before,clips)=fetch(baseline)
    dest,right,(again,after,updated)=fetch(candidate)
    if (bones!=again or clips!=updated or len(clips)!=51 or
            any(report.read(source/f)!=report.read(dest/f) for f in
                ('motion-complete.json','spec.json','binding.json','tracking.json'))):
        raise ValueError('Changed performance or motion source')
    gate=report.read(dest/'Export'/(key+'.wing.json'))
    if not gate or not gate['applied'] or gate['retained']['warnings'] or gate['package']['warnings']:
        raise ValueError('Missing final edge verification')
    n=len(before['v'])
    count=len(after['v'])-n
    extra=len(after['f'])-len(before['f'])
    if (count!=gate['added'] or count<=0 or extra<=0 or not np.array_equal(before['tex'],after['tex'])
            or any(not np.array_equal(before[k],after[k][:len(before[k])]) for k in ('v','uv','f'))):
        raise ValueError('Unexpected geometry or paint change')
    h=report.read(source/'Binds'/'Local'/key/'rig.json')['size'][2]
    names=[b[0] for b in bones]
    def actor(m):
        a=SimpleNamespace(kind='biped',surface=lambda:m,h=h,names=names,
                          index={s:i for i,s in enumerate(names)},p=np.asarray([b[2] for b in bones]))
        mass=np.zeros((len(m['v']),len(names)),int)
        np.add.at(mass,(np.arange(len(m['v']))[:,None],m['joints']),np.rint(255.*m['weights']).astype(int))
        return a,mass
    a,u=actor(before)
    b,v=actor(after)
    if not np.array_equal(u[:,names.index('head')],v[:n,names.index('head')]):
        raise ValueError('Changed head assignment')
    changed=(u!=v[:n]).any(1)
    palms=[]
    for k in range(2):
        x,s=palmfit.samples(a,k)
        y,t=palmfit.samples(b,k)
        if not (len(x) and np.array_equal(x,y) and np.array_equal(s,t) and not changed[x].any()):
            raise ValueError('Grip surface changed')
        palms.append(len(x))
    old=inspect_motion.edge_sample(a)
    full=inspect_motion.edge_sample(b)
    records={}
    for tag,model,sample in [('original',a,old),('retained',b,old),('final',b,full)]:
        rows={}
        for name,clip in sorted(clips.items()):
            p,r,_=beats.unpack(bones,clip)
            frames=len(clip[3])
            d=inspect_motion.stretch(model,p[:frames],r[:frames],sample=sample)
            rows[name]={k:d[k] for k in ('p01','p99')}
        records[tag]=summary(rows)
        if tag!='original' and records[tag]['warnings']:
            raise ValueError('Decoded package crossed an advisory threshold')
    drive=right['drive']
    hammer=right['hammer']
    return dict(tracks=len(clips),identical_tracks=len(clips),new_films=0,
                original_vertices=n,weight_changes=int(changed.sum()),vertices_added=count,triangles_added=extra,
                identical_grip_samples=palms,original_uv_and_paint=True,original_head_weights=True,
                edge_sample=len(old[0]),edges=records,
                native=dict(travel_frames=right['unreal']['frames'],travel_vertices=right['unreal']['surface_samples'],
                            drives=drive['combinations'],driver_frames=drive['frames'],drive_failures=drive['failures'],
                            strikes=hammer['contacts']['swings'],misses=hammer['contacts']['misses'],
                            melee=hammer['surface']))


if __name__=='__main__':
    pa=argparse.ArgumentParser(description=__doc__)
    pa.add_argument('root',type=Path)
    pa.add_argument('--original',default='spur')
    pa.add_argument('--candidate',default='covert')
    pa.add_argument('--output',type=Path)
    args=pa.parse_args()
    results=compare(args.root.resolve(strict=True),args.original,args.candidate)
    if args.output:write(args.output,results)
    else:print(json.dumps(results,indent=2,allow_nan=False))
