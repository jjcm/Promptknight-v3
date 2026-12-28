"""Compare the same simulated aim errors with fixed damage and size-adjusted damage.

The game estimates probability mass over the whole projected surface including
visibility/depth. Trials use the per-skin profiles once per skin.
"""
import csv,statistics,json,argparse
from collections import defaultdict
from pathlib import Path
from measure import REPORTS,ROOT
SAMPLES=ROOT/'Saved'/'AreaSamples'

def build(label,report):
    readings=list(csv.DictReader((REPORTS/(label+'.csv')).open()))
    rows=[]
    stats=defaultdict(list)
    for key in readings:
        name=key['skin']
        if name=='standard':break
        examples=list(csv.DictReader((SAMPLES/(name+'.csv')).open()))
        assert len(examples)==24*12*2*3
        mean=lambda k:statistics.mean(float(row[k]) for row in examples)
        assert abs(mean('body_cm2')-float(key['body_cm2']))<.02
        assert abs(mean('head_cm2')-float(key['head_cm2']))<.02
        for gust in ['12','31','62']:
            for aim in ['center','head']:
                trial=[row for row in examples if (row['sigma_cm'],row['aim'])==(gust,aim)]
                assert len(trial)==288
                body=statistics.mean(float(s['body_p']) for s in trial)
                head=statistics.mean(float(s['critical_p']) for s in trial)
                assert all(float(s['body_p'])+float(s['critical_p'])<=1.00002 for s in trial)
                fixed=body+head*1.57
                adjusted=body*float(key['body_mult'])+head*float(key['crit_mult'])
                stats[aim,gust].append((fixed,adjusted))
                rows.append(dict(skin=name,aim=aim,sigma_cm=int(gust),body_p=round(body,6),
                                 head_p=round(head,6),baseline_x=round(fixed,6),adjusted_x=round(adjusted,6)))
                if aim=='center' and gust=='31':
                    print(f'{name:20s} hits {100*(body+head):4.1f}% fixed {fixed:.3f} scaled {adjusted:.3f}')
    assert rows
    summary=[]
    for (aim,gust),results in stats.items():
        def cv(xs):return statistics.pstdev(xs)/statistics.mean(xs)
        fixed,scaled=map(cv,zip(*results))
        summary.append(dict(aim=aim,sigma_cm=int(gust),baseline_cv=round(fixed,6),adjusted_cv=round(scaled,6)))
        print(f'{aim:9s} {gust:2s} cm  variation {fixed*100:5.2f}% -> {scaled*100:5.2f}%')
    with (REPORTS/(report+'.csv')).open('w') as f:
        writer=csv.DictWriter(f,fieldnames=list(rows[0]))
        writer.writeheader();writer.writerows(rows)
    (REPORTS/(report+'.json')).write_text(json.dumps(dict(trials=rows,dispersion=summary),indent=2)+'\n')
if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('source',nargs='?',default='Balance')
    ap.add_argument('dest',nargs='?',default='Spread')
    opts=ap.parse_args()
    build(opts.source,opts.dest)
