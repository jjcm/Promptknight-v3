"""Compare sleeve strain, ledge contact and movement on final Unreal frames.

Run with -NightStunts -NightSkinTrace -NightPoseTrace. Input is actual runtime
movement. Ring area can change as the surface folds. It is not enclosed volume.
"""
from argparse import ArgumentParser
import csv
from skin_motion import Skin, SAVED, ROOT, np, json
from material_rings import evaluate
from load_stress import analyze


def frames(tag):
    by_skin={}
    for r in csv.DictReader((SAVED.parent/(tag+'.csv')).open()):
        if r['part']!='climb' or r['rig']!='biped':continue
        by_skin.setdefault(r['skin'],[]).append(r)
    return by_skin


def analyze_skin(tag,key,rows):
    s=Skin(tag,key)
    climb=(s.test>=6)&(s.test<=8)
    chosen=np.flatnonzero(climb)
    assert len(rows)==len(chosen)
    for i,r in zip(chosen,rows):
        assert (s.rate[i],s.test[i],s.index[i])==tuple(int(r[k]) for k in ['hz','test','frame'])
    parts=['shoulder','elbow','wrist','palm']
    bones=[j for j,b in enumerate(s.bones) if b[:-1] in parts or b.startswith('roll')]
    fore=[j for j in bones if not s.bones[j].startswith('shoulder')]
    if len(bones)<8:raise ValueError(s.bones)
    cache=SAVED/tag/(key+'-load.npz')
    if cache.exists():
        with np.load(cache) as data:
            assert np.array_equal(data['info'],s.info)
            area=data['areas'][chosen]
    else:
        area=analyze(s,chosen)
    ringfile=SAVED/tag/(key+'-rings.npz')
    if ringfile.exists():
        with np.load(ringfile) as data:
            assert np.array_equal(data['info'],s.info)
            labels,regions=json.loads(str(data['labels'])),data['results']
    else:
        labels,regions=evaluate(s) or ([],None)
    idx=[j for j,label in enumerate(labels) if label['end'][:-1] in parts[1:]]
    arm=area[:,bones].sum(axis=1)
    forearm=area[:,fore].sum(axis=1)
    assert np.min(forearm[:,0])>0
    def at(t):return s.describe(int(chosen[t]))
    read=lambda label:np.asarray([float(r[label]) for r in rows])
    # Compare the same part of the planted interval on each height and speed.
    def precision():
        locked=(s.phase[chosen]>=.22)&(s.phase[chosen]<=.36)
        gap=np.maximum(read('zoneR'),read('zoneL'))
        return dict(wall_max_cm=read('depth').max(),worst_grip_cm=gap[locked].max(),
                    mean_grip_cm=gap[locked].mean(),over_cm=int((gap[locked]>1.).sum()),
                    holding=int(locked.sum()))
    def strain(selected):
        return dict(load=100*selected[:,3].sum()/selected[:,0].sum(),
                    severe=100*selected[:,4].sum()/selected[:,0].sum(),
                    flat=100*selected[:,6].sum()/selected[:,0].sum(),
                    peak_severe=100*(selected[:,4]/selected[:,0]).max(),
                    peak=at(np.argmax(selected[:,4])))
    section=None
    if idx:
        patch=regions[idx][:,chosen]
        j,t=np.unravel_index(patch[:,:,0].argmin(),patch.shape[:2])
        section=dict(min=patch[j,t,0],axis=patch[j,t,1],at=at(t),
                     which=labels[idx[j]],count=len(idx),folds=int(patch[:,:,4].sum()),
                     under_third=int(np.count_nonzero(patch[:,:,0]<1/3)))
    # Spatial angular speeds on the final global transforms. Exclude action cuts.
    continuous=chosen[s.index[chosen]>0]
    q=s.spin[:,bones]
    rel=q[continuous]@q[continuous-1].swapaxes(-1,-2)
    ang=np.arccos(np.clip(.5*(np.trace(rel,axis1=-2,axis2=-1)-1),-1,1))
    speed=ang*s.rate[continuous,None]
    t,j=np.unravel_index(speed.argmax(),speed.shape)
    angular=dict(mean=speed.mean(),p95=np.percentile(speed,95),peak=speed[t,j],
                 at=s.describe(int(continuous[t])),bone=s.bones[bones[j]])
    return dict(key=key,frames=len(chosen),arm=strain(arm),forearm=strain(forearm),whole=strain(area[:,-1]),
                contact=precision(),angular=angular,section=section)


def analyze_group(tag,keys):
    raw=frames(tag)
    rows=[analyze_skin(tag,k,raw[k]) for k in keys]
    summary=dict(poses=sum(r['frames'] for r in rows),characters=len(rows))
    for name in ('arm','forearm','whole'):
        summary[name]={m:np.mean([r[name][m] for r in rows]) for m in ('load','severe','flat')}
    summary['peak']=max(r['angular']['peak'] for r in rows)
    summary['wall_cm']=max(r['contact']['wall_max_cm'] for r in rows)
    summary['worse_hand_cm']=max(r['contact']['worst_grip_cm'] for r in rows)
    summary['over_cm']=sum(r['contact']['over_cm'] for r in rows)
    summary['plant_frames']=sum(r['contact']['holding'] for r in rows)
    summary['rings_below_third']=sum(r['section']['under_third'] for r in rows if r['section'])
    return dict(source=tag,summary=summary,items=rows)


def compare(group):
    base=group[0]['items']
    fmt=lambda v:f'{v:.2f}'
    for j,x in enumerate(base):
        stats=[]
        for table in group:
            t=table['items'][j]
            assert x['key']==t['key'] and t['frames']==x['frames']
            stats.append(' '.join(fmt(v) for v in [t['forearm']['severe'],t['arm']['severe'],
                t['section']['min'] if t['section'] else -1,t['contact']['worst_grip_cm'],
                t['contact']['wall_max_cm'],t['angular']['peak']]))
        print(x['key'], ' -> '.join(stats))
    for g in group:print(g['source'],json.dumps(g['summary'],default=float))


def main():
    cli=ArgumentParser(description=__doc__)
    cli.add_argument('tag',nargs='+')
    cli.add_argument('--keys',nargs='+')
    cli.add_argument('--out',type=str)
    args=cli.parse_args()
    keys=args.keys or sorted(frames(args.tag[-1]))
    assert keys
    groups=[analyze_group(tag,keys) for tag in args.tag]
    compare(groups)
    if args.out:
        report=dict(method='Measurements of the final skinned surface when climbing ledges of 1.02, 1.62 and 2.30 metres. Each arm statistic uses the dominant joint at each triangle corner. Percentages describe surface area in the rest pose, averaged equally across skins.',
          strain='Load counts distortion beyond 2x stretch or half the original length on either principal axis. Severe counts beyond 3x or a third. Flat counts area below one quarter. The section statistic follows a closed material ring, including any folding.',
          movement='Angular speeds are world-space radians per second. Hand gaps are centimetres to the contact patch during the central hold from 22 to 36 percent of the action. Wall depth uses every measured vertex at every phase.',groups=groups)
        with open(args.out,'w') as stream:json.dump(report,stream,indent=2,default=float)


if __name__=='__main__':main()
