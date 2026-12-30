"""Motion QC using the same positions, bind matrices and 4-influence skin as Unreal.
Run on Sabin. Distinguish image agreement, joint reach and visible ground contact.
"""
import argparse,json
from pathlib import Path
import numpy as np
import pose,timing,grip
from export import load_clip

def stats(v):
    q=np.asarray(v).ravel()
    return {k:round(float(x),4) for k,x in [('mean',np.mean(q)),('p95',np.percentile(q,95)),('max',np.max(q))]}
def vertices(a,p,r,selection):
    m=a.surface()
    j=m['joints'][selection].astype(int)
    w=m['weights'][selection]
    v=m['v'][selection].astype('f')
    rot=r.astype('f')
    offset=(p-np.einsum('tbij,bj->tbi',r,a.p)).astype('f')
    # A time x vertices x 3 x 3 gathered rotation array can exceed a GiB
    # for just one influence. Stream the active joints and sum each vertex
    # in its original order while checking reach and stock clearance.
    if w.dtype==np.float32 and len(p)*len(j)>=32768:
        from motion_kernel import skinner
        frames,bones=rot.shape[:2]
        if (rot.shape!=(frames,bones,3,3) or offset.shape!=(frames,bones,3)
            or v.shape!=(len(j),3) or j.shape!=(len(v),4) or w.shape!=j.shape
            or int(j.min())<0 or int(j.max())>=bones):
            raise ValueError('Invalid skin weights or skeleton')
        data=[np.require(q,dtype=t,requirements=['C','A']) for q,t in zip(
              (j,w,v,rot,offset),('i8','f','f','f','f'))]
        out=np.empty((frames,len(j),3),dtype='f')
        skin=skinner()
        skin(frames,len(j),bones,*(q.ctypes.data for q in data),out.ctypes.data)
        return out
    return reference(j,w,v,rot,offset)

def reference(j,w,v,rot,offset):
    out=np.zeros((len(rot),len(j),3),dtype='f')
    for i in range(4):
        k=j[:,i]
        out+=(np.einsum('tvij,vj->tvi',rot[:,k],v)+offset[:,k])*w[None,:,i,None]
    return out

def contact(a,clip,p,r):
    metrics={}
    m=a.surface()
    t=np.arange(len(p))/len(p)
    roots=clip.meta.get('contact')
    parts=[]
    if a.kind=='biped':
        parts=[('ankleR',['toeR'],'right'),('ankleL',['toeL'],'left')]
    elif a.kind=='quadruped':
        parts=[(s,[],s) for s in ['frontR','frontL','backR','backL']]
    elif a.kind=='crawler':
        parts=[(name,[],name) for name in a.aux['feet']]
    for end,bones,phase in parts:
        index=[a.index[k] for k in [end]+bones]
        weight=(np.isin(m['joints'],index)*m['weights']).sum(1)
        select=np.flatnonzero((weight>.63)&(m['v'][:,2]<a.h*.19))
        if not len(select):continue
        path=vertices(a,p,r,select)
        low=path[:,:,2].min(1)
        record={'min_z':float(low.min()),'max_z':float(low.max())}
        if roots and phase in roots:
            c=roots[phase]
            q=timing.periodic_delta(t-c)
            duty=roots['duty'] if not isinstance(roots['duty'],dict) else roots['duty'][phase]
            nf=np.flatnonzero(abs(q)<duty*.5)
            nf=nf[np.argsort(q[nf])]
            surface=path[nf].copy()
            surface+=q[nf,None,None]*np.array(roots['forward'])[None,None,:]*clip.stride
            record['frames']=len(nf)
            record['gap_cm']=stats(abs(low[nf]))
            if len(nf)>1:
                z=(surface[1:,:,2]+surface[:-1,:,2])*.5
                n=np.argmin(z,axis=-1)
                disp=np.diff(surface,axis=0)[np.arange(len(n)),n,:2]
                record['grounded_step_cm']=stats(np.linalg.norm(disp,axis=1))
                record['integrated_slide_cm']=round(float(np.linalg.norm(disp.sum(0))),4)
        metrics[end]=record
    return metrics

def edge_sample(a):
    """Hold the same deterministic sample through a whole performance."""
    m=a.surface()
    s=m['v']
    f=m['f']
    # Sample welded-neighbour distances, excluding degenerate and seam edges.
    edges=np.unique(np.sort(np.vstack((f[:,[0,1]],f[:,[0,2]],f[:,[1,2]])),axis=1),axis=0)
    v=np.linalg.norm(s[edges[:,1]]-s[edges[:,0]],axis=1)
    edges=edges[v>.0025*a.h]
    if len(edges)>11000:
        edges=edges[np.random.default_rng(617).choice(len(edges),11000,replace=False)]
    idx,local=np.unique(edges,return_inverse=True)
    source=np.linalg.norm(s[edges[:,0]]-s[edges[:,1]],axis=1)
    if not len(source):raise ValueError('Missing nondegenerate surface')
    return edges,idx,local.reshape(-1,2),source

def packet_actor(a):
    """Keep a read-only view of the rig at game precision, with its own sample cache."""
    from copy import copy
    import influences
    actor=copy(a)
    actor.p=a.p.astype('<f4').astype(float)
    actor.m=dict(a.surface(),weights=influences.quantize(a).astype('f')/255.,
                 v=a.surface()['v'].astype('<f4'))
    actor.__dict__.pop('_skin_grips',None)
    return actor


def packet_transforms(actor,frames,quantize):
    """Reconstruct model space from stored roots and local 16-bit rotations."""
    from scipy.spatial.transform import Rotation
    rotations=quantize(np.stack([frame.local() for frame in frames]))
    r=Rotation.from_quat(rotations).as_matrix().reshape(len(frames),-1,3,3)
    p=np.empty(r.shape[:-1],float)
    p[:,0]=np.asarray([frame.p[0] for frame in frames],dtype='<f4')
    for j,prev in enumerate(actor.parent):
        if j==0:continue
        p[:,j]=p[:,prev]+r[:,prev]@(actor.p[j]-actor.p[prev])
        r[:,j]=r[:,prev]@r[:,j]
    return p,r


def packet_review(a,clips,quantize):
    """Remeasure all 51 movements on the finished skin.

    Keep the byte weights, rest positions, roots and local rotations at
    packet precision. Never feed reconstructed joints back into the take.
    """
    import production_quality as gate
    if set(clips)!=gate.TRACKS:raise ValueError('Incomplete movement library')
    actor=packet_actor(a)
    sample=edge_sample(actor)
    report=dict(edges=len(sample[0]),samples=0,tracks={},warnings=[],blockers=[])
    for name,take in sorted(clips.items()):
        frames=take['poses']
        if len(frames)<12:raise ValueError('Truncated movement')
        ids=np.linspace(0,len(frames)-1,min(21,len(frames))).astype(int)
        p,r=packet_transforms(actor,[frames[i] for i in ids],quantize)
        row=stretch(actor,p,r,sample=sample)
        if not gate.finite(row):raise ValueError('Invalid packed movement')
        report['samples']+=len(ids)
        report['tracks'][name]=row
        if row['p01']<gate.EDGE_MIN[1] or row['p99']>gate.EDGE_MAX[1]:
            report['blockers'].append(name)
        elif row['p01']<gate.EDGE_MIN[0] or row['p99']>gate.EDGE_MAX[0]:
            report['warnings'].append(name)
    return report


def stretch(a,p,r,*,sample=None):
    m=a.surface()
    s=m['v']
    edges,idx,local,source=edge_sample(a) if sample is None else sample
    ii=np.linspace(0,len(p)-1,min(21,len(p))).astype(int)
    motion=vertices(a,p[ii],r[ii],idx)
    lengths=np.linalg.norm(motion[:,local[:,1]]-motion[:,local[:,0]],axis=2)
    ratio=lengths/source[None,:]
    worst=int(np.argmax(ratio.max(0)))
    edge=edges[worst]
    return dict(p01=round(float(np.quantile(ratio,.01)),3),p99=round(float(np.quantile(ratio,.99)),3),
                worst=round(float(ratio.max()),3),origin=np.round(s[edge[0]],2).tolist(),
                influenced_by=[a.names[j] for j in m['joints'][edge,0]])

def audit(clip,full=True,*,sample=None):
    a=clip.actor
    p,r=clip.matrices()
    assert np.isfinite(p).all() and np.isfinite(r).all()
    assert np.max(np.abs(np.linalg.det(r)-1.))<.0005
    actual=p[:,1:]-p[:,a.parent[1:]]
    expected=r[:,a.parent[1:]]@a.rel[None,1:,:,None]
    err=np.linalg.norm(actual-expected[:,:,:,0],axis=-1).max()
    assert err<.001,(clip.name,err)
    rate=(len(p)-int(not clip.loop))/clip.duration
    ext=np.r_[r[-1:],r] if clip.loop else r
    omega=timing.vectors(ext[1:]@ext[:-1].transpose(0,1,3,2))
    degrees=np.degrees(np.linalg.norm(omega,axis=-1))
    worst_frame,worst_joint=np.unravel_index(np.argmax(degrees),degrees.shape)
    summary=dict(max_fk_error_cm=float(err),duration_seconds=clip.duration,
                 angular_step_degrees=stats(degrees),angular_speed_degrees=stats(degrees*rate),
                 worst_joint=a.names[worst_joint],worst_frame=int(worst_frame)+int(not clip.loop),
                 frames=len(p),loop=clip.loop)
    if full and len(p)>=3:
        # Use signed rotation increments. A full-speed reversal can have
        # identical scalar speeds on either side of a visible snap.
        increments=np.r_[omega,omega[:1]] if clip.loop else omega
        accel=np.degrees(np.linalg.norm(np.diff(increments,axis=0),axis=-1))*(rate/60.)**2
        t,j=np.unravel_index(np.argmax(accel),accel.shape)
        summary.update(angular_accel_deg_per_60hz_step2=stats(accel),
                       accel_joint=a.names[j],accel_frame=int(t)+int(not clip.loop))
    if clip.loop:summary['seam_degrees']=stats(degrees[0])
    if clip.gun>=0:
        tracked=np.stack([q.weapon for q in clip.poses])
        assert np.isfinite(tracked).all()
        summary['prop_range_cm']=np.round(np.ptp(tracked,axis=0),3).tolist()
        looped=np.concatenate((tracked[-1:],tracked,tracked[:1]),axis=0) if clip.loop else tracked
        summary['prop_accel_cm_per_60hz_step2']=stats(np.linalg.norm(np.diff(looped,2,axis=0),axis=1)*(rate/60.)**2)
        import clearance,arsenal
        g=clip.gun
        summary['face_gap_cm']=round(min(clearance.gap(q,g,q.weapon,q.weaponR,q.weaponS) for q in clip.poses),4)
        mesh=arsenal.weapon(g)['v']
        summary['gear_floor_cm']=round(float(min(q.weapon[2]+q.weaponS*(mesh@q.weaponR[2]).min() for q in clip.poses)),4)
        if a.kind=='radial':
            right,left=a.aux['gripArms']
            dr=[];dl=[]
            for q in clip.poses:
                handles=clip.meta.get('grips_cm')
                pos=lambda side,target:q.weapon+q.weaponR@(handles[int(side<0)] if handles else np.asarray(target)*q.weaponS+[0.,3.65*side,0.])
                dr.append(np.linalg.norm(q.at('t%d_7'%right)-pos(1,[0.,.5,-.8])))
                dl.append(np.linalg.norm(q.at('t%d_7'%left)-pos(-1,grip.support_point(g))))
            summary.update(rear_grip_error_cm=stats(dr),fore_grip_distance_cm=stats(dl))
        if a.kind=='biped':
            if clip.name.startswith(('aim_','fire_')):
                from facefit import clearance_path
                gap,shift=clearance_path(clip)
                summary['skin_clearance_cm']=round(float(gap.min()),4)
                forward=np.stack([q.weaponR[:,0] for q in clip.poses])
                gaze=r[:,a.index['head'],:,0]
                angles=np.degrees(np.arccos(np.clip(np.sum(gaze*forward,axis=1),-1,1)))
                summary['heading_offset_degrees']=stats(angles)
                if clip.gun:summary['stock_depth_cm']=stats(grip.pad_depth(clip))
            dr=[];dl=[]
            handles=clip.meta.get('grips_cm')
            for q in clip.poses:
                rear,front=handles if handles else (q.weaponS*np.array([0.,1.75,-1.25]),q.weaponS*grip.support_point(clip.gun))
                dr.append(np.linalg.norm(q.at('palmR')-q.weapon-q.weaponR@rear))
                dl.append(np.linalg.norm(q.at('palmL')-q.weapon-q.weaponR@front))
            summary.update(rear_grip_error_cm=stats(dr),fore_grip_distance_cm=stats(dl))
    if full:
        summary['footing']=contact(a,clip,p,r)
        summary['edge_length_ratio']=stretch(a,p,r,sample=sample)
    return summary

def audit_actions(actor,folder,names):
    """Every take here uses the same actor and unmodified bind surface."""
    sample=None
    for name in names:
        clip=load_clip(actor,folder,name)
        if sample is None:
            sample=edge_sample(actor)
        yield name,audit(clip,sample=sample)


def main():
    ap=argparse.ArgumentParser()
    ap.add_argument('roles',nargs='+')
    ap.add_argument('--actions',nargs='+')
    ap.add_argument('--stage',default='cut')
    args=ap.parse_args()
    for key in args.roles:
        path=Path('runs')/key
        folder=path/args.stage
        a=pose.Actor(json.loads((Path('assets')/key/'creature.json').read_text())['bind'])
        report={}
        names=args.actions or sorted(f.stem for f in folder.glob('*.json'))
        for name,row in audit_actions(a,folder,names):
            report[name]=row
            print(key,name,row['worst_joint'],row['angular_step_degrees']['max'],'deg max',
                  {n:round(m.get('integrated_slide_cm',m['min_z']),3) for n,m in row['footing'].items()},
                  row['edge_length_ratio'],flush=True)
        (path/(args.stage+'_audit.json')).write_text(json.dumps(report,indent=2))

if __name__=='__main__':main()
