"""Verify the actual deformed UE surfaces, capture sources and clock sweep.

Run after -NightStunts -NightSweepHz -NightAllVertices -NightRequireTakes
with -NightOut=TAG and all house and guest IDs in -NightCast. A private
prompt with embedded takes can instead be checked with --request PATH.
"""
import argparse
import csv
import hashlib
import json
import math
from collections import defaultdict
from pathlib import Path
import re
from roster import ROOT,expected_cast

RATES=(24,30,45,60,90,120)
SUPPORT={'radial','biped','crawler','quadruped'}
PHASES=('slide',)*6+('climb',)*3+('steer',)
HEIGHTS=(162,230,102)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def ordered(nums):
    data=sorted(nums)
    if not data:return None
    return dict(count=len(data),mean_cm=round(sum(data)/len(data),3),
                p95_cm=data[math.ceil(len(data)*.95)-1],maximum_cm=data[-1])


def evidence(request):
    if request:
        info=json.loads((request/'status.json').read_text())
        if info['stage']!='ready' or info['id']!=request.name or info['result']!=digest(request/'result.pns'):
            raise ValueError('Unverified studio receipt')
        return {info['id']:dict(sha256=info['result'],rig=info['rig'],films=info['films'])}
    gear=ROOT/'Content/Wardrobe'
    films=set()
    meta={}
    for k in sorted(expected_cast()):
        manifest=json.loads((ROOT/'Proof/Validation/Travel'/(k+'.json')).read_text())
        assert manifest['role']==json.loads((ROOT/'Proof/Validation/Mallet'/(k+'.json')).read_text())['role']
        assert manifest['skin']==k and set(manifest['takes'])=={'skid','clamber','steer'},k
        assert manifest['source']==digest(gear/(k+'.pns')),k
        assert manifest['installed']==digest(gear/'Travel'/(k+'.pnv')),k
        for name,t in manifest['takes'].items():
            assert t['shot']==name and t['frames']==124 and t['channels']>0,k
            assert re.fullmatch(r'[a-f0-9]{64}',t['film']) and t['film'] not in films,k
            films.add(t['film'])
        meta[k]=dict(sha256=manifest['installed'],rig=manifest['rig'])
    return meta


def check_grippers(tag,cast,expected):
    """Require both links at every measured contact for rigs without limbs."""
    filename=ROOT/'Saved'/(tag+'-grippers.csv')
    if not filename.exists():
        if expected:raise ValueError('Missing harness measurements for '+tag)
        return {}
    pins=defaultdict(set)
    anchors=[]
    hits={'climb':[],'steer':[]}
    link=[]
    penetration=[]
    touched=set()
    records=set()
    with filename.open() as f:
        for row in csv.DictReader(f):
            k=row['skin']
            rig=cast[k]['rig']
            hz,test,i,hand,pin=(int(row[c]) for c in ('hz','test','frame','hand','pin'))
            position=(k,hz,test,i,hand)
            assert position not in records and rig not in SUPPORT and hand in (0,1) and pin>=0,position
            records.add(position)
            pins[k,hand].add(pin)
            assert hz in RATES and 6<=test<=9,position
            t,w,root,tip,upper,lower,depth=(float(row[c])for c in ('t','weight','anchor','contact','first','second','inset'))
            assert all(map(math.isfinite,[t,w,root,tip,upper,lower,depth])),position
            assert 0<=t<=1 and 0<w<=1 and 0<min(upper,lower) and max(upper,lower)<165,position
            assert 0<=root<.01 and 0<=depth<.2,(position,root,depth)
            anchors.append(root)
            penetration.append(depth)
            link.extend([upper,lower])
            if position in expected:
                assert w==1 and 0<=tip<=.1,(position,w,tip)
                hits['steer' if test==9 else 'climb'].append(tip)
                touched.add(position)
    assert expected==touched,('Missing articulated gripper frames',sorted(expected-touched)[:10])
    if not expected:return {}
    assert all(len(v)==1 for v in pins.values())
    names=sorted({k for k,*_ in touched})
    assert all(pins[k,0]!=pins[k,1] for k in names)
    return dict(actors=names,attachments=ordered(anchors),reach=ordered(link),
                clearance_violation=ordered(penetration),contacts={op:ordered(v)for op,v in hits.items()},
                method='Rays, hovers and serpents carry two retractable grippers. Compare the root of each arm to its skinned pin and check the centre of each leather cuff or the pad over the lip. Sample both links against the ledge during extension and return. These are mechanical contacts, reported separately from anatomical contacts.')


def analyze(tag,request=None):
    cast=evidence(request)
    log=(ROOT/'Saved'/(tag+'.log')).read_text(errors='replace')
    assert all(flag in log for flag in ['-NightStunts','-NightSweepHz','-NightAllVertices','-NightRequireTakes',
                                        'Night check completed OK']),tag
    assert '-NightContacts' not in log
    check=re.search(r'Night travel poses (\d+) frames across (\d+) performers, (\d+) surface samples, 0 invalid, 0 lack takes',log)
    assert check,tag
    columns=defaultdict(int)
    phases={k:dict(frames=0,surface_samples=0,max_intrusion_cm=0,inside=0) for k in dict.fromkeys(PHASES)}
    hands={k:{'climb':[],'steer':[]} for k in cast}
    peak={k:0. for k in cast}
    faults=[]
    assisted=set()
    def failure(*why):
        if len(faults)<24:faults.append(why)
    with (ROOT/'Saved'/(tag+'.csv')).open() as f:
        for row in csv.DictReader(f):
            k=row['skin']
            rig=cast[k]['rig']
            hz,test,frame=(int(row[c]) for c in ('hz','test','frame'))
            t=float(row['t'])
            part=row['part']
            where=(k,hz,test,frame)
            assert rig==row['rig'] and hz in RATES and 0<=test<10 and part==PHASES[test],where
            assert all(math.isfinite(float(v)) for name,v in row.items() if name not in ('skin','part','rig','bind')),where
            assert frame==columns[k,hz,test] and 0<=t<=1 and (frame or t==0.),where
            columns[k,hz,test]+=1
            depth=float(row['depth'])
            inside=int(row['inside'])
            peak[k]=max(depth,peak[k])
            m=phases[part]
            m['frames']+=1
            m['surface_samples']+=int(row['points'])
            m['inside']+=inside
            m['max_intrusion_cm']=max(m['max_intrusion_cm'],depth)
            if inside or depth>1.5:failure(*where,'intrusion',depth,row['bind'])
            if part=='slide' and test<5 and float(row['prop'])<-.1:failure(*where,'weapon below floor',row['prop'])
            if part=='climb' and not frame:assert abs(float(row['dz'])-HEIGHTS[test-6])<.1
            bearing=part=='steer' or (part=='climb' and .235<=t<=.363)
            if rig not in SUPPORT and bearing:
                assisted.update((*where,h)for h in (0,1))
            if rig in SUPPORT and bearing:
                pair=[float(row['zone'+hand]) for hand in ('L','R')]
                if min(pair)<0:failure(*where,'missing support')
                if max(pair)>(2.5 if part=='climb' else 1.5):failure(*where,'air gap',pair)
                hands[k][part].extend(pair)
    for k in cast:
        for hz in RATES:
            for test in range(10):
                length=.84 if test<6 else 1.7 if test==9 else .37+.00147*HEIGHTS[test-6]+.00062*92.4
                n=columns[k,hz,test]
                assert abs((n-1)-hz*length)<.5005,(k,hz,test,n,length*hz)
        cast[k].update(peak_cm=peak[k],contact={op:ordered(v) for op,v in hands[k].items()})
        if cast[k]['rig'] in SUPPORT:assert all(cast[k]['contact'].values()),k
    total=sum(d['frames'] for d in phases.values())
    samples=sum(d['surface_samples'] for d in phases.values())
    assert tuple(map(int,check.groups()))==(total,len(cast),samples)
    return dict(hz=RATES,actors=len(cast),frames=total,surface_samples=samples,
                checks='Five guns and the hammer during a slide, three climbs of 102, 162 and 230 cm and a steering cycle. All skin vertices use four bone weights. The cabin floor, flat ground and a solid ledge are measured independently.',
                contacts='Both hands, paws, claws or tentacles during 23.5–36.3% of the pull and the full drive. Measures distance to a bounded ledge patch or to the padded handwheel. A null entry indicates no gripping limbs.',
                measurements=phases,contact={op:ordered(d for item in hands.values() for d in item[op]) for op in ('climb','steer')},
                grippers=check_grippers(tag,cast,assisted),performers=cast,failures=faults)


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('tag')
    cli.add_argument('--request',type=Path)
    cli.add_argument('--publish',action='store_true')
    cli.add_argument('--out',type=Path)
    args=cli.parse_args()
    result=analyze(args.tag,args.request)
    print(result['actors'],'performers',result['frames'],'frames',result['surface_samples'],'surface samples')
    print(result['measurements'])
    print(result['contact'])
    if result['failures']:raise SystemExit(result['failures'])
    dest=args.out
    if args.publish:
        if args.request:cli.error('Use --out for individual prompts')
        dest=ROOT/'Proof/Validation/Travel.json'
    if dest:
        dest.parent.mkdir(exist_ok=True,parents=True)
        dest.write_text(json.dumps(result,indent=2,allow_nan=False)+'\n')
