"""Report the worst arm positions and relative movement for a rehearsal."""
from collections import defaultdict
import argparse,csv
from pathlib import Path
import numpy as np

def load(tag):
    data=defaultdict(list)
    with (Path("Saved")/(tag+"-reach.csv")).open() as f:
        rows=csv.reader(f)
        header=next(rows)[1:]
        for line in rows:data[line[0]].append(line[1:])
    return {k:np.array(v,'f').view([(h,'f') for h in header]).ravel().view(np.recarray) for k,v in data.items()}

def report(tables,scenario=None):
    for key,x in tables.items():
        if scenario is not None:
            x=x[x.profile==scenario]
            if not len(x):continue
        handoff=((x.profile==10) & np.logical_or(
            (x.seconds%3.45>=.92) & (x.seconds%3.45<1.17),
            (x.seconds%3.45>=1.33) & (x.seconds%3.45<1.63))) | (((x.profile==4)|(x.profile==6)) & (
            ((x.seconds>1.4)&(x.seconds<1.69))|((x.seconds>2.85)&(x.seconds<3.081))|
            ((x.seconds>4.96)&(x.seconds<5.24))|((x.seconds>5.8)&(x.seconds<6.26))|
            ((x.seconds>7.27)&(x.seconds<7.51))))
        def where(row):return '%d.%d.%d @ %.3f'%(row.profile,row.gun,row.side,row.seconds)
        def item(measure,high=False):
            a=measure[handoff]
            i=a.argmax() if high else a.argmin()
            return '%s %s'%(round(float(a[i]),1),where(x[handoff][i]))
        if not handoff.any():continue
        print(key,'n',handoff.sum(),'width',round(float(x.width[0]),2),end=' ')
        print('face',item(np.minimum.reduce([x.head_upper,x.head_sleeve,x.head_hand])),
            'chest',item(x.chest),'elbow',item(x.bend,True),'back',item(x.ux))

def sequence(x,profile=10,gun=0,side=0,at=1.033,hz=60,extent=.135):
    a=x[(x.profile==profile)&(x.gun==gun)&(x.side==side)&(np.abs(x.seconds-at)<extent)&(x.hz==hz)]
    print(' sec  bend   head distances     rib     upper arm        forearm       palm ')
    for r in a:print('%5.3f '%r.seconds,*(('%3d'%round(float(r[k]))) for k in a.dtype.names[7:]))

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tag",nargs="+")
    parser.add_argument("--scenario",type=int)
    parser.add_argument("--show")
    args=parser.parse_args()
    for name in args.tag:
        data=load(name)
        print(name)
        if args.show:sequence(data[args.show])
        else:report(data,args.scenario)
