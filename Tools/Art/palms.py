"""Check free gestures and hand plants on the decoded game mesh."""
import argparse,json
from pathlib import Path
import numpy as np
from scipy.spatial.transform import Rotation
from night_bundle import bundle
from beats import unpack


def skin(data,ids,rest,p,r):
    j=data['joints'][ids]
    weights=data['weights'][ids]
    v=data['points'][ids]
    assert np.max(abs(np.sum(weights,axis=1)-1.))<.000001
    out=np.zeros((len(p),len(v),3))
    for i in range(j.shape[1]):
        b=j[:,i]
        offset=v-rest[b]
        out+=weights[None,:,i,None]*(p[:,b]+np.einsum('tbij,bj->tbi',r[:,b],offset))
    return out


def still(mesh,bones,track,s,at=None):
    p,r,hz=unpack(bones,track)
    names,_,xyz=zip(*bones)
    w=names.index('wrist'+s)
    h=names.index('palm'+s)
    if at is None:at=len(p)-round(.36*hz)
    ids=[w,h]+[i for i,k in enumerate(names) if k.startswith(('digit'+s,'finger'+s))]
    region=np.flatnonzero((mesh['weights']*np.isin(mesh['joints'],ids)).sum(1)>.5)
    if not len(region):raise ValueError('No mapped glove '+s)
    def peak(v):return round(float(np.max(v)),4)
    sample=skin(mesh,region,np.array(xyz),p[at:],r[at:])
    gap=sample[:,:,2].min(1)
    finger=np.argmin(np.median(sample[:,:,2],axis=0))
    patch=sample[:,finger,:]
    extent=peak(np.linalg.norm(patch[:,:2]-np.median(patch[:,:2],axis=0),axis=1))
    pin=p[at:,w,:2]
    return dict(first=int(at),frames=len(gap),peak_gap_cm=peak(gap),lowest_cm=-peak(-gap),
                skin_drift_cm=extent,wrist_drift_cm=peak(np.linalg.norm(pin-np.median(pin,axis=0),axis=1)))


def inspect(path,marks=None):
    mesh={}
    key,_,bones,tracks,*_=bundle(path,mesh=mesh)
    names=[n for n,_,_ in bones]
    result={}
    def norm(q):return np.linalg.norm(q,axis=-1)
    def angle(v,w):return np.degrees(np.arccos(np.clip((v*w).sum(1)/(norm(v)*norm(w)),-1.,1.)))
    for action,track in tracks.items():
        if track[1]>=0:continue
        p,r,hz=unpack(bones,track)
        for side in 'RL':
            e,w,h=[names.index(k+side) for k in ['elbow','wrist','palm']]
            turn=r[:,e].transpose(0,2,1)@r[:,w]
            def steps(q):
                diff=q[1:]@q[:-1].transpose(0,2,1)
                return np.degrees(Rotation.from_matrix(diff).magnitude())*(hz/60.)
            samples=dict(bend=angle(p[:,w]-p[:,e],p[:,h]-p[:,w]),local=steps(turn),world=steps(r[:,w]))
            twist='roll'+side+'1'
            if twist in names:samples['sleeve']=steps(r[:,names.index(twist)])
            for metric,values in samples.items():
                i=int(np.argmax(values))
                if metric not in result or values[i]>result[metric]['degrees']:
                    result[metric]=dict(degrees=round(float(values[i]),4),clip=action,side=side,frame=i)
    result['hold']={s:still(mesh,bones,tracks['down'],s,marks and marks.get(s)) for s in 'RL'}
    return key,result


def locate(key):
    direct=Path(key)
    if direct.is_file():return direct
    for root in (Path('Content/Wardrobe'),Path('Saved/QA/local/Skins')):
        f=root/(key+'.pns')
        if f.is_file():return f
    raise FileNotFoundError(key)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('actors',nargs='+')
    p.add_argument('--report',type=Path)
    args=p.parse_args()
    report={}
    for actor in args.actors:
        key,row=inspect(locate(actor))
        report[key]=row
        measures=[k+':'+str(round(v['degrees'],1))+'/'+v['clip']+v['side'] for k,v in row.items() if 'degrees' in v]
        hands=[s+' floor '+str(round(a['lowest_cm'],2))+'..'+str(round(a['peak_gap_cm'],2))+' drift '+str(round(a['skin_drift_cm'],2))
               for s,a in row['hold'].items()]
        print(key,*measures,*hands)
    if args.report:args.report.write_text(json.dumps(report,indent=2)+'\n')
