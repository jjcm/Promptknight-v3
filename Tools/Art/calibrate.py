"""Replay the first tuning set and publish the newer, independent skins separately.

No mesh edits or weapon-dependent fitting. The probabilities here are Unreal's
integrated Gaussian hit masks, not empirical player match outcomes.
"""
from pathlib import Path
import csv, json, math, statistics
from measure import REPORTS, digest

folder=REPORTS/'Calibration'
original=folder/'Curve13'
variants={'previous':[.24,.35,.60,.85,.58], 'shipped':[.20,.30,.60,1.20,.50]}


def scale(row,large,small,big_head,tiny_head,share):
    b,h=map(float,[row['body_cm2'],row['head_cm2']])
    def adjust(reference,x,m,minimum,maximum,power):
        limit=m-minimum if x>reference else maximum-m
        return m+limit*math.tanh(power*math.log(reference/max(x,1.0))/limit)
    body=adjust(5500,b,1,.46,1.45,large if b>5500 else small)
    crit=adjust(790,h,1.57,1.068,3.16,big_head if h>790 else tiny_head)
    excess=max(0,1.05*body-crit)
    return body-share*excess/1.05,crit+(1-share)*excess


def replay(root):
    with (root/'Balance.csv').open() as f:
        rows=list(csv.DictReader(f))
    assert [r['skin'] for r in rows[-5:]]==['standard','large','small','broad_tiny_head','little_big_head']
    chosen='previous' if root==original else 'shipped'
    for row in rows:
        body,head=scale(row,*variants[chosen])
        assert abs(float(row['body_mult'])-body)<.000004 and abs(float(row['crit_mult'])-head)<.000004,row
    roster={r['skin']:r for r in rows[:-5]}
    results={}
    with (root/'Spread.csv').open() as f:
        for trial in csv.DictReader(f):
            actor=trial['skin']
            views=results.setdefault((trial['aim'],int(trial['sigma_cm'])),{})
            zone=roster[actor]
            damage={'fixed':(1,1.57),**{k:scale(zone,*p) for k,p in variants.items()}}
            assert actor not in views
            views[actor]={name:float(trial['body_p'])*b+float(trial['head_p'])*h for name,(b,h) in damage.items()}
            assert abs(views[actor][chosen]-float(trial['adjusted_x']))<.000004
    assert len(results)==6 and all(v.keys()==roster.keys() for v in results.values())
    return roster,results


def group(name,keys,sim):
    tests=[]
    for (point,sigma),results in sim.items():
        summary={}
        for variant in ['fixed',*variants]:
            values=[results[skin][variant] for skin in keys]
            mean=statistics.mean(values)
            summary[variant]=dict(expected_per_shot=mean,coefficient_of_variation=statistics.pstdev(values)/mean,
                                  min=min(values),max=max(values))
        tests.append(dict(aim=point,sigma_cm=sigma,damage=summary))
    print(name,len(keys),[round(100*r['damage']['shipped']['coefficient_of_variation'],2) for r in tests])
    return dict(label=name,skins=keys,results=tests)


if __name__=='__main__':
    known,before=replay(original)
    full,latest=replay(REPORTS)
    after=[k for k in full if k not in known]
    tests=[group('tuning',list(known),before),group('all',list(full),latest),
           group('trellis_only',[k for k in full if not k.endswith('_meshy')],latest)]
    if len(after)>=2:
        tests.append(group('later_skins',after,latest))
    doc=dict(method='Population standard deviation of expected damage, divided by its mean across skins. Each of the 288 combat views has the same weight. Includes misses, before shields and range. Fixed uses 1 and 1.57. Other curves include the 5 percent critical premium. No target is counted twice in a group.',
             caveat='The tuning set helped select these slopes. Its results are descriptive. Later skins exclude the tuning set. Real player aim, movement, cover and lag can change the results.',
             parameter_order=['large body','small body','large head','small head','body share of premium adjustment'],
             parameter_sets=variants,tuning_inputs=[digest(original/name) for name in ['Balance.csv','Spread.csv']],
             release_inputs=[digest(REPORTS/name) for name in ['Balance.csv','Spread.csv']],groups=tests)
    (folder/'Comparison.json').write_text(json.dumps(doc,indent=2)+'\n')
