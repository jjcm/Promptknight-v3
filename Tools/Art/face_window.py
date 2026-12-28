"""Compare the area of a moving avatar inside different UE camera frusta.

Run the visit harness with -NightLenses -NightFrameAudit. Lens 2 is the
actual camera, recorded separately in walk.csv as a cross-check. Lens 4
is the earlier overhead shoulder. This is a framing test, not occlusion.
"""
from argparse import ArgumentParser
from pathlib import Path
from collections import defaultdict
import json
import numpy as np

ROOT=Path(__file__).resolve().parents[2]


def longest(mask):
    d=np.diff(np.r_[0,mask,0])
    start=np.nonzero(d>0)[0]
    span=np.nonzero(d<0)[0]-start
    return (int(span.max()),int(start[span.argmax()])) if span.size else (0,-1)


def record(path,arms):
    def load(key):
        a=np.loadtxt(path/(key+'.csv'),delimiter=',',skiprows=1,ndmin=2)
        assert np.isfinite(a).all(),path
        return a
    f,l,t=map(load,('frame','lens','walk'))
    assert np.array_equal(t[:,0],np.arange(len(t))) and (np.abs(np.diff(t[:,1])-1/30)<2e-5).all(),path
    assert np.array_equal(np.unique(t[:,10]),[0,1]) and (np.diff(t[:,10])>=0).all(),path
    assert np.array_equal(f[:,:2],l[:,:2]) and np.array_equal(f[:,2],l[:,5]),path
    assert (f[:,5]==1024).all() and (f[:,4::2][:,:3]<=f[:,5::2]).all(),path
    assert 2 in f[:,1],path
    for tag in np.unique(f[:,1]):
        if arms and tag not in arms:continue
        group=f[:,1]==tag
        a,c=f[group],l[group]
        assert np.array_equal(c[:,0],t[:,0]),path
        if tag==2:
            assert np.allclose(c[:,2:5],t[:,11:14],atol=.015,rtol=0),path
            assert np.array_equal(c[:,5],t[:,14]),path
        last=np.maximum.accumulate(np.where(c[:,5]>0,t[:,1],-1))
        held=(t[:,1]-last)<.13
        side,up,depth,across,rise,reach=c[:,7:].T
        bell=(depth>0)&(np.hypot(side,up)<16+.028*depth)
        close=(depth>0)&(depth<185)
        face=(reach>=10)&(abs(across)<.8847253*reach)&(abs(rise)<.8847253*reach*9/16)
        share=np.where(held,0.,a[:,4]/a[:,5])
        trunk=np.where(held,0.,a[:,8]/np.maximum(a[:,9],1))
        head=np.where(held,0.,a[:,6]/np.maximum(a[:,7],1))
        step=np.linalg.norm(np.diff(c[:,2:5],axis=0),axis=1)
        yield int(tag),dict(path=path.name,share=share,trunk=trunk,head=head,held=held,face=face,
            tool=bell,guard=a[:,2],climb=a[:,3].astype(bool),near=(a[:,10]>0),close=bell&close,
            step=step,empty=longest(share==0),weak=longest(share<.10))


def summary(rows,top):
    col=lambda name:np.concatenate([r[name] for r in rows])
    rate=lambda a:round(100*float(np.mean(a)),3) if len(a) else None
    count=lambda a:int(np.count_nonzero(a))
    share,step,climb=map(col,('share','step','climb'))
    def bad(name):
        u=sorted(rows,key=lambda r:-r[name][0])[:top]
        return [dict(run=r['path'],at=r[name][1],frames=r[name][0]) for r in u if r[name][0]]
    return dict(routes=len(rows),frames=len(share),guard=count(col('guard')),held=count(col('held')),
        empty=count(share==0),under_five=count(share<.05),under_ten=count(share<.1),
        poor_climbing=count(share[climb]<.1),climbing=count(climb),bare_routes=sum(r['empty'][0]>0 for r in rows),
        no_head_or_trunk=count((col('trunk')==0)&(col('head')==0)),near_plane=count(col('near')),
        mean_in_frame=rate(share),p01_in_frame=rate([np.percentile(share,1)]),
        face_center=rate(col('face')),head=rate(col('head')),core=rate(col('trunk')),
        tool_center=count(col('tool')),near_center=count(col('close')),
        p99_step_cm=round(float(np.percentile(step,99)),2),peak_step_cm=round(float(step.max()),2),
        max_empty=max(r['empty'][0] for r in rows),max_weak=max(r['weak'][0] for r in rows),
        longest_empty=bad('empty'),longest_weak=bad('weak'))


def main():
    p=ArgumentParser(description=__doc__)
    p.add_argument('sets',nargs='+')
    p.add_argument('--top',type=int,default=5)
    p.add_argument('--arms',type=int,nargs='+')
    p.add_argument('--out',type=Path)
    p.add_argument('--expect',type=int)
    p.add_argument('--rig',action='store_true')
    p.add_argument('--path',action='store_true')
    p.add_argument('--detail',action='store_true')
    args=p.parse_args()
    data=defaultdict(list)
    routes=set()
    for name in args.sets:
        for file in sorted((ROOT/'Saved/Shots').glob(name+'_*/frame.csv')):
            stem=file.parent.name[len(name)+1:]
            way,rig=stem.split('_',1)
            assert stem not in routes,stem
            routes.add(stem)
            for i,r in record(file.parent,args.arms):
                label=rig if args.rig else way if args.path else 'all'
                data[label,i].append(r)
    assert data
    if args.expect:assert len(routes)==args.expect,len(routes)
    report=dict(hz=30,groups=args.sets,routes=len(routes),samples_per_pose=1024,
        method='Area-stratified sampling of the live skinned surface in Unreal. 83 degree horizontal field, 16:9. Includes the 130 ms guard hold, excludes occlusion. Tool centre is a screen-space estimate. Lens 2 is the game. Lens 4 is the previous camera.',lenses={})
    keys='guard held empty under_five under_ten max_empty max_weak no_head_or_trunk near_plane mean_in_frame face_center tool_center near_center p99_step_cm peak_step_cm'.split()
    print('set lens',' '.join(keys))
    for (label,i),rows in sorted(data.items()):
        if label=='all':assert len(rows)==len(routes),i
        stats=summary(rows,args.top)
        report['lenses'].setdefault(label,{})[i]=stats
        print(label,i,*(stats[k] for k in keys))
        if args.detail:print(' '.join('%s:%d+%d'%(r['run'],r['at'],r['frames']) for r in stats['longest_weak']))
    if args.out:args.out.write_text(json.dumps(report,indent=2)+'\n')

if __name__=='__main__':main()
