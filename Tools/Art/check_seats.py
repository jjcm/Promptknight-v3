"""Measure cabin contact in a 30 Hz lock-to-lock sweep in the Unreal rig.

Use -NightCheck -NightStunts -NightCabinSurvey -NightAllVertices
-NightRequireTakes -NightHz=30 with the complete -NightCast list.
Use -NightFixedSeat on the baseline run with the same build and settings.
"""
import argparse
import csv
from collections import defaultdict
import json
from pathlib import Path
from statistics import median
from roster import ROOT, expected_cast

SAVED=ROOT/'Saved'


def record(tag):
    assert tag.isalnum()
    assert 'Night check completed OK' in (SAVED/(tag+'.log')).read_text(errors='replace')
    members=defaultdict(list)
    reach=defaultdict(list)
    with (SAVED/(tag+'.csv')).open() as f:
        for row in csv.DictReader(f):
            assert row['hz']=='30' and row['part']=='steer' and int(row['inside'])==0
            reach[row['skin']].append(row)
    with (SAVED/(tag+'-cabin.csv')).open() as f:
        for row in csv.DictReader(f):
            members[row['skin']].append(row)
    assert set(reach)==set(members)==expected_cast()
    report={}
    for actor,rows in members.items():
        assert len(rows)==len(reach[actor])==52
        assert min(float(x['turn']) for x in rows)<-.99 and max(float(x['turn']) for x in rows)>.99
        for i,(x,r) in enumerate(zip(rows,reach[actor])):
            assert int(x['frame'])==int(r['frame'])==i
            assert x['points']==r['points'] and int(x['points'])>2000
            assert x['kind']==r['rig']
            assert 0<=int(x['critical_hits'])<=int(x['rim_hits'])<=int(x['points'])
        setup={}
        for k in ['shift','pad','folded','recess','runner','pitch']:
            vals={float(r[k])for r in rows}
            assert len(vals)==1
            setup[k]=vals.pop()
        def low(k):
            return min(float(r[k])for r in rows)
        def high(k):
            return max(float(r[k])for r in rows)
        def counts(k):
            hits=[int(r[k+'_hits'])for r in rows]
            return dict(samples=sum(hits),frames=sum(v>0 for v in hits),
                        peak_per_thousand=round(max(1000*v/int(r['points'])for v,r in zip(hits,rows)),3))
        grips=[float(r['zone'+side])for r in reach[actor] for side in ('L','R')]
        assert min(grips)>=0 or max(grips)==-1
        report[actor]=dict(kind=rows[0]['kind'],setup=setup,frames=len(rows),
            points=sum(int(r['points'])for r in rows),min_height_cm=low('low'),
            cushion_gap_cm=round(median(float(r['clearance'])for r in rows),2),min_gap_cm=low('clearance'),
            max_grip_gap_cm=max(grips) if max(grips)>=0 else None,
            max_dashboard_cm=high('dash'),max_back_cm=high('back'),max_cushion_cm=high('under'),
            contacts={k:counts(k) for k in ('rim','critical','back','under')})
    items=report.values()
    summary=dict(actors=len(report),frames=sum(r['frames'] for r in items),points=sum(r['points']for r in items),
                 max_grip_gap_cm=max(r['max_grip_gap_cm']or 0 for r in items),
                 lowest_skin_cm=min(r['min_height_cm']for r in items),
                 max_dashboard_cm=max(r['max_dashboard_cm']for r in items))
    for key in ('rim','critical','back','under'):
        summary[key]={n:sum(r['contacts'][key][n]for r in items)for n in ('samples','frames')}
        summary[key]['actors']=sum(r['contacts'][key]['frames']>0 for r in items)
    return dict(summary=summary,performers=report)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('tag')
    p.add_argument('--fixed')
    p.add_argument('--out',type=Path)
    args=p.parse_args()
    data=record(args.tag)
    data.update(method='52 frames in each fitted rig at 30 Hz. Sweep the wheel to both stops and back, from idle to 80% throttle. Count deformed surface vertices inside the wheel, backrest and cushion proxies. The wheel excludes the grasping chains. Critical is the subset with at least half critical weight. The dashboard includes the toe board under the bonnet. Counts are point samples, not square centimetres. The separate travel test covers mechanical cuffs and six clock rates.')
    print('Fitted',data['summary'])
    if args.fixed:
        base=record(args.fixed)
        assert all(not any(d['setup'].values())for d in base['performers'].values())
        for actor,m in data['performers'].items():
            assert base['performers'][actor]['points']==m['points']
        data['fixed_seat']=base
        print('Fixed ',base['summary'])
    if args.out:
        args.out.write_text(json.dumps(data,indent=2)+'\n')


if __name__=='__main__':
    main()
