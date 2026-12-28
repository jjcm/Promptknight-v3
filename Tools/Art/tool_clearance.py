"""Measure Tidebreaker clearance on every vertex of each animated body.

Generate one pair of casts using -NightCheck -NightHammers -NightPractice
-NightBlows -NightFullSurface -NightToolClearance. Add -NightDirectSwing
on the baseline only. Compare the same clips, lead-in, impact and recovery.
"""
import argparse, collections, csv, json, math
from deck_contacts import SAVED,REPORT,require,fingerprint
from practice import PANELS
from itertools import zip_longest

TOL=.12
IMPACT=26/60
TICKS=721
PARTS=['bell','shaft','trim','collar']


def measure(source):
    file=SAVED/(source+'-tool.csv')
    log=SAVED/(source+'.log')
    text=log.read_text(errors='replace')
    require('Night practice checks' in text and '-NightFullSurface' in text and '-NightToolClearance' in text,source)
    direct='-NightDirectSwing' in text
    def table():
        with file.open() as stream:
            for row in csv.DictReader(stream):
                require(int(row['every'])==1 and int(row['vertices'])>=100,row)
                offsets=[float(row[k+'_cm'])for k in PARTS]
                require(all(math.isfinite(v) for v in offsets),row)
                key=(row['skin'],int(row['station']),int(row['tick']),int(row['stroke']),float(row['phase']))
                yield key,int(row['vertices']),offsets,[row[k+'_bone']for k in PARTS]
    return table(),dict(source=source,direct=direct,geometry=fingerprint(file),contacts=fingerprint(SAVED/(source+'.csv')))


def bucket():
    return dict(frames=0,vertices=0,core=0,edge=0,bell=0,shaft=0,trim=0,collar=0,
                minimum_cm={k:100. for k in PARTS})


def add(item,size,gap):
    item['frames']+=1
    item['vertices']+=size
    item['core']+=int(min(gap[:2]) < -TOL)
    item['edge']+=int(min(gap[2:]) < -TOL)
    for n,k in enumerate(PARTS):
        item[k]+=int(gap[n]<-TOL)
        item['minimum_cm'][k]=min(item['minimum_cm'][k],gap[n])


def audit(baseline,tag,publish=False):
    a,before=measure(baseline)
    b,after=measure(tag)
    require(before['direct'] and not after['direct'],'Check original motion and fitted run order')
    seen=set()
    meshes={}
    offending=[]
    pools=[collections.defaultdict(bucket),collections.defaultdict(bucket)]
    for original,fitted in zip_longest(a,b):
        require(original and fitted and original[:2]==fitted[:2],(original,fitted))
        (skin,station,frame,stroke,phase),size=original[:2]
        if skin not in meshes:meshes[skin]=size
        require(meshes[skin]==size and 1<=station<=6 and 0<=frame<TICKS and 0<=stroke<12 and 0<=phase<=1,original)
        key=(skin,station,frame)
        require(key not in seen,key)
        seen.add(key)
        active=.02<phase<.987
        for source,data in enumerate((original,fitted)):
            gap,bones=data[2:]
            stats=pools[source]
            add(stats['all'],size,gap)
            if active:
                add(stats['swing'],size,gap)
                add(stats[skin],size,gap)
                add(stats[PANELS[station-1]],size,gap)
                if abs(phase-IMPACT)<.03:add(stats['impact'],size,gap)
            if source and min(gap)<-TOL:
                offending.append(dict(skin=skin,station=station,frame=frame,stroke=stroke,phase=phase,
                    gaps_cm=dict(zip(PARTS,gap)),nearest=dict(zip(PARTS,bones))))
    require(len(seen)==len(meshes)*6*TICKS,'Missing a clip or a frame')
    for label,meta,pool in zip(('Before','After'),(before,after),pools):
        meta['metrics']=pool
        for k in ['swing','impact','all']:
            d=pool[k]
            print(label,k,d['frames'],'frames',d['core'],'core',d['edge'],'edges',d['minimum_cm'])
    if publish:
        proof=json.loads((REPORT/'Practice.json').read_text())
        require(proof['rows_sha256']==after['contacts'],'Publish the corresponding practice run first')
        require(set(proof['rigs'])==set(meshes),'Incomplete wardrobe')
        record=dict(tolerance_cm=TOL,reference=before,adjusted=after,mesh_counts=meshes,exceptions=offending,
            units='Centimetres in performer space',
            sampling='All weighted vertices at 60 Hz. An active swing covers 2% to 98.7% of the action. The impact window spans ±3% around frame 26 of 60.',
            core='Solid central cylinders of the bell and exposed shaft. The shaft excludes palms, fingers and terminal wraps seated on the grip.',
            edge='Estimated outer surfaces of the cast bell, brass rim, telescoping shaft and flared collar. Decorative carving and leather grip are excluded.',
            limitations='Vertex tests can miss a triangle crossing between samples or a whole prop enclosed by a body. Distances are conservative local bounds.')
        (REPORT/'PracticeClearance.json').write_text(json.dumps(record,indent=2)+'\n')
    return offending


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('baseline')
    p.add_argument('tag')
    p.add_argument('--publish',action='store_true')
    audit(**vars(p.parse_args()))
