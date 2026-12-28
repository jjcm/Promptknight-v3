"""Measure the actual rendered wheel sections during approach, retreat and zoom."""
from argparse import ArgumentParser
import math
import json
import re
from pathlib import Path
from still_life import write

root=Path(__file__).resolve().parents[2]
# Twice visit exactly the same lens and tripod in the overlap so both
# versions can be inspected side by side at the true transition scale.
route=[
    ('cab',6,90,False),('ahead',35,90,False),('out',51,90,False),
    ('back',65,90,True),('test',51,90,True),('close',41,90,False),
    ('field',90,90,True),('sight',90,38,False),('release',90,90,True),
    ('field2',175,88,True),('scope',175,22,False),('return',175,88,True),
    ('road',90,79,True),('park',15,79,False)]
plan=[]
for key,r,fov,_ in route:
    axis=(.28,-.91,.39)
    eye=[round(a*100*r/math.hypot(*axis),4) for a in axis]
    eye[2]+=72
    plan.append((key,eye,(0,0,72),fov))


def check(tag):
    assert re.fullmatch('[a-z][a-z0-9]+',tag)
    path=root/'Saved'/(tag+'.log')
    text=path.read_text(errors='replace')
    assert 'Error:' not in text and 'Ensure condition failed' not in text
    rows=[]
    latest=None
    for line in text.splitlines():
        if 'Rim view ' in line:
            values=line.split('Rim view ')[1].split()
            latest=float(values[0]),float(values[3]),int(values[5]),float(values[7]),int(values[9])
        if 'Rim check ' in line:
            label,count,_,tris,_=line.split('Rim check ')[1].split()
            key,dist,fov,low=route[len(rows)]
            assert label==key and int(count)==4
            assert latest,(line,latest)
            cm,lens,width,pixels,far=latest
            assert abs(lens-fov)<.2 and abs(cm-dist*100)<60,(label,latest)
            assert width==1920 and bool(far)==low and int(tris)==(446 if low else 3166),(label,latest,tris)
            assert (root/'Saved'/'Shots'/tag/('axle_'+key+'.png')).exists()
            rows.append(dict(camera=label,metres=round(cm/100,2),fov=lens,diameter_px=pixels,
                             section_triangles=int(tris),wheels=int(count),distant=low))
            latest=None
    assert len(rows)==len(plan)
    print(len(rows),'viewpoints',sum(r['distant'] for r in rows),'far')
    return dict(method='Unreal render at 1920 × 1080. Each camera holds for 32 frames. Counts are taken from the visible wheel sections. The same 51 m camera is visited on the way out and on the way back.',source=tag,views=rows)


if __name__=='__main__':
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('tag',nargs='?')
    parser.add_argument('--publish',action='store_true')
    args=parser.parse_args()
    if args.tag:
        result=check(args.tag)
        if args.publish:
            (root/'Proof/Validation/Island/Rims.json').write_text(json.dumps(result,indent=2)+'\n')
    else:
        write(root/'Saved/Views/rims.csv',{'axle':plan})
