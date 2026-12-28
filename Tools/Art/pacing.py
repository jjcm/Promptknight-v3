"""Wall-clock frame times for an uninterrupted Unreal practice game.
Run with -NightExercise=skipper -NightTiming -NightOut=TAG. Disables stills.
"""
import argparse
import csv
import json
from pathlib import Path

import numpy as np

BASE=Path(__file__).resolve().parents[2]
NAMES="lobby room countdown drop battle results".split()


def distribution(row):
    times=row['ms']
    if not len(times):
        return {}
    total=float(times.sum())
    scale=lambda x:round(float(x),3)
    pct=lambda p:scale(np.percentile(times,p))
    measure=dict(seconds=scale(total/1000),frames=len(row),fps=scale(len(row)*1000/total),
                 p50_ms=pct(50),p95_ms=pct(95),p99_ms=pct(99),peak_ms=scale(times.max()))
    measure.update({f'over_{ms}_ms':int((times>ms).sum()) for ms in (17,25,50,100,250)})
    for name in ['game','render','rhi','gpu','wait']:
        if np.max(row[name])>0:
            measure[name+'_p95_ms']=scale(np.percentile(row[name],95))
    return measure


def run(label,source,verbose):
    with (source/(label+'.csv')).open() as f:
        values=list(csv.DictReader(f))
    names=list(values[0].keys())
    rows=np.array([tuple(float(v) for v in entry.values())+(0.,) for entry in values],
                  dtype=[(k,'f8') for k in names+['ms']])
    rows['ms'][1:]=np.diff(rows['wall_ms'])
    rows=rows[1:]
    assert all(rows['ms']>=0)
    print(f"{label:<14}    frames     fps     p50    p95    p99    max  >50   gt95   rt95  gpu95")
    out={}
    for i,phase in enumerate(NAMES):
        sample=rows[rows['phase']==i]
        if not len(sample):
            continue
        q=out[phase]=distribution(sample)
        print(f"{phase:<15} {len(sample):7} {q['fps']:7.1f} {q['p50_ms']:7.2f} {q['p95_ms']:6.2f} "
              f"{q['p99_ms']:6.2f} {q['peak_ms']:6.1f} {q['over_50_ms']:4} "
              f"{q.get('game_p95_ms',0):6.2f} {q.get('render_p95_ms',0):6.2f} {q.get('gpu_p95_ms',0):6.2f}")
        if verbose:
            indices=np.argsort(sample['ms'])[::-1][:verbose]
            for j in indices:
                r=sample[j]
                print(f"    t {r['elapsed']:.3f} frame {j} dt {r['ms']:.1f} "+
                      ' '.join(f"{k} {r[k]:.1f}" for k in ['game','render','rhi','gpu','wait']))
    assert all(out.get(key) for key in ['countdown','drop','battle','results'])
    out["gameplay"]=distribution(rows[(rows['phase']==3)|(rows['phase']==4)])
    return out


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("labels",nargs="+")
    p.add_argument("--root",type=Path,default=BASE/'Saved'/'QA'/'Timing')
    p.add_argument("-v",type=int,default=0)
    p.add_argument("--report",type=Path)
    cfg=p.parse_args()
    records={tag:run(tag,cfg.root,cfg.v) for tag in cfg.labels}
    if cfg.report:
        cfg.report.parent.mkdir(parents=True,exist_ok=True)
        cfg.report.write_text(json.dumps(records,indent=2)+'\n')
