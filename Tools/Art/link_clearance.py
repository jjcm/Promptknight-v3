"""Check the actual retractable steering arms on rays, serpents and hover rigs.

Each arm includes clamps, all moving links and trim in a conservative box.
Intersect their motion envelopes with the swept bounds of every other skin.
The box and skin traces use the same clock and are checked for agreement.
"""
from argparse import ArgumentParser
import csv
import json
from pathlib import Path
from collections import defaultdict
import numpy as np
from cabin_offsets import check, read
from cabin_sweep import SAVED,Surface

def clamps(tag,frames):
    rows=defaultdict(list)
    with (SAVED.parent/(tag+'-grippers.csv')).open() as f:
        for r in csv.DictReader(f):
            assert int(r['hz'])==30 and int(r['test'])==9 and float(r['weight'])==1
            rows[r['skin']].append(r)
    envelope=defaultdict(list)
    with (SAVED.parent/(tag+'-hardware.csv')).open() as f:
        for r in csv.DictReader(f):envelope[r['skin']].append(r)
    assert sorted(envelope)==sorted(rows)
    masks={}
    result={}
    for name,arms in rows.items():
        parts=envelope[name]
        assert len(arms)==len(parts)==2*frames
        assert [(int(r['frame']),int(r['hand'])) for r in arms]==[(i//2,i%2) for i in range(frames*2)]
        assert [(r['frame'],r['hand'])for r in arms]==[(r['frame'],r['hand']) for r in parts]
        assert len({r['pin'] for r in arms})==2
        worst=max(float(r['anchor']) for r in arms)
        touch=max(float(r['contact']) for r in arms)
        assert worst<.001 and touch<.001
        result[name]=dict(samples=len(parts),anchorErrorCm=worst,contactErrorCm=touch)
        for side in range(2):
            low,high=[np.array([[float(r[prefix+k]) for k in 'XYZ']for r in parts[side::2]]) for prefix in ['min','max']]
            assert np.all(np.isfinite(low)) and np.all(high>low)
            # Protect against rounding of the exported floats.
            lo=low.min(axis=0)-.002
            hi=high.max(axis=0)+.002
            # Only use the tree to reject disjoint bounds. A single leaf
            # represents a solid *box*, never a narrow triangle test.
            proxy=Surface([[0,1,2]],np.array([lo,hi,[lo[0],hi[1],hi[2]]]))
            masks[name,side]=proxy
    return result,masks

def run(skin,arm,out):
    check.selftest()
    roles={}
    body={}
    actual={}
    hardware={}
    for role in 'drl':
        tag=skin+role
        rigs=sorted(p.stem for p in (SAVED/tag).glob('*.nsb'))
        assert len(rigs)==39
        names,boxes=clamps(arm+role,409)
        assert len(names)==9
        roles[role]=names
        hardware[role]=boxes
        original=SAVED.parent/(tag+'-grippers.csv')
        other=SAVED.parent/(arm+role+'-grippers.csv')
        # The hardware-only capture supplies the nine actors in a different
        # order. Retain every timestamp, hand, pin and measurement in this
        # comparison, including any accidentally repeated lines.
        assert sorted(original.read_bytes().splitlines())==sorted(other.read_bytes().splitlines()), (original,other)
        for name in rigs:
            s,tree=read(tag,name)
            assert s.frames==409
            body[role,name]=tree
        print(role,len(rigs),len(names),'assisted',flush=True)
    report={}
    critical=[]
    for label,(a,b,offset) in check.PAIRS.items():
        arm_pairs=0
        body_pairs=0
        for first,second,shift in [(a,b,offset),(b,a,tuple(-v for v in offset))]:
            for (key,side),shell in hardware[first].items():
                for name in rigs:
                    x,y=shell.candidates(body[second,name],shift)
                    body_pairs+=1
                    if len(x):
                        critical.append([label,key,side,name,'body',len(y)])
        for (key,side),link in hardware[a].items():
            for (key2,side2),other in hardware[b].items():
                arm_pairs+=1
                if len(link.candidates(other,offset)[0]):critical.append([label,key,side,key2,'arm',side2])
        report[label]=dict(armToBody=body_pairs,armToArm=arm_pairs)
    print('Candidates',len(critical),critical[:12],flush=True)
    assert not critical
    result=dict(method='Swept bounds of complete arm geometry against other arm bounds and skin leaf bounds. Each test covers all 409 times against all 409 other times. No intersecting bounds. Attachment and clamp tracking measured independently on each simulated frame.',
                bodyTrace=skin,hardwareTrace=arm,seatPairs=report,contact=roles,
                armToBody=sum(r['armToBody'] for r in report.values()),armToArm=sum(r['armToArm'] for r in report.values()),
                contactSamples=sum(v['samples'] for d in roles.values() for v in d.values()),
                maxContactErrorCm=max(v['contactErrorCm'] for d in roles.values() for v in d.values()),
                maxAnchorErrorCm=max(v['anchorErrorCm'] for d in roles.values() for v in d.values()))
    out.write_text(json.dumps(result,indent=2)+'\n')
    return result

if __name__=='__main__':
    ap=ArgumentParser(description=__doc__)
    ap.add_argument('skin')
    ap.add_argument('arm')
    ap.add_argument('--out',type=Path,required=True)
    args=ap.parse_args()
    run(args.skin,args.arm,args.out)
