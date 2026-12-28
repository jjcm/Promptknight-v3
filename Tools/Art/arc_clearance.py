"""Audit all 60 Hz vertex checks through two alternating Tidebreaker swings.

A file covers one wall pitch or one lateral deck aim. Independent captures
may cover subsets of the roster. A later capture can replace the complete
set of poses for one actor on one surface. Partial coverage never counts.
"""
from collections import Counter
import argparse,csv,itertools,json,math,re
from roster import expected_cast
from pathlib import Path
from deck_contacts import SAVED, REPORT, ROOT, require, fingerprint, mallet_digest, cases as floor_cases
from wall_contacts import DEPTHS, BEARINGS, reachable
from tool_clearance import TOL, PARTS, IMPACT, add, bucket

WALLS=(-31,0,30)
FLOORS=(-101,0,101)


def cases():
    samples={}
    for pitch in WALLS:
        views={(d,s,a)for d,s,a in itertools.product(DEPTHS,(0,1),BEARINGS)if reachable(d,a,pitch)}
        samples['wall',pitch]=views|{(0,0,0),(0,1,0)}
    for offset in FLOORS:
        samples['deck',offset]={(d,s,a)for k,hz,y,d,a,s in floor_cases(['sample']) if hz==60 and y==offset}
    return samples


def exact_part(p,label):
    """Preserve the distinction between an accepted contact and a near miss."""
    return dict(part=label,cm=round(p[0],4),joint=p[1],depth=p[2],azimuth=p[3],swing=p[4],tick=p[5])


def ingest(tag,folder,actors,scenes):
    require(re.fullmatch('[a-z][a-z0-9_]+',tag),tag)
    log=(folder/(tag+'.log')).read_text(errors='replace')
    cmd=next(line for line in log.splitlines()if 'commandline=' in line.lower())
    for arg in ('-NightHammers','-NightArcClearance','-NightFullSurface','-NightHz=60','-NightBlows','-NightInReach'):
        require(arg in cmd,(tag,arg))
    require('-NightDirectSwing' not in cmd and '-NightDistance=' not in cmd and '-NightBearing=' not in cmd,tag)
    floor='-NightFloorBlows' in cmd
    require(('-NightRamp' if floor else '-NightAngles')in cmd,tag)
    parameter='-NightLateral=' if floor else '-NightElevation='
    angle=int(re.search(parameter+r'(-?\d+)',cmd)[1])
    field=('deck'if floor else 'wall',angle)
    expected=scenes[field]
    file=folder/(tag+'-tool.csv')
    result={}
    site={}
    counts=Counter()
    with file.open()as stream:
        reader=csv.reader(stream)
        titles=next(reader)
        require(titles[9:13]==['bell_cm','bell_bone','shaft_cm','shaft_bone'] and titles[14:18]==['trim_cm','trim_bone','collar_cm','collar_bone'],titles)
        for row in reader:
            skin=row[0]
            require(skin in actors and row[-1]=='1' and int(row[1])==60,row)
            depth,swing,azimuth,pitch,lateral,tick=map(int,row[2:8])
            require((pitch,lateral)==((0,angle) if floor else (angle,0)),row)
            phase=float(row[8])
            require(0<=tick<48 and abs(phase-tick/(60*.79))<.00009,row)
            case=(depth,swing,azimuth)
            require(case in expected,(tag,case))
            key=(skin,case)
            require(counts[key]==tick,(key,tick))
            counts[key]+=1
            gaps=[float(row[i]) for i in (9,11,14,16)]
            require(all(math.isfinite(x) for x in gaps),row)
            size=int(row[18])
            if skin not in result:
                result[skin]=dict(source=tag,mesh=size,poses=bucket(),issues=0,at_impact=0,contacts=[])
            entry=result[skin]
            require(size>100 and entry['mesh']==size,skin)
            add(entry['poses'],size,gaps)
            if min(gaps)<-TOL:
                entry['issues']+=1
                entry['at_impact']+=int(abs(phase-IMPACT)<.036)
                for j,(k,stem) in enumerate(zip((10,12,15,17),PARTS)):
                    if gaps[j]<-TOL:
                        p=(gaps[j],row[k],depth,azimuth,swing,tick)
                        site[skin,stem]=min(site.get((skin,stem),p),p)
    for skin,entry in result.items():
        for case in expected:require(counts[skin,case]==48,(skin,case))
        for name in PARTS:
            if (skin,name) in site:entry['contacts'].append(exact_part(site[skin,name],name))
    n=len(result)*len(expected)
    require(n>0 and f'Night hammer checks {len(result)} rigs {n} animated tests' in log,tag)
    return field,result,dict(strokes=n,sha256=fingerprint(file))


def build(files,save):
    scenes=cases()
    refs=REPORT/'Mallet'
    actors={p.stem:json.loads(p.read_text()) for p in refs.glob('*.json')}
    require(set(actors)==expected_cast(),len(actors))
    records={}
    sources={}
    for file in files:
        folder=file.parent if file.parent!=Path('.') else SAVED
        tag=file.name.removesuffix('-tool.csv').removesuffix('.csv')
        field,rows,proof=ingest(tag,folder,actors,scenes)
        require(tag not in sources,tag)
        sources[tag]=proof
        key=' '.join(map(str,field))
        print(key,tag,len(rows),'skins',sum(e['issues'] for e in rows.values()),'intersections',flush=True)
        for name,e in rows.items():
            if e['issues']:print(name,e['issues'],e['contacts'],flush=True)
        records.setdefault(key,{}).update(rows)
    totals=Counter()
    sizes={}
    for field,rows in records.items():
        for k,e in rows.items():
            require(sizes.setdefault(k,e['mesh'])==e['mesh'],k)
            totals.update({name:e['poses'][name]for name in ('frames','vertices','core','edge')})
            for name in ('issues','at_impact'):totals[name]+=e[name]
    print(dict(totals))
    if save:
        require(len(records)==len(scenes)and all(set(rows)==set(actors)for rows in records.values()),'Missing a surface or actor')
        require(totals['issues']==0,'Tool passed through the body')
        for k,r in actors.items():mallet_digest(ROOT/'Content'/'Wardrobe',k,r)
        payload=dict(summary=dict(totals),surfaces=records,sources=sources,threshold_cm=TOL,
                     samples='Both motion captures on every equipped skin, sampled from the start of the swing at 60 Hz. '
                     'Wall rows group by elevation in degrees. Deck rows group by lateral aim in centimetres. '
                     'Every animated vertex is tested against the solid mallet head and shaft as well as the wider rim and collar. '
                     'Intentional wraps around the handle do not count as shaft collisions.')
        (REPORT/'SwingClearance.json').write_text(json.dumps(payload,indent=2,allow_nan=False)+'\n')

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('batches',nargs='+',type=Path)
    parser.add_argument('--publish',action='store_true')
    args=parser.parse_args()
    build(args.batches,args.publish)
