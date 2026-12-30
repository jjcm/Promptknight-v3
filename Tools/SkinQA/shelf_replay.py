"""Check an archived short-wing fit before and after shoulder placement.

Two read-only bind directories are sufficient. The comparison refuses a
different surface or body plan. It emits measurements only.
"""
from pathlib import Path
import argparse
import json
import sys

import numpy as np

sys.path.insert(0,str(Path(__file__).resolve().parent))
import bounded_replay,hem_replay,reference_contacts
import influences,pose


def compare(before,after):
    old,new,packet=(pose.Actor(folder) for folder in (before,after,after))
    if (old.kind!='biped' or new.kind!='biped' or old.names!=new.names or
            old.aux.get('torso',{}).get('wing_shelf') or
            not new.aux.get('torso',{}).get('wing_shelf')):
        raise ValueError('Expected the two bindings of a level-wing bird')
    source=old.surface()
    m=new.surface()
    if source.keys()!=m.keys() or any(not np.array_equal(value,m[k])
            for k,value in source.items() if k not in ('weights','joints')):
        raise ValueError('Geometry or appearance changed')
    packet.surface()['weights'][:]=influences.quantize(packet)/255.
    sequence=list(hem_replay.exercise())+list(bounded_replay.challenges())
    measurements=[hem_replay.metrics(actor,sequence) for actor in (old,new,packet)]
    if (reference_contacts.passes_preflight(before) or not reference_contacts.passes_preflight(after)
            or any(x['p99_max']>=3.25 or x['p999_max']>=7.4 or x['split_cm']>=1.
                   or x['peak']>=measurements[0]['peak'] for x in measurements[1:])):
        raise ValueError('Expected a recovered rig with lower peak strain')
    poses=np.array([reference_contacts.one(new,g,t)[0][1]
                    for g in range(5) for t in reference_contacts.PROBES])
    hands=reference_contacts.summarize(poses)
    if any(hands[k] for k in ('hand_loose_over_1_5_cm','hand_deeper_than_4_cm',
                              'trigger_over_1_cm','face_inside')):
        raise ValueError('Contact failure at a camera pose')
    return dict(version=1,scope='One early synthetic chicken mesh. Static poses, no video.',
        vertices=len(m['v']),faces=len(m['f']),poses=len(sequence),
        before=measurements[0],after=measurements[1],byte_weights=measurements[2],
        camera_poses=len(poses),contacts=hands)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('before',type=Path)
    parser.add_argument('after',type=Path)
    args=parser.parse_args()
    result=compare(args.before,args.after)
    print(json.dumps(result,allow_nan=False,indent=2))
