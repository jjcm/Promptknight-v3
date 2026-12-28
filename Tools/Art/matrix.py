"""Audit completed 12s trials from Unreal's gameplay animator."""
import argparse,csv,json,statistics,hashlib
from pathlib import Path
from measure import PROOF,REPORTS,ROOT,digest

PROFILES=['Combat','Steep aim','Slope','Weapon switch','Glide and win','Strafe','Glide and loss','Reload cancel']
STRESS=['Aim and turn','Snap pitch','Interrupted heal','Snap yaw']
ALL_PROFILES=PROFILES+STRESS
ARMS=['Pistol','SMG','Rifle','Shotgun','Sniper']
QUALITY={
    'grip_max_cm':(.25,min),
    'plant_p95_cm':(1.,min),
    'slide_p95_cm_per_frame':(1.,min),
    'face_gap_min_cm':(.8,max),
    'gear_floor_min_cm':(.9,max),
    'joint_max_deg':(35,min),
    'gear_turn_max':(22,min),
    'root_max_cm':(8.5,min),
}
RATE={'slide_p95_cm_per_frame','joint_max_deg','gear_turn_max','root_max_cm'}

def compare(v,k):
    norm=float(v['hz'])/60
    return float(v[k])*(norm if k in RATE else 1)

def stats(rows):
    block={}
    for field,(cut,better) in QUALITY.items():
        worst=min if better==max else max
        found=worst(rows,key=lambda x:compare(x,field))
        flags=[r for r in rows if better(compare(r,field),cut)==cut and compare(r,field)!=cut]
        peak=round(compare(found,field),5)
        block[field]=dict(peak=peak,flags=len(flags),median=round(statistics.median(compare(r,field) for r in rows),5),
                         origin={key:found[key] for key in ('skin','profile','weapon','hz','joint','time_s')})
    return block

def process(file,args):
    with file.open() as f:data=list(csv.DictReader(f))
    keys=list(dict.fromkeys(r['skin'] for r in data))
    rates=sorted(set(int(r['hz']) for r in data))
    stress=all(int(r['profile'])>=len(PROFILES) for r in data)
    scenarios=range(len(PROFILES),len(ALL_PROFILES)) if stress else range(len(PROFILES))
    expected={(name,hz,weapon,profile) for name in keys for hz in rates for weapon in range(5) for profile in scenarios}
    supplied={(r['skin'],int(r['hz']),int(r['weapon']),int(r['profile'])) for r in data}
    metrics=stats(data)
    frames=sum(int(r['frames']) for r in data)
    print(file.stem,len(data),'scenarios',frames,'frames',rates)
    print('Per rendered step at 60 fps. Angular and sliding steps are scaled for other rates.')
    for field,values in metrics.items():
        m=values['origin']
        print(f"{field:26s} {values['peak']:8.4f}   {values['flags']:4d} flags   {m['skin']:12s} {m['hz']:>3} Hz  {ALL_PROFILES[int(m['profile'])]:15s} {ARMS[int(m['weapon'])]}",
              (m['joint']+' '+m['time_s']) if field=='joint_max_deg' else '')
    if args.list:
        k=args.list
        bad=sorted(data,key=lambda v:compare(v,k),reverse=QUALITY[k][1] is min)
        seen=set()
        for e in bad:
            token=(e['skin'],e['profile'],e['joint'] if k=='joint_max_deg' else '')
            if token in seen:continue
            seen.add(token)
            print(f"  {e['skin']:12s} {e['profile']} {e['weapon']} {e['hz']:3s} {compare(e,k):7.3f}",
                 e['joint'],e['time_s'],e['face_gap_at_s'],e['gear_floor_at_s'])
            if len(seen)>=10:break
    if not args.publish:return
    assert len(expected)==len(supplied)==len(data) and expected==supplied
    assert all(int(e['frames'])==int(e['hz'])*12 and int(e['tracks'])==51 for e in data)
    assert rates==[24,30,45,60,90,120]
    report=dict(scenarios=len(data),frames=frames,rates=rates,actions=STRESS if stress else PROFILES,weapons=ARMS,
        units='cm, degrees. Slide and angle steps and root travel scaled to 1/60 of a second.',
        metrics=metrics,profiles_by_skin={})
    for k in keys:
        samples=[e for e in data if e['skin']==k]
        report['profiles_by_skin'][k]=dict(metrics=stats(samples))
        package=ROOT/'Content'/'Wardrobe'/(k+'.pns')
        if not package.exists():package=ROOT/'Saved'/'Skins'/(k+'.pns')
        if package.is_file():report['profiles_by_skin'][k]['sha256']=digest(package)
    name=args.publish
    (REPORTS/(name+'.csv')).write_bytes(file.read_bytes())
    (REPORTS/(name+'.json')).write_text(json.dumps(report,indent=2)+'\n')
if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('files',type=Path,nargs='+')
    p.add_argument('--list',choices=QUALITY.keys())
    p.add_argument('--publish',type=str)
    args=p.parse_args()
    for file in args.files:process(file,args)
