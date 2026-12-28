"""Measure camera travel on the real, fixed-tick ACharacter stair courses.

Use -NightVisit=WALK -NightLenses -NightFly -NightHz=30 -NightOut=NAME
to repeat a route in-game. Compare pose-identical lens settings with
.venv/bin/python Tools/Art/visits.py NAME. Measurements include turns.
"""
from pathlib import Path
import argparse
import csv
import json
import numpy as np
from workshop import walk_stats


def analyze(data, feet, hz):
    eye=data[:,2:5]
    length=np.linalg.norm(eye-feet,axis=1)
    relative=np.diff(eye,axis=0)
    step=np.linalg.norm(relative,axis=1)
    accel=np.linalg.norm(np.diff(relative,axis=0),axis=1)
    ms=data[:,6]
    hidden=data[:,5]
    return dict(hz=hz,frames=len(eye),
                mean_cm=round(float(np.mean(length)),2),
                close_percent=round(100*float(np.mean(length<200)),2),
                hidden_percent=round(100*float(np.mean(hidden)),2),
                hidden_switches=int(np.abs(np.diff(hidden)).sum()),
                p95_cm=round(float(np.quantile(step,.95)),2),
                p99_cm=round(float(np.quantile(step,.99)),2),
                peak_cm=round(float(step.max()),2),
                worst_frame=int(step.argmax()+1),
                p99_change=round(float(np.quantile(accel,.99)),2),
                cost_us=round(float(np.median(ms)),1),
                p95_us=round(float(np.quantile(ms,.95)),1))


def review(tag):
    base=Path("Saved/Shots")/tag
    with (base/"walk.csv").open() as f:
        rows=list(csv.DictReader(f))
    trace=np.loadtxt(base/"walk.csv",delimiter=",",skiprows=1)
    assert np.array_equal(trace[:,0],np.arange(len(trace)))
    assert np.isfinite(trace).all() and np.all(np.diff(trace[:,1])>0)
    assert np.all(np.diff(trace[:,10])>=0) and trace[-1,10]==1
    rate=round((len(trace)-1)/trace[-1,1])
    base_stats=walk_stats(rows)
    print(tag,rate,'Hz',base_stats)
    report=dict(route=base_stats)
    if (base/"lens.csv").is_file():
        cases=np.loadtxt(base/"lens.csv",delimiter=",",skiprows=1)
        result={}
        for i in sorted(set(cases[:,1].astype(int))):
            tested=cases[cases[:,1]==i]
            assert np.array_equal(tested[:,0],trace[:,0]) and np.isfinite(tested).all()
            v=analyze(tested, trace[:,2:5], rate)
            result[str(i)]=v
            if not i:print('id   mean cm   close%  hidden%  cuts     p95     p99    peak    change    us')
            print(f'{i:2}  {v["mean_cm"]:8.1f}  {v["close_percent"]:6.1f}  {v["hidden_percent"]:6.1f}  {v["hidden_switches"]:4d} '
                  f' {v["p95_cm"]:6.1f}  {v["p99_cm"]:6.1f}  {v["peak_cm"]:6.1f} {v["p99_change"]:8.1f} {v["cost_us"]:6.1f}')
        report["lenses"]=result
    return report

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tags",nargs="+")
    parser.add_argument("--out",type=Path)
    args=parser.parse_args()
    results={tag:review(tag) for tag in args.tags}
    if args.out:
        args.out.parent.mkdir(exist_ok=True,parents=True)
        args.out.write_text(json.dumps(results,indent=2)+'\n')
