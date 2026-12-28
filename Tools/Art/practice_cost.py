"""Pair the three editor runs for the mallet's pose CPU cost.

Use -NightCheck -NightHammers -NightPractice -NightPoseTiming -NightBlows
with the same actors at 60 Hz. Add -NightDirectSwing to the reference and
-NightAllSites to the unfiltered run. Measure Evaluate only, without the
slow independent vertex audit. The two guarded traces must match exactly.
"""
import argparse
import csv
import json
import math
from itertools import product
import re

import numpy as np

from roster import expected_cast
from deck_contacts import SAVED, REPORT, require, fingerprint
from practice import PANELS


def measure(tag, mode, actors):
    require(re.fullmatch(r'[a-z][a-z0-9_]+',tag),tag)
    cmd=next(row for row in (SAVED/(tag+'.log')).open(errors='replace') if 'commandline=' in row.lower())
    for flag in ('NightCheck','NightHammers','NightPractice','NightPoseTiming','NightBlows','nullrhi'):
        require('-'+flag in cmd.replace('"',' ').split(),f'{tag} needs -{flag}')
    for flag,expected in (('NightDirectSwing','direct'),('NightAllSites','unfiltered'),
                          ('NightPlainGrip',''),('NightCheckSites',''),('NightToolClearance','')):
        require(('-'+flag in cmd)==(mode==expected),f'Unexpected settings in {tag} for {mode}')
    trace=SAVED/(tag+'-times.csv')
    times={}
    phases={}
    with trace.open() as source:
        for row in csv.DictReader(source):
            item=row['skin'],int(row['station']),int(row['tick'])
            phase,us=float(row['phase']),float(row['us'])
            require(item not in times and math.isfinite(us) and us>=0 and 0<=phase<=1,item)
            times[item]=us
            phases[item]=phase
    require(set(times)==set(product(actors,range(1,7),range(721))),tag)
    ordered=sorted(times)
    hits=SAVED/(tag+'.csv')
    poses=SAVED/(tag+'-poses.csv')
    with hits.open() as source:
        lines=list(csv.DictReader(source))
        require(len(lines)==len(actors)*6*12,tag)
        require({(r['skin'],int(r['station']),int(r['stroke'])) for r in lines}==
                set(product(actors,range(1,7),range(12))),tag)
    with poses.open() as source:
        found=set()
        for row in csv.DictReader(source):
            item=row['skin'],int(row['station']),int(row['tick'])
            require(item not in found and phases[item]==float(row['phase']),item)
            found.add(item)
        require(found==set(times),tag)
    files=dict(time=fingerprint(trace),poses=fingerprint(poses),strikes=fingerprint(hits))
    return files,np.array([times[k] for k in ordered]),np.array([phases[k] for k in ordered])


def summary(values):
    return dict(frames=len(values),mean=round(float(np.mean(values)),2),
                **{'p'+str(p):round(float(np.percentile(values,p)),2)for p in (50,95,99)})


def main(direct,unfiltered,guarded,publish=False):
    cast={p.stem:json.loads(p.read_text())['rig'] for p in (REPORT/'Mallet').glob('*.json')}
    require(set(cast)==expected_cast(),'Incomplete roster')
    order=sorted(cast)
    rigs=np.repeat([cast[k] for k in order],6*721)
    phase=None
    records={}
    hashes={}
    for mode,tag in [('direct',direct),('unfiltered',unfiltered),('guarded',guarded)]:
        files,elapsed,cursor=measure(tag,mode,order)
        if phase is not None:
            require(np.array_equal(phase,cursor),'Different input clocks')
        phase=cursor
        hashes[mode]=files
        swing=(phase>.08)&(phase<.78)
        groups={k:summary(elapsed[(rigs==k)&swing])for k in sorted(set(rigs))}
        panels={k:summary(elapsed.reshape((len(order),6,721))[:,i,:].ravel())for i,k in enumerate(PANELS)}
        records[mode]=dict(overall=summary(elapsed),active=summary(elapsed[swing]),active_by_rig=groups,
                           by_surface=panels)
        print(mode,records[mode]['overall'])
    for field in ['poses','strikes']:
        require(hashes['unfiltered'][field]==hashes['guarded'][field],field+' changed with broad phase')
    require(hashes['guarded']['poses']!=hashes['direct']['poses'],'Reference should differ')
    result=dict(units='microseconds',actors=len(order),rate=60,active_phase=[.08,.78],methods=records,
                scope='Editor CPU time inside FNightAnimator::Evaluate. Excludes rendering and trace writing.',
                inputs=hashes)
    if publish:
        require(hashes['guarded']['strikes']==fingerprint(REPORT/'Practice.csv'),'Recheck current swings')
        (REPORT/'PracticeCost.json').write_text(json.dumps(result,indent=2)+'\n')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('direct','unfiltered','guarded'):
        parser.add_argument(name)
    parser.add_argument('--publish',action='store_true')
    main(**vars(parser.parse_args()))
