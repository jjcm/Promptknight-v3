"""Summarise -NightHammers -NightBlows -NightAngles, using the game's first impact frame."""
import argparse
import csv
import hashlib
import json
import math
import re
from collections import defaultdict
from roster import expected_cast
from pathlib import Path
import numpy as np

ROOT=Path(__file__).resolve().parents[2]
SAVED=ROOT/'Saved'
REPORT=ROOT/'Proof/Validation'


def frames(path):
    with path.open() as f:
        yield from csv.DictReader(f)


def key(row):
    return tuple(row[k] for k in ('skin','hz','depth','stroke','azimuth'))


def read(tag):
    if not re.fullmatch('[a-z][a-z0-9_-]*',tag):raise ValueError(tag)
    trials=list(frames(SAVED/(tag+'.csv')))
    wall={key(r):r for r in trials if int(r['depth'])}
    free=[r for r in trials if not int(r['depth'])]
    assert len(free)+len(wall)==len(trials) and len(wall)==80*len(free)
    # Frames in the fast file have three decimal places for phase. Choose
    # the nearest frame no earlier than impact. Match the separate gap check.
    impact={}
    for row in frames(SAVED/(tag+'-blows.csv')):
        t=float(row['phase'])
        if t<.433 or t>.56 or row['depth']=='0':continue
        ident=key(row)
        if ident in impact:continue
        fit=wall[ident]
        u=float(fit['azimuth'])*math.pi/180.
        c,s=math.cos(u),math.sin(u)
        x=float(row['tip_x'])-int(fit['depth'])/c
        y=float(row['tip_y'])
        z=float(row['tip_z'])-136.
        gap=float(fit['gap_at_hit'])
        if abs(gap-float(row['wall_gap']))>.012:raise ValueError(('Frame mismatch',ident,t,gap,row['wall_gap']))
        impact[ident]=dict(gap=abs(gap),through=max(0.,-float(fit['closest_cm'])),
            floor=max(0.,-float(fit['floor_gap'])),joint=float(fit['joint_peak']),
            vertical=abs(z),lateral=abs(y*c-x*s),offset=math.hypot(y*c-x*s,z),
            arc=float(fit['arc_cm']),step=float(fit['step_max_cm']),mount=float(fit['mount_step_cm']))
    if len(impact)!=len(wall):raise ValueError('Missing impact frame')
    return impact,free


def metrics(rows):
    out=dict(trials=len(rows))
    for k in rows[0]:
        x=np.array([d[k]for d in rows])
        assert np.all(np.isfinite(x))
        out[k]=[round(a,3) for a in np.percentile(x,[0,50,95,100])]
        if k in ('gap','through','floor'):out[k+'_over_5mm']=int((x>.5).sum())
    return out


def summary(rows):
    rigs={p.stem:json.loads(p.read_text())['rig'] for p in (REPORT/'Mallet').glob('*.json')}
    data=defaultdict(list)
    for item,value in rows.items():
        name,hz,d,_,az=item
        for group in ['all',rigs[name],name,hz+'hz','near' if int(d)<=65 else 'far', 'normal' if az=='0'else 'angled']:
            data[group].append(value)
    return {k:metrics(v)for k,v in data.items()}


def main(tags,save=False):
    runs=[read(t) for t in tags]
    common=set.intersection(*(set(q)for q,_ in runs))
    if not common:raise ValueError('Different trials')
    for tag,(rows,free) in zip(tags,runs):
        out=summary({k:rows[k] for k in sorted(common)})
        for group in ('all','near','far','radial','biped','quadruped','serpent','hover','crawler','ray'):
            if group not in out:continue
            r=out[group]
            print(tag,group,r['trials'],'gap/through/floor > 5mm',*[r[k+'_over_5mm']for k in ('gap','through','floor')],
                  'offset',*r['offset'][1:3],'angle',r['joint'][-1])
    if save:
        if len(tags)>1 or {k[0] for k in common}!=expected_cast():raise ValueError('Pass one complete cast for publication')
        doc=dict(quantiles=[0,50,95,100],units='centimetres except for joint rotation in degrees per frame',
            offset='Distance in the surface plane between the projected hammer centre and the target. The hammer face has its own radius.',
            gap='Absolute distance from the outer surface of the hammer to the panel on the damage frame.',
            through='Greatest penetration during a swing.',floor='Greatest head penetration below the floor.',
            frames='First sampled pose at or past phase 26/60.',wallTrials=len(common),airTrials=len(free),
            source_sha256=hashlib.sha256((SAVED/(tag+'.csv')).read_bytes()).hexdigest(),groups=out)
        (REPORT/'HammerContacts.json').write_text(json.dumps(doc,indent=2)+'\n')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('tags',nargs='+')
    p.add_argument('--save',action='store_true')
    main(**vars(p.parse_args()))
