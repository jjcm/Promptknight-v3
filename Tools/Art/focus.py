"""Cross-check aiming models against the original silhouette study.

Keep the same uncertainty in world units for every rig. A ray at a pixel
centre is recorded separately from the probability of a hit under spread.
"""
import argparse,csv,json,statistics
from pathlib import Path
from measure import ROOT,REPORTS,digest

AIMS=('center','head','anchor','body_core','head_core')
SIGMA=(12,31,62)

def cv(values):
    return statistics.pstdev(values)/statistics.mean(values)

def study(publish=False):
    data=ROOT/'Saved/FocusSamples'
    ref=REPORTS/'Balance.csv'
    original=list(csv.DictReader((REPORTS/'Spread.csv').open()))
    fit={s['skin']:s for s in csv.DictReader(ref.open())}
    keys=list(dict.fromkeys(r['skin'] for r in original))
    results={}
    for key in keys:
        source=data/(key+'.csv')
        rows=list(csv.DictReader(source.open()))
        assert len(rows)==288*len(AIMS)*len(SIGMA)
        rates=fit[key]
        for field in ('body_cm2','head_cm2'):
            assert abs(statistics.mean(float(r[field]) for r in rows)-float(rates[field]))<.022
        body=float(rates['body_mult'])
        crit=float(rates['crit_mult'])
        probes={}
        for aim in AIMS:
            weighted={}
            for spread in SIGMA:
                cases=[r for r in rows if r['aim']==aim and int(r['sigma_cm'])==spread]
                assert len(cases)==288
                assert len(set((r['pose'],r['yaw_deg'],r['pitch_deg']) for r in cases))==288
                p=statistics.mean(float(r['body_p']) for r in cases)
                h=statistics.mean(float(r['critical_p']) for r in cases)
                assert all(0.<=float(r['body_p'])+float(r['critical_p'])<1.00002 for r in cases)
                if aim in AIMS[:2]:
                    old=next(r for r in original if r['skin']==key and r['aim']==aim and int(r['sigma_cm'])==spread)
                    assert abs(float(old['body_p'])-p)<.000001 and abs(float(old['head_p'])-h)<.000001
                counts={q:sum(r['axis']==q for r in cases) for q in ('head','body','miss')}
                assert sum(counts.values())==288
                if aim=='body_core':assert counts['body']==288
                if aim=='head_core':assert all(r['axis']=='head' or float(r['head_cm2'])==0. for r in cases)
                weighted[spread]=dict(body_probability=round(p,6),head_probability=round(h,6),
                        fixed=round(p+1.57*h,6),scaled=round(p*body+h*crit,6))
            probes[aim]=dict(axis=counts,by_sigma=weighted)
        results[key]=dict(poses=24,views=12,aims=probes,table=digest(source))
    cohorts={'all':keys,'playable':[k for k in keys if not k.endswith('_meshy')]}
    summary={}
    for name,items in cohorts.items():
        values={}
        for mode in AIMS:
            by=[results[k]['aims'][mode] for k in items]
            count={t:sum(x['axis'][t] for x in by) for t in ('head','body','miss')}
            stats={s:{field:round(cv([r['by_sigma'][s][field] for r in by]),6)
                   for field in ('fixed','scaled')} for s in SIGMA}
            values[mode]=dict(axis=count,coefficient_of_variation=stats)
            print(name,mode,'empty',count['miss'],'of',sum(count.values()),
                  ', '.join('%.1f→%.1f%%'%(p['fixed']*100,p['scaled']*100) for p in stats.values()))
        summary[name]=values
    for key in ('guest_viper','guest_moss','sumi','guest_bulk','guest_pea'):
        if key not in results:continue
        print(key,'empty, expected scaled damage at 12cm')
        print('  '+'  '.join(f'{m} {q["axis"]["miss"]} {q["by_sigma"][12]["scaled"]:.2f}' for m,q in results[key]['aims'].items()))
    if publish:
        report=dict(actors=len(results),inputs=digest(ref),
               method='Each axis is cast through the pixel nearest to the requested point. Fixed and scaled damage include misses under a circular Gaussian aim error in centimetres at the target plane. One independent projection per pose and view. No cover or human reaction is modelled.',
               aims=dict(center='Visible silhouette centroid',head='Visible critical centroid',
                         anchor='Anatomical aim point used by the bots before aim error',
                         body_core='Largest inscribed visible body region, estimated by chamfer distance',
                         head_core='Largest inscribed visible critical region, estimated by chamfer distance'),
               hidden_head='If there are no visible head pixels, both head tests fall back to the silhouette centroid.',
               dispersion=summary,results=results)
        (REPORTS/'Focus.json').write_text(json.dumps(report,indent=2)+'\n')

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--publish',action='store_true')
    study(**vars(parser.parse_args()))
