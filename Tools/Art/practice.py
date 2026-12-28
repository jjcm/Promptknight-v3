"""Verify the impact frame a player sees when stepping through Tidebreaker.

Use -NightCheck -NightHammers -NightPractice. Keep the impact frame sampled
by the gameplay animator separate from the fractional studio seek.
"""
import argparse,csv,json,math,re,statistics
from roster import expected_cast
from deck_contacts import SAVED,REPORT,fingerprint,require

PANELS=('Wall','Doorway','Angled wall','Upper wall','Low wall','Floorboards')


def snapshot(rows):
    def worst(k):
        return round(max(abs(float(v[k])) for v in rows),4)
    def low(k):
        return round(min(float(v[k]) for v in rows),4)
    misses=[r for r in rows if abs(float(r['plane_gap_cm']))>.5 or abs(float(r['frame_gap_cm']))>.5]
    overlaps=[r for r in rows if min(float(r['closest_cm']),float(r['sole_cm']))<-.5]
    slip=[r for r in rows if float(r['grip_cm'])>.01]
    return dict(swings=len(rows),misses=len(misses),through=len(overlaps),slid=len(slip),
                max_cue_gap_cm=worst('plane_gap_cm'),max_tick_gap_cm=worst('frame_gap_cm'),
                minimum_plane_cm=low('closest_cm'),minimum_floor_cm=low('sole_cm'),
                slip_cm=worst('grip_cm'),peak_degrees=worst('peak_deg'),step_cm=worst('step_cm'),
                median_offset_cm=round(statistics.median(float(r['plane_offset_cm']) for r in rows),3),
                maximum_offset_cm=worst('plane_offset_cm'))


def footwork(path,actors):
    # This checks the two-bone solution against the chosen ankle target.
    # An airborne foot may follow the hips instead of staying planted.
    counts={k:dict(poses=0,bent=0,max_dip_cm=0.,ankle_error_cm=0.)for k in actors}
    seen=set()
    with path.open() as f:
        for v in csv.DictReader(f):
            actor=v['skin']
            key=actor,int(v['station']),int(v['tick'])
            require(key not in seen and actor in actors and 1<=key[1]<=6 and 0<=key[2]<=720,key)
            seen.add(key)
            d=counts[actor]
            dip=float(v['dip_cm'])
            error=float(v['ankle_error_cm'])
            require(math.isfinite(dip) and dip>=0 and 0<=error<=.01,(key,dip,error))
            d['poses']+=1
            d['bent']+=dip>.018
            d['max_dip_cm']=max(d['max_dip_cm'],dip)
            d['ankle_error_cm']=max(d['ankle_error_cm'],error)
    require(len(seen)==len(actors)*len(PANELS)*721,'Incomplete dense poses')
    tallest=max(d['max_dip_cm']for d in counts.values())
    residual=max(d['ankle_error_cm']for d in counts.values())
    bent=sum(d['bent']for d in counts.values())
    print('Knee dip',bent,'of',len(seen),'frames',tallest,'cm max, ankle error',residual,'cm')
    return dict(poses=len(seen),bent=bent,max_dip_cm=tallest,ankle_error_cm=residual,
                measured='Ankle target residual immediately after knee flexion on upright rigs. '
                         'A lifted rear foot can follow the hips. This does not measure global foot slide.',
                actors=counts,pose_sha256=fingerprint(path))


def check(tag,publish=False):
    require(re.fullmatch('[a-z][a-z0-9_]+',tag),tag)
    src=SAVED/(tag+'.csv')
    cmd=next(v for v in src.with_suffix('.log').open(errors='replace') if 'commandline=' in v.lower())
    require('-NightPractice' in cmd and '-NightHammers' in cmd and '-NightPlainGrip' not in cmd,tag)
    roster={p.stem for p in (REPORT/'Mallet').glob('*.json')}
    with src.open() as f:rows=list(csv.DictReader(f))
    observed,actors=set(),set()
    for row in rows:
        skin,station,k=row['skin'],int(row['station']),int(row['stroke'])
        trial=(skin,station,k)
        require(trial not in observed and skin in roster and 1<=station<=len(PANELS) and 0<=k<=11,trial)
        require(all(math.isfinite(float(v)) for key,v in row.items() if key not in ('skin','link')),trial)
        require(abs(float(row['at'])-(.23+.928*k+.79*26/60))<.00001,trial)
        observed.add(trial)
        actors.add(skin)
    require(actors and len(observed)==len(actors)*12*len(PANELS),'Incomplete take')
    chart={p:snapshot([v for v in rows if int(v['station'])==i]) for i,p in enumerate(PANELS,1)}
    totals=snapshot(rows)
    for k,g in chart.items():
        print(k,g['swings'],'miss/through/grip',g['misses'],g['through'],g['slid'],
              'gap',g['max_cue_gap_cm'],g['max_tick_gap_cm'],'floor',g['minimum_floor_cm'],
              'turn',g['peak_degrees'],'step',g['step_cm'])
    print('Totals',totals)
    if publish:
        require(not any(totals[k] for k in ('misses','through','slid')),totals)
        require(actors==roster==expected_cast(),'Missing cast')
        feet=footwork(SAVED/(tag+'-poses.csv'),actors)
        require(feet['bent']>0,'Missing weight transfer')
        data=dict(footwork=feet,actors=len(actors),hz=60,strokes=12,surfaces=chart,summary=totals,
            moving=[k for k in range(12) if 2.61<.23+k*.928+.79*26/60<5.535],
            cue='Frame in the laboratory after interpolation at the marked impact time.',
            tick='First 60 Hz gameplay sample on or after the damage time.',
            limits_cm=dict(impact=.5,through=.5,grip=.01,ankle=.01),
            offset='Distance from the aim point to the hammer center projected onto the selected surface.',
            rows_sha256=fingerprint(src))
        data['rigs']={name:snapshot([r for r in rows if r['skin']==name]) for name in sorted(actors)}
        (REPORT/'Practice.json').write_text(json.dumps(data,indent=2)+'\n')
        (REPORT/'Practice.csv').write_bytes(src.read_bytes())
    return rows


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('tag')
    parser.add_argument('--publish',action='store_true')
    check(**vars(parser.parse_args()))
