"""Audit matched first takes without allowing an edited gait to hide a still film.

Run with --root pointing to the isolated crawler_lens fixtures directory.
The plain JSON output contains only aggregate measures and test model hashes.
"""
import argparse
import json
import math
from pathlib import Path
import re
from statistics import median
import sys

sys.path.insert(0,str(Path(__file__).resolve().parent))
from crawler_lens import ACTIONS, FIXTURES, LOOPS, TRAVEL

PAIRS={'velvet':8,'scarab':6}
MODES=('original','locked','locked_return')


def require(valid,reason):
    if not valid:raise ValueError(reason)


def check_take(t,feet,travel=TRAVEL):
    action=t['action']
    require((action in ACTIONS or action in travel) and t['mode'] in MODES,'Unknown shot')
    require(type(t['seed']) is int and 0<=t['seed']<2**63,'Bad seed')
    require(t['feet']==feet and t['frames']==124,'Need the full clip and the same walking pads')
    for key in ('front_px','side_px','weighted'):
        require(type(t[key]) in (float,int) and math.isfinite(t[key]) and t[key]>=0,'Invalid projection')
    require(type(t['suspect']) is bool,'Missing camera verdict')
    for key in ('clip','zoom','weak'):
        require(type(t[key]) is int and 0<=t[key]<=124,'Invalid frame count')
    require(type(t['lost']) is int and t['weak']<=t['lost']<=feet*t['weak'],'Impossible pad counts')
    if action in travel:
        f=t['motion']
        require(type(f['footfalls']) is int and f['footfalls']>=0,'Missing contacts')
        vals=[f['height_cm'],f['cycle_s'],f['cycle_error']]
        vals.extend(f[phase][axis] for phase in ('source_cm','cut_cm') for axis in ('lift','sweep'))
        require(all(type(v) in (float,int) and math.isfinite(v) and v>=0 for v in vals)
                and min(vals[:2])>0,'Invalid gait scale')
        # Repeat the existing screen with the unplanted film. No alternate
        # thresholds for the experimental camera or the second creature.
        flags=[]
        if t['clip']/124>.055:flags.append('edge')
        if t['zoom']/124>.075:flags.append('scale')
        if t['lost']/(124*feet)>.032:flags.append('lost')
        if f['cycle_error']>.37:flags.append('irregular')
        if min(f['source_cm']['lift']/.021,f['source_cm']['sweep']/.04)<.85*max(1,f['height_cm']):
            flags.append('still')
        require(t['issues']==flags,'The unedited gait verdict disagrees with shotroom')


def index(fixture,report):
    require(fixture in PAIRS and report['v']==1,'Unexpected trial')
    for k in ('reader','camera'):
        require(re.fullmatch('[0-9a-f]{64}',report[k]),'Missing production receipt')
    records={}
    for t in report['takes']:
        check_take(t,PAIRS[fixture])
        key=t['action'],t['mode']
        require(key not in records,'Duplicate take')
        records[key]=t
    expect={(a,m) for a in ACTIONS for m in MODES if a in LOOPS or m!='locked_return'}
    require(records.keys()==expect,'Incomplete or mismatched test matrix')
    for (a,m),t in records.items():
        orig=records[a,'original']
        require(t['seed']==orig['seed'],'Unmatched random seed')
        if a in TRAVEL:
            require(t['motion']['height_cm']==orig['motion']['height_cm'],'Changed scale')
    return records


def counts(takes,travel=TRAVEL):
    def med(items):return round(median(items),3)
    gait=[t['motion'] for t in takes if t['action'] in travel]
    return dict(takes=len(takes),warn=sum(t['suspect'] for t in takes),
                worse_view_px=med(max(t['front_px'],t['side_px']) for t in takes),
                weighted_px=med(t['weighted'] for t in takes),
                frames=sum(t['frames'] for t in takes),weak_frames=sum(t['weak'] for t in takes),
                lost_pads=sum(t['lost'] for t in takes),pad_frames=sum(t['feet']*t['frames'] for t in takes),
                clipped=sum(t['clip'] for t in takes),zoom=sum(t['zoom'] for t in takes),
                strides=len(gait),gait_issues=sum(bool(t.get('issues')) for t in takes),
                still=sum('still' in t.get('issues',[]) for t in takes),
                source_lift_percent=med(100*f['source_cm']['lift']/f['height_cm'] for f in gait),
                source_sweep_percent=med(100*f['source_cm']['sweep']/f['height_cm'] for f in gait),
                cycle_error=med(f['cycle_error'] for f in gait))


def match(sets,actions,modes):
    pairs=[(r[a,modes[0]],r[a,modes[1]]) for r in sets for a in actions]
    return paired(pairs,modes)


def paired(pairs,modes):
    def ok(t):return not (t['suspect'] or t.get('issues'))
    return {**{mode:counts([p[i] for p in pairs]) for i,mode in enumerate(modes)},
            'cleared':sum(ok(b) and not ok(a) for a,b in pairs),
            'regressed':sum(ok(a) and not ok(b) for a,b in pairs),
            'both_pass':sum(ok(a) and ok(b) for a,b in pairs),
            'neither_pass':sum(not ok(a) and not ok(b) for a,b in pairs)}


def summarize(inputs):
    require(inputs.keys()==PAIRS.keys(),'Include both independent test subjects')
    require(len({r['reader'] for r in inputs.values()})==2,'Expected two separately adapted readers')
    data={slug:index(slug,report) for slug,report in inputs.items()}
    result={}
    for key,sets in [('all',list(data.values()))]+[(slug,[r]) for slug,r in data.items()]:
        result[key]=dict(direction=match(sets,ACTIONS,MODES[:2]),
                         end_frame=match(sets,sorted(LOOPS),MODES[1:]),
                         combined=match(sets,sorted(LOOPS),MODES[::2]))
        if key in PAIRS:
            result[key].update(rig=FIXTURES[key][0],surface=FIXTURES[key][1],
                               reader=inputs[key]['reader'],plan=inputs[key]['camera'])
    return result


def sealed(folder,slug,steps):
    from crawler_lens import read,digest
    directory=folder/slug
    record=read(directory/'recipe.json')
    file=directory/'results.json'
    require(record['v']==1 and type(record['steps']) is int and record['steps']==steps
            and record['fixture']==slug and digest(file)==record['results'],'Changed or swapped recipe')
    report=read(file)
    seen=index(slug,report)
    suffix={'original':'','locked':'_v31','locked_return':'_v32'}
    require({a+suffix[m] for a,m in seen}==record['movies'].keys(),'Unpaired recording')
    require(all(re.fullmatch('[0-9a-f]{64}',m) for m in record['movies'].values()),'Missing film digest')
    return report,record['movies']


def compare(folder):
    """Do the changes on the cheap sampler survive the production recipe?"""
    runs={2:{},4:{}}
    transfer={k:[] for k in MODES}
    for slug in PAIRS:
        left,m2=sealed(folder,slug,2)
        right,m4=sealed(folder/'confirm',slug,4)
        require((left['reader'],left['camera'])==(right['reader'],right['camera']),
                'Reader or camera changed between recipes')
        require(set(m2.values()).isdisjoint(m4.values()),'Reused two-step movie')
        a,b=index(slug,left),index(slug,right)
        for k,t in a.items():
            require(t['seed']==b[k]['seed'],'Drifting seed')
            if k[0] in TRAVEL:
                require(t['motion']['height_cm']==b[k]['motion']['height_cm'],'Changed height')
            transfer[k[1]].append((t,b[k]))
        runs[2][slug],runs[4][slug]=left,right
    return dict(two=summarize(runs[2]),four=summarize(runs[4]),
                two_to_four={k:paired(values,('two','four')) for k,values in transfer.items()})


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root',type=Path,required=True)
    parser.add_argument('--confirm',action='store_true',help='Check both sampling depths and their receipts')
    args=parser.parse_args()
    if args.confirm:report=compare(args.root)
    else:report=summarize({slug:json.loads((args.root/slug/'results.json').read_bytes())
                           for slug in FIXTURES})
    print(json.dumps(report,indent=2,allow_nan=False))
