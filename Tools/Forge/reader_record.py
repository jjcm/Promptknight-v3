"""Export a paired Sabin reader trial without copying weights or source art.

Run inside a copy of a reader_review workspace. Pass the path used for
the candidate's training log and checkpoint, and the review's trial dir.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
from courier import WORK, read, save, validate


def sha(path):
    with path.open('rb')as handle:
        return hashlib.file_digest(handle,'sha256').hexdigest()


def curves(home,log,family):
    data=read(home/(family+'.json'))
    pattern=r"(?m)^\s*(\d+) \{[^\n]+?\} p95 ([\d.e+-]+) in ([\d.]+)\s*$"
    rows=re.findall(pattern,log)
    if not rows or len(rows)!=len(data['after']):raise ValueError('Incomplete training log')
    for (number,score,clock),sample in zip(rows,data['after']):
        if int(number)!=sample['epoch'] or not math.isclose(float(score),sample['p95'],abs_tol=.0001):
            raise ValueError('Wrong training log')
        if abs(float(clock)-sample.get('elapsed',float(clock)))>.04:raise ValueError('Training clock mismatch')
        sample.setdefault('elapsed',float(clock))
    if 'selected' not in data:
        # Historical adapt.py minimized the weighted loss below.
        def loss(it):return max(it['means'].values())+.21*it['p95']
        data['selected']=min(data['after'],key=loss)['epoch']
    data['checkpoint']=sha(home/(family+'.pt'))
    return data


def trial_record(trial,candidate,bank):
    evaluation=read(trial/'comparison.json')
    job=WORK/validate({'id':evaluation['actor']})
    original=read(job/'tracking.json')
    family=original['family']
    report=read(trial/'solver.json')
    log=(candidate/'pilot.log').read_text()
    reference=curves(job/'Readers',(job/'work.log').read_text(),family)
    trial_fit=curves(candidate,log,family)
    if evaluation['initial']!=original['initial'] or sha(bank/(family+'.pt'))!=original['initial']:
        raise ValueError('Initial weights differ')
    if not (reference['checkpoint']==evaluation['before']==original['model'] and
            trial_fit['checkpoint']==evaluation['after']==report['reader']):
        raise ValueError('Different trained weights')
    if any(reference[key]!=trial_fit[key] for key in ['count','validation','family']):
        raise ValueError('Different validation set')
    measured=re.findall(r'(?m)^clock ([\d.]+)$',log)
    if len(measured)!=1:raise ValueError('No process clock')
    return dict(version=1,training=reference,short=trial_fit,process=float(measured[0]),
                evaluation=evaluation,batch=report)


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    for key in ['trial','candidate','bank','out']:ap.add_argument(key,type=Path)
    a=ap.parse_args()
    record=trial_record(a.trial,a.candidate,a.bank)
    save(a.out,record)
    print(record['evaluation']['actor'],record['short']['passes'],record['short']['goal_met'],record['process'])
