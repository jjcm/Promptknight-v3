"""Bake short flexible chains on the reconstructed helmet plume and leaf tips.

All excitation is derived from each individual film's edited head path. This
runs only on Sabin. The Unreal rig and the editable GLB get the same joints.
"""
from pathlib import Path
import copy,json
import numpy as np
from scipy.ndimage import gaussian_filter1d
from scipy.spatial.transform import Rotation
from scipy.signal import cont2discrete,lfilter

def response(force,hz,freq,damping,loop):
    omega=2*np.pi*freq
    b,a,_=cont2discrete(([1.],[1.,2*damping*omega,omega**2]),1./hz,method='foh')
    repeat=2+int(np.ceil(1.7*hz/len(force))) if loop else 1
    out=lfilter(b[0],a,np.tile(force,(repeat,1)),axis=0)
    return out[-len(force):]

def derivatives(path,hz,loop):
    # Differentiating unfiltered pixels would amplify one-frame reader error.
    mode='wrap' if loop else 'nearest'
    smooth=gaussian_filter1d(path,max(.74,hz*.024),axis=0,mode=mode)
    pad=np.pad(smooth,((1,1),(0,0)),mode='wrap' if loop else 'edge')
    vel=(pad[2:]-pad[:-2])*(.5*hz)
    acc=(pad[2:]-2*smooth+pad[:-2])*(hz*hz)
    if not loop:acc[[0,-1]]=0.
    return vel,gaussian_filter1d(acc,max(.64,hz*.014),axis=0,mode=mode)

def local_motion(a,poses,link,hz,loop):
    head=a.index['head']
    center=np.stack([q.p[head] for q in poses])
    rotation=np.stack([q.r[head] for q in poses])
    nodes=np.vstack([link['joints'],link['tip']])
    span=link['length']
    output=[]
    # Treat each point on the chain as a short pendulum. A progressively
    # lower natural frequency carries flex down the strand, like a spring.
    for j in range(3):
        lever=nodes[-1]-nodes[j]
        unit=lever/np.linalg.norm(lever)
        probe=center+rotation@(nodes[-1]-a.at('head'))
        speed,acc=derivatives(probe,hz,loop)
        inv=rotation.transpose(0,2,1)
        move=np.einsum('nij,nj->ni',inv,-.85*acc-1.85*speed)
        torque=np.cross(unit,move)/max(12.5,span)
        freq=np.interp(span,[7.,30.],[6.6,5.16])-(.57*j)
        spring=response(torque,hz,freq,.537,loop)
        limit=(.132,.208,.264)[j]
        value=spring*(.49,.72,.85)[j]
        if link.get('style')=='puff':
            # A tightly tied curl moves as a mass. Keep it stiffer
            # towards the tip than an open feather or a long leaf.
            limit=(.104,.108,.088)[j]
            value=spring*(.418,.352,.215)[j]
        size=np.maximum(np.linalg.norm(value,axis=1,keepdims=True),1.e-10)
        value*=np.tanh(size/limit)*limit/size
        output.append(Rotation.from_rotvec(value).as_matrix())
    return np.stack(output,1)

def bend(actor,clips,link,index,ids):
    n=len(actor.names)
    head=actor.index['head']
    newnames=['tuft'+str(index)+'_'+str(i) for i in range(3)]
    actor.names=list(actor.names)+newnames
    actor.parent=np.r_[actor.parent,head,n,n+1]
    actor.index={name:i for i,name in enumerate(actor.names)}
    positions=np.array(link['joints'])
    actor.p=np.vstack([actor.p,positions])
    actor.rel=actor.p-actor.p[actor.parent]
    actor.rel[0]=actor.p[0]
    m=actor.surface()
    # Position along the curve, measured from the immovable collar.
    shaft=np.asarray(link['tip'])-positions[0]
    station=(m['v'][ids]-positions[0])@shaft/(shaft@shaft)
    s=np.interp(station,[.05,.267,.563,.935],[0.,1.,2.,3.])
    w=np.maximum(1.-np.abs(s[:,None]-np.arange(4)),0.)
    w=w*w*(3.-2.*w)
    bones=np.tile([head,n,n+1,n+2],(len(ids),1))
    order=np.argsort(-w,axis=1)
    m['joints'][ids]=np.take_along_axis(bones,order,axis=1)
    m['weights'][ids]=np.take_along_axis(w,order,axis=1)
    summary={}
    for key,track in clips.items():
        poses=track['poses']
        loop=bool(track.get('loop',False))
        hz=(len(poses)-(not loop))/track['length']
        if not 1.<hz<420.:raise ValueError('invalid clip rate')
        relative=local_motion(actor,poses,link,hz,loop)
        displacement=[]
        for i,frame in enumerate(poses):
            r,p=frame.r[head],frame.p[head]
            tip=np.asarray(link['tip'])
            direct=p+r@(tip-actor.at('head'))
            frame.p=np.vstack([frame.p,np.zeros((3,3))])
            frame.r=np.concatenate([frame.r,np.zeros((3,3,3))])
            for k in range(n,n+3):
                p=p+r@actor.rel[k]
                r=r@relative[i,k-n]
                frame.p[k]=p
                frame.r[k]=r
            distance=(p+r@(tip-positions[-1]))-direct
            displacement.append(distance)
        dist=np.linalg.norm(displacement,axis=1)
        step=np.linalg.norm(np.diff(displacement,axis=0),axis=1)
        seam=float(np.linalg.norm(displacement[-1]-displacement[0])) if loop else 0.
        summary[key]=dict(peak_cm=round(float(dist.max()),5),p95_cm=round(float(np.quantile(dist,.95)),5),
                   seam_cm=round(seam,5),max_step_cm=round(float(step.max()),5),hz=round(hz,3))
        if not np.isfinite(dist).all() or (loop and seam>1.21*step.max()+.031):
            raise ValueError(('excessive motion at seam',key,summary[key]))
    return dict(names=newnames,track=summary,length=link['length'])

def resolve(a,clips):
    aux=getattr(a,'aux',{})
    if (aux.get('low_tail') or 'rear_center' in (aux.get('torso') or {})) and not (a.folder/'trim.npy').exists():
        import low_tail
        a,clips,brush=low_tail.install(a,clips)
        if brush:return a,clips,[brush]
    if not (a.folder/'trim.npy').exists():
        import ponytail
        a,clips,lock=ponytail.install(a,clips)
        if lock:return a,clips,[lock]
        import topknot
        return topknot.install(a,clips)
    meta=json.loads((a.folder/'undercoat.json').read_text())
    ids=np.load(a.folder/'trim.npy',allow_pickle=False)
    assert len(ids)+meta['start']<=len(a.surface()['v'])
    prepared={key:dict(clip,poses=[copy.copy(p) for p in clip['poses']]) for key,clip in clips.items()}
    report=[]
    for k,link in enumerate(meta['attachments']):
        stats=bend(a,prepared,link,k,np.flatnonzero(ids==k)+meta['start'])
        report.append(stats)
    for clip in prepared.values():
        for frame in clip['poses']:
            frame.a=a
            frame.idx=a.index
    return a,prepared,report

if __name__=='__main__':
    import pose,export,argparse
    p=argparse.ArgumentParser()
    p.add_argument('folder',type=Path)
    p.add_argument('bank',type=Path)
    args=p.parse_args()
    a=pose.Actor(args.folder)
    clips={x.stem:export.load_clip(a,args.bank,x.stem).as_track() for x in args.bank.glob('*.npz')}
    rig,packed,report=resolve(a,clips)
    (args.folder/'secondary.json').write_text(json.dumps(report,indent=2))
    for link in report:
        print(link['names'],[(key,link['track'][key]['peak_cm']) for key in ['idle','jump','run','win','reload_smg']],flush=True)
