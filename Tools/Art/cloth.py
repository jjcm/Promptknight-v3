"""Summarize free ponytail collision and per-frame travel on the Unreal rig."""
import argparse
import csv
from collections import Counter
import json
import numpy as np
from measure import ROOT, REPORTS, digest

def summarize(name, publish=False):
    with (ROOT/'Saved'/(name+'.csv')).open() as fp:
        rows=list(csv.DictReader(fp))
    assert rows
    ident=rows[0]['skin']
    assert {r['skin'] for r in rows}=={ident}
    def detail(values):
        hit=[r for r in values if int(r['intersections'])]
        def address(r):
            return [r['cut'] if r['cut']!='drive' else int(r['profile']),int(r['gun']),
                    float(r['hz']),int(r['frame']),round(float(r['seconds']),4)]
        info={'samples':len(values),'crossings':len(hit)}
        if hit:
            print('Hit',Counter((r['bone'],r['cut']) for r in hit).most_common(5))
            worst=max(hit,key=lambda r:int(r['intersections']))
            info['worst']=[*address(worst),worst['bone'],int(worst['intersections'])]
        for k in ['speed','acceleration']:
            x=np.array([float(r[k]) for r in values])
            assert np.isfinite(x).all()
            info[k]=dict(zip(['p95','p99','peak'],np.quantile(x,[.95,.99,1]).round(4).tolist()))
            info[k]['at']=address(values[np.argmax(x)])
        return info
    cuts={r['cut'] for r in rows if r['profile']=='-1'}
    assert len(cuts)==51
    def profiles(hz):
        return [r for r in rows if int(r['profile'])>=0 and int(r['hz'])==hz]
    rates=sorted({int(r['hz']) for r in rows if int(r['profile'])>=0})
    info=dict(key=ident,actions=len(cuts),lab=detail([r for r in rows if r['cut']!='drive']),
              play={k:detail(profiles(k)) for k in rates})
    print(ident,info['actions'],'cuts')
    for k,v in [('Lab',info['lab']),*info['play'].items()]:
        print(k,v['samples'],v['crossings'],v.get('worst',''),*[list(v[j].values())[1:] for j in ('speed','acceleration')])
    if publish:
        assert rates==[24,30,45,60,90,120]
        assert all(info['play'][k]['samples']==k*12*40 for k in rates)
        assert all(int(r['intersections'])==0 for r in rows)
        info['package_sha256']=digest(ROOT/'Content/Wardrobe'/(ident+'.pns'))
        info['method']=('The free lock includes triangles with at least one vertex receiving half its weight '
                        'from the braid. Check for transverse edge through face intersections against body '
                        'triangles with a majority body vertex outside the scalp and tie. Test both edge directions '
                        'at each pose, excluding coplanar contact. Travel and velocity change are largest vertex '
                        'values in character space, normalized to cm per 60 Hz step and cm per step squared.')
        info['at']='[clip or profile, weapon, Hz, frame, seconds]'
        dest=REPORTS/'Performances'/ident/'cloth.json'
        dest.write_text(json.dumps(info,indent=2)+'\n')
    return info

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('name',nargs='+')
    parser.add_argument('--publish',action='store_true')
    args=parser.parse_args()
    for tag in args.name:summarize(tag,args.publish)
