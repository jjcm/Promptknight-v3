"""Separate matched source-frame gaps from edited-pose gaps in a two-arm replay."""
import argparse
import json
import math
from pathlib import Path
import sys

import numpy as np

sys.path.insert(0,str(Path(__file__).resolve().parent))
import reader_motion
import study


def periodic_distance(x,y):
    if not all(type(v) in (int,float) and 0<=v<1 for v in (x,y)):
        raise ValueError('Invalid contact phase')
    return min(abs(x-y),1-abs(x-y))


def load(path,rig,n):
    # A fit report's reprojection error is in pixels. Its actual skeleton
    # has the bind's lengths in cm, also used in the retimed action.
    with np.load(path,allow_pickle=False) as f:
        p=f['positions']
    rest=np.asarray(rig['rest'])
    parent=np.asarray(rig['parent'])[1:]
    if (p.shape!=(n,26,3) or not np.isfinite(p).all() or
            not np.allclose(np.linalg.norm(p[:,1:]-p[:,parent],axis=2),
                            np.linalg.norm(rest[1:]-rest[parent],axis=1),atol=.001,rtol=.0001)):
        raise ValueError('Motion and original skeleton do not agree')
    return p


def peak(p,q,names):
    gap=np.linalg.norm(p-q,axis=2)
    i,j=np.unravel_index(gap.argmax(),gap.shape)
    return dict(frame=int(i),joint=names[j],p95_cm=round(float(np.quantile(gap,.95)),5),
                max_cm=round(float(gap.max()),5))


def evidence(home):
    key=study.request(study.cases()['bulldog'])['id']
    source=reader_motion.read(home/'movement.json')
    mode=source['layout']
    if source['case']!='bulldog' or mode!='late_six' or source['new_films']!=0:
        raise ValueError('Use the recorded late-six study')
    arms=[home/'reference',home/mode]
    rigs=[reader_motion.read(p/'Binds/Local'/key/'rig.json') for p in arms]
    rig=rigs[0]
    if (rig!=rigs[1] or rig['spec']['id']!=key or rig['spec']['rig']!='quadruped' or
            reader_motion.compare(*arms,key)!=source['difference']):
        raise ValueError('Unexpected reader trial or actions')
    rows={}
    for label,score in source['difference']['by_track'].items():
        if score['cm']['max']<=5.:continue
        reports=[]
        solved=[]
        cuts=[]
        for arm in arms:
            directory=arm/'runs'/key
            stem=directory/'cut'/label
            raw=directory/'clips'/label/'fit'
            report=reader_motion.read(stem.with_suffix('.json'))
            capture=reader_motion.read(raw.with_suffix('.json'))
            if (report['frames']!=score['frames'] or report['name']!=report['source']
                    or report['name']!=label or capture['take']!=label or capture['action']!=label
                    or capture['frames']!=124 or capture['role']!=key
                    or any(report[k]!=capture[k] for k in ('reader','film'))):
                raise ValueError('Motion was not derived from the expected recording')
            solved.append(load(raw.with_suffix('.npz'),rig,124))
            cuts.append(load(stem.with_suffix('.npz'),rig,report['frames']))
            reports.append(report)
        a,b=reports
        row=dict(source=peak(*solved,rig['names']),edited=peak(*cuts,rig['names']))
        if (a['film']!=b['film'] or a['reader']==b['reader'] or
                row['edited']['max_cm']!=score['cm']['max']):
            raise ValueError('Mismatched recording or measurement')
        start,other=a['clock']['start'],b['clock']['start']
        if not all(math.isfinite(x) and 0<=x<124 for x in (start,other)):
            raise ValueError('Invalid camera interval')
        row['start_difference_frames']=round(abs(start-other),5)
        if 'contact' in a or 'contact' in b:
            pads=('frontR','frontL','backR','backL')
            shifts={k:periodic_distance(a['contact'][k],b['contact'][k]) for k in pads}
            pad=max(pads,key=shifts.get)
            row['max_plant_shift']=dict(pad=pad,fraction_of_stride=round(shifts[pad],5),
                                        frames=round(shifts[pad]*score['frames'],3))
        rows[label]=row
    return dict(case='bulldog',layout=mode,new_films=0,reported_over_cm=5.,tracks_checked=51,tracks=rows)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('trial',type=Path)
    print(json.dumps(evidence(parser.parse_args().trial),indent=2,allow_nan=False))
