"""Compare a verified recut with its parent in the private synthetic study."""
from pathlib import Path
from types import SimpleNamespace
import argparse
import json
import sys

import numpy as np

HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE),str(HERE.parent/'Forge'),str(HERE.parent/'Art')]
import study
import report
from beats import unpack
from night_bundle import bundle
import inspect_motion
import lining_replay


PAIRS={'penguin':('visor','braced'),'wizard':('drape','crease'),'gorilla':('','nape'),
       'centaur':('gauntlet','stride')}


def capture(p,key):
    display={}
    path=p/'Export'/(key+'.pns')
    actor,_,bones,tracks,*_=bundle(path,portrait=display)
    if actor!=key or set(tracks)!=report.quality.TRACKS:
        raise ValueError('Incomplete recording')
    names,parents,rest=zip(*bones)
    m=display['surface']
    a=SimpleNamespace(p=np.array(rest),h=display['size'][2],surface=lambda:m,names=names,
                      at=lambda label:np.asarray(rest[names.index(label)]))
    return a,bones,tracks


def contact(p,key):
    m=report.read(p/'Export'/(key+'.motion.json'))
    return dict(aim_clearance_cm=m['aim_shotgun']['skin_clearance_cm'],
                fire_clearance_cm=m['fire_shotgun']['face_gap_cm'],
                fire_accel_cm=m['fire_shotgun']['prop_accel_cm_per_60hz_step2']['max'],
                smg_step_deg=m['reload_smg']['angular_step_degrees']['max'],
                smg_speed_deg_s=m['reload_smg']['angular_speed_degrees']['max'],
                smg_accel_deg=m['reload_smg']['angular_accel_deg_per_60hz_step2']['max'],
                swap_accel_deg=m['swap']['angular_accel_deg_per_60hz_step2']['max'],
                swap_accel_cm=m['swap']['prop_accel_cm_per_60hz_step2']['max'])


def rear(p,key):
    a,_,_=capture(p,key)
    m=a.surface()
    tally=[lining_replay.painted(a,m,i) for i in (130,150,160,170,180,190,200,210,230)]
    view=lining_replay.lining.scan(a,m)
    return dict(holes=int(view[4].sum()),through=int(view[5].sum()),direct_gold=sum(tally[1:-1]),
                oblique_gold=tally[0]+tally[-1])


def fabric(p,key):
    a,bones,tracks=capture(p,key)
    sample=inspect_motion.edge_sample(a)
    scores={}
    for name,take in tracks.items():
        pos,rot,_=unpack(bones,take)
        scores[name]=inspect_motion.stretch(a,pos,rot,sample=sample)
    rows=list(scores.values())
    return dict(edges=len(sample[0]),actions=len(rows),crouch_low=scores['crouch']['p01'],
                sprint_low=scores['sprint']['p01'],low=min(v['p01'] for v in rows),
                high=max(v['p99'] for v in rows),peak=max(v['worst'] for v in rows))


def stride(p,key):
    moves=report.read(p/'Export'/(key+'.motion.json'))
    carries=[v for k,v in moves.items() if k.startswith('carry_')]
    legs=[moves['run'],moves['sprint'],*carries]
    if len(carries)!=5 or any(len(row['footing'])!=4 for row in legs):
        raise ValueError('Incomplete gallop')
    return dict(sprint_speed_deg_s=moves['sprint']['angular_speed_degrees']['max'],
                sprint_accel_deg=moves['sprint']['angular_accel_deg_per_60hz_step2']['max'],
                carry_accel_deg=max(v['angular_accel_deg_per_60hz_step2']['max'] for v in carries),
                prop_accel_cm=max(v['prop_accel_cm_per_60hz_step2']['max'] for v in carries),
                min_face_gap_cm=min(v['face_gap_cm'] for v in carries),
                supports=sum(len(row['footing']) for row in legs),
                max_slide_cm=max(f['integrated_slide_cm'] for v in legs for f in v['footing'].values()),
                down_p99=moves['down']['edge_length_ratio']['p99'])


def compare(root,label,suffix=None):
    item=study.cases()[label]
    first,last=PAIRS[label]
    key=study.request(item)['id']
    a=report.measure(root,item,first,include_travel=False)
    b=report.measure(root,item,suffix or last,include_travel=False)
    old=root/'cases'/a['run']
    new=root/'cases'/b['run']
    if (a['status']!='ready' or b['status']!='ready' or
            report.read(new/'recut.json')['source']!=a['run'] or b['recut']['new_films']!=0 or
            not a['audit']['passed'] or not b['audit']['passed']):
        raise ValueError('Expected passing unchanged recordings')
    result=dict(tracks=51,films=a['films'],new_films=0,prepack_warnings_before=len(a['audit']['warnings']),
                prepack_warnings_after=len(b['audit']['warnings']))
    fn={'penguin':contact,'wizard':fabric,'gorilla':rear,'centaur':stride}[label]
    before,after=fn(old,key),fn(new,key)
    result.update(before=before,after=after)
    if label=='wizard':
        if ('drape' not in b['package'] or after['crouch_low']<.45 or after['low']<.45
                or after['high']>2.35 or after['peak']>before['peak']+.025):
            raise ValueError('A fabric fold is still unsafe')
        audit=report.read(new/'Export'/(key+'.drape.json'))
        result['packed_stretch_warnings_before']=len(audit['original']['warnings'])
        result['packed_stretch_warnings_after']=b['package']['drape']['warnings']
        if (before['crouch_low']!=b['package']['drape']['before'] or
                after['crouch_low']!=b['package']['drape']['after']):
            raise ValueError('Decoded cloth differs from its measured packet')
    if label=='gorilla' and ('lining' not in b['package'] or after['through']>.2*before['through']
            or after['direct_gold']>.2*before['direct_gold']):
        raise ValueError('A rear opening remains')
    if label=='centaur':
        if (any(after[k]>=before[k] for k in ('sprint_speed_deg_s','sprint_accel_deg',
                                               'carry_accel_deg','down_p99'))
                or after['max_slide_cm']>before['max_slide_cm']+.001
                or after['min_face_gap_cm']<before['min_face_gap_cm']-.01
                or after['prop_accel_cm']>before['prop_accel_cm']+.001
                or any(row['track']!='portrait' for row in b['audit']['warnings'])):
            raise ValueError('The folded haunch or gallop still has a warning')
    if label=='penguin':
        if (result['prepack_warnings_after'] or after['smg_speed_deg_s']>=before['smg_speed_deg_s']
                or after['swap_accel_cm']>=before['swap_accel_cm']):
            raise ValueError('Arm or prop warnings remain')
    return result


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root',type=Path)
    parser.add_argument('subjects',nargs='+',choices=PAIRS)
    parser.add_argument('--suffix',help='Override the final slot for a single comparison')
    args=parser.parse_args()
    if args.suffix and len(args.subjects)!=1:parser.error('Select a single subject for a slot override')
    result={label:compare(args.root,label,args.suffix) for label in args.subjects}
    print(json.dumps(result,indent=2,allow_nan=False))
