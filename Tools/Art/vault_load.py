"""Compare realized vaults, with planted grip, angular, and surface evidence."""
import argparse
import csv
from pathlib import Path
import json
import statistics
import numpy as np

from load_stress import features
from joint_turns import chain, moments
from skin_motion import Skin, SAVED

HOME=SAVED.parent
GROUP=['sumi','sumi_meshy','guest_tide','guest_plum','guest_cider','guest_lagoon']


def observe(tag,keys):
    qa=HOME/'QA'
    with (HOME/(tag+'.csv')).open() as log:
        rows=[r for r in csv.DictReader(log) if r['part']=='climb']
    loops={r['key']:r for r in json.loads((qa/(tag+'-rings.json')).read_text())['items']}
    data=[]
    for key in keys:
        skin=Skin(tag,key)
        capture=[r for r in rows if r['skin']==key]
        hands=max(float(r[q]) for q in ['zoneR','zoneL'] for r in capture if .235<=float(r['t'])<=.363)
        depth=max(float(r['depth']) for r in capture)
        joints=chain(skin.bones)
        sample=loops[key]
        turns=[]
        cases=[]
        platforms=[]
        frames=np.isin(skin.test,[6,7,8])
        assert frames.sum()==len(capture)
        with np.load(SAVED/tag/(key+'-load.npz')) as archive:
            assert np.array_equal(skin.info,archive['info'])
            load=archive['areas']
        if sample['loops']:
            with np.load(SAVED/tag/(key+'-rings.npz')) as archive:
                assert np.array_equal(skin.info,archive['info'])
                rings=archive['results']
                labels=json.loads(archive['labels'].item())
            def sections(keep):
                values=rings[:,keep]
                a,b=np.unravel_index(values[:,:,0].argmin(),values.shape[:2])
                worst=skin.describe(int(np.flatnonzero(keep)[b]))
                return dict(low=round(100*float(values[a,b,0]),2),
                            samples=int(values.shape[0]*values.shape[1]),
                            lowAt=worst,section=labels[a]['end'],
                            folded=int(values[:,:,4].sum()),
                            low1=round(100*float(np.percentile(values[:,:,0],1)),2),
                            below25=int((values[:,:,0]<.25).sum()))
        for hz in sorted(set(map(int,skin.rate))):
            selected=skin.rate==hz
            group=[]
            for i,wall in enumerate([162,230,102]):
                idx=np.flatnonzero((skin.test==6+i)&selected)
                assert len(idx)>1
                angles=moments(skin,joints,idx)
                group.append(dict(cm=wall,hz=hz,load=features(skin,load,idx),angles=angles))
            paths=[r for r in capture if int(r['hz'])==hz]
            clause=dict(hz=hz,frames=len(paths),
                grip=max(float(r[q]) for q in ['zoneR','zoneL'] for r in paths if .235<=float(r['t'])<=.363),
                depth=max(float(r['depth']) for r in paths),
                meanLoad=round(statistics.mean(t['load']['mean'] for t in group),3),
                severe=round(statistics.mean(t['load']['severe'] for t in group),3),
                perFrame=max(t['angles']['turn']['peak'] for t in group),
                bend=max(t['angles']['flex']['peak'] for t in group))
            if sample['loops']:clause.update(sections(frames&selected))
            platforms.append(clause)
            turns.extend(t['angles'] for t in group)
            cases.extend(group)
        result=dict(actor=key,grip=hands,depth=depth,cases=cases,
                    perFrame=max(v['turn']['peak'] for v in turns),
                    local=max(v['local']['peak'] for v in turns),
                    bend=max(v['flex']['peak'] for v in turns),
                    meanLoad=round(statistics.mean(c['load']['mean'] for c in cases),3),
                    severe=round(statistics.mean(c['load']['severe'] for c in cases),3),
                    top=max(c['load']['peak'] for c in cases))
        result['rates']=platforms
        if sample['loops']:result.update(sections(frames))
        data.append(result)
    return data


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('tag',nargs='+')
    p.add_argument('--keys',nargs='+',default=GROUP)
    p.add_argument('--details',action='store_true')
    p.add_argument('--write',type=Path)
    args=p.parse_args()
    runs={}
    print('run',*[k.removeprefix('guest_') for k in args.keys],'| below25 folded p1 grip depth turn bend local mean severe peak')
    for tag in args.tag:
        runs[tag]=a=observe(tag,args.keys)
        def peak(metric):return round(max(r[metric] for r in a),2)
        def mean(metric):return round(statistics.mean(r[metric] for r in a),3)
        print(tag,*[r.get('low','-') for r in a],'|',sum(r.get('below25',0) for r in a),
            sum(r.get('folded',0) for r in a),round(statistics.mean(r['low1'] for r in a if 'low1' in r),1),
            peak('grip'),peak('depth'),peak('perFrame'),peak('bend'),peak('local'),mean('meanLoad'),
            mean('severe'),peak('top'))
        if args.details:
            for r in a:print(r['actor'],*[round(r[k],2) for k in ['low','low1','grip','depth','perFrame','bend','local','meanLoad','severe','top']])
    if args.write:
        report=dict(
            note='Runtime Unreal climb poses at the sampled frame rates on three wall heights. Distances in cm. Angles in degrees. Area of projected material rings is a folding signal, not the volume of a limb.',
            terms=dict(low='Smallest projected material ring area as percent of its bind value.',
                       low1='First percentile of that area over all measured rings and climb poses.',
                       below25='Number of ring samples retaining less than one quarter of bind area.',
                       perFrame='Largest inter-frame change in a contact joint in actor space.',
                       bend='Largest frame-to-frame change relative to a parent joint.',
                       local='Peak absolute rotation difference to a parent joint.',
                       grip='Greatest surface distance to a planted target.',
                       depth='Greatest ledge penetration among all skinned vertices.',
                       meanLoad='Mean percentage of surface with principal stretch outside 0.5 to 2.',
                       severe='Mean percentage outside one third to 3.'),
            runs=runs)
        args.write.write_text(json.dumps(report,indent=1)+'\n')


if __name__=='__main__':main()
