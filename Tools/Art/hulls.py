"""Audit all moving gimbals separately from their placement solver."""
import argparse,csv
from measure import REPORTS,ROOT,digest
from pathlib import Path
import json
from collections import defaultdict
import numpy as np

def excerpt(rec):
    if rec['clip']=='-':
        sample=dict(profile=int(rec['profile']),start=int(rec['gun']))
    else:sample=dict(clip=rec['clip'])
    return dict(**sample,hz=int(rec['hz']),frame=int(rec['frame']),visible=int(rec['visible']),bone=rec['deepest'],
        part=int(rec['part']),distance_cm=float(rec['lower_cm']))

def summarize(records):
    gap=np.asarray([float(v['lower_cm']) for v in records])
    assert np.isfinite(gap).all()
    return dict(frames=len(records),near_vertices=sum(int(v['vertices']) for v in records),
        contacts=int((gap<=0).sum()),under_5mm=int((gap<.5).sum()),
        p01_cm=round(float(np.percentile(gap,1)),4),closest=excerpt(records[gap.argmin()]))

def review(path,strict):
    with path.open() as f:
        data=list(csv.DictReader(f))
    actor=data[0]['skin']
    assert all(d['skin']==actor and float(d['scale'])>0 for d in data)
    live=[r for r in data if int(r['profile'])>=0]
    cuts=[r for r in data if int(r['profile'])<0]
    sub=defaultdict(list)
    for d in live:
        sub[int(d['hz']),int(d['profile']),int(d['gun'])].append(d)
    clips=defaultdict(list)
    for d in cuts:clips[d['clip']].append(d)
    levels=sorted({h for h,p,g in sub})
    keys={(p,g) for p in range(8) for g in range(5)}
    if strict:
        assert levels and all(all((h,p,g) in sub for p,g in keys) for h in levels)
        assert len(clips)==31
        for rows in clips.values():assert [int(x['frame']) for x in rows]==list(range(len(rows)))
    package=ROOT/'Content/Wardrobe'/(actor+'.pns')
    if strict:assert package.is_file()
    report=dict(skin=actor,sha256=digest(package) if package.is_file() else None,live_rates=levels,
                scenarios=len(sub),measured=summarize(data),live=summarize(live),
                lab=summarize(cuts) if cuts else {},library={k:summarize(v) for k,v in sorted(clips.items())})
    if data[0].get('rig_mm'):
        bounds=np.array([float(d['rig_mm']) for d in data])
        assert np.isfinite(bounds).all()
        assert all(int(r['link']) in range(4) and int(r['link_side']) in (0,1) and
                   int(r['link_part']) in (0,1,2) for r in data)
        summary=dict(frames=len(bounds),contacts=int((bounds<=0).sum()),minimum_mm=float(bounds.min()))
        for label,rows in [('lab',cuts),('live',live),('visible',[d for d in data if float(d['scale'])>=.45])]:
            if not rows:continue
            closest=min(rows,key=lambda d:float(d['rig_mm']))
            summary[label]=dict(frames=len(rows),minimum_mm=float(closest['rig_mm']),
                p01_mm=round(float(np.percentile([float(d['rig_mm']) for d in rows],1)),4),
                contacts=sum(float(r['rig_mm'])<=0 for r in rows),hz=int(closest['hz']),
                frame=int(closest['frame']),clip=closest['clip'],profile=int(closest['profile']),
                starting_gun=int(closest['gun']),visible=int(closest['visible']),
                tested_part=['case','magazine','slide'][int(closest['link_part'])],
                link=['cylinder','upper rod','foot peg','knuckle'][int(closest['link'])],
                side='LR'[int(closest['link_side'])])
        report['cradle']=summary
        print(actor,'suspension',len(data),'frames',summary['contacts'],'contacts',
              'min',summary['visible']['minimum_mm'],'mm at 45% scale and up')
        if strict:assert summary['contacts']==0
    m=report['measured']
    print(actor,len(sub),'trials',len(clips),'clips',len(data),'frames',m['contacts'],'contacts','closest',m['closest'])
    return report

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('labels',nargs='+')
    p.add_argument('--publish')
    args=p.parse_args()
    base=ROOT/'Saved/QA'
    doc=dict(field=digest(base/'Hulls.bin'),resolution_cm=.217,quantization_cm=.0625,cutoff_cm=3.5,
        method='Check the skinned vertices against the housing, moving carrier and slide. The articulated connector itself is intentionally inside the skin. Skip only blocks outside conservative bounds. Positive distances are exterior. Report distances up to 3.5 cm. Each lab clip is interpolated at approximately 60 Hz. Live tests include all stages of the draw above one percent scale.',
        trials=[])
    for label in args.labels:
        paths=sorted(base.glob(label+'-*-hull.csv'))
        assert paths,label
        doc['trials'].extend(review(p,args.publish) for p in paths)
    if any('cradle' in t for t in doc['trials']):
        doc['cradle_method']=('Measure both rods, both pegs and both knuckles against all three gear parts each frame. '
            'Capsules around the moving links include room for trim. The two receiver studs deliberately seat in the case. '
            'The shortest reported distance is an estimate from the signed distance grid. Visible summaries exclude the '
            'smallest phases of a disappearing weapon. Lab and live totals include them.')
    if args.publish:
        unique=set(t['skin'] for t in doc['trials'])
        assert len(unique)==len(doc['trials'])
        (REPORTS/(args.publish+'.json')).write_text(json.dumps(doc,indent=2)+'\n')
