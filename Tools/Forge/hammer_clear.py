"""Projected clearance of the Tidebreaker mesh against the actual deformed skin."""
from pathlib import Path
import argparse
import json
import numpy as np
import hammer_motion as bake


def original(joints,weight,verts,bind):
    def sample(p):
        transformed=np.zeros_like(verts)
        for i in range(4):
            idx=joints[:,i]
            x=np.einsum('vij,vj->vi',p.r[idx],verts-bind[idx])+p.p[idx]
            transformed+=weight[:,i,None]*x
        return transformed
    return sample


def sampler(joints,weight,verts,bind):
    """Prepare one immutable bind per review. Keep the array implementation
    for small inputs, other precisions and unavailable native libraries.
    """
    import subprocess
    count,bones=len(joints),len(bind)
    if (joints.shape!=(count,4) or weight.shape!=joints.shape or verts.shape!=(count,3)
            or bind.shape!=(bones,3) or not count or not bones or
            not np.issubdtype(joints.dtype,np.integer)):
        raise ValueError('Invalid hammer sample indices')
    # Validate a private snapshot so changing the caller's influence map
    # cannot change indices between the range check and a native pose.
    idx=np.array(joints,dtype=np.int64,order='C',copy=True)
    if idx.min()<0 or idx.max()>=bones:raise ValueError('Invalid hammer sample indices')
    fallback=original(idx,weight,verts,bind)
    if count<2048 or verts.dtype!=np.float32 or weight.dtype!=np.float32 or bind.dtype!=np.float64:
        return fallback
    import motion_kernel
    try:kernel=motion_kernel.grip_skinner()
    except (OSError,AttributeError,subprocess.CalledProcessError):return fallback
    inputs=[idx,*[np.require(q,requirements=['C','A']) for q in (weight,verts,bind)]]
    def sample(p):
        if p.r.shape!=(bones,3,3) or p.p.shape!=(bones,3):
            raise ValueError('Invalid hammer pose')
        if p.r.dtype!=np.float64 or p.p.dtype!=np.float64:return fallback(p)
        out=np.empty((count,3),dtype=np.float32)
        dynamic=[np.require(q,requirements=['C','A']) for q in (p.r,p.p)]
        kernel(count,*(q.ctypes.data for q in (*inputs,*dynamic,out)))
        return out
    return sample


def measure(role,take='swing',count=24000,save=False,conflicts=None,cuffs=(),*,compact=False,support_roll=.45,windup=False,reach=0,solo=None,partial=False):
    tracks,meta,packet=bake.solve(role,take,save=save,cuffs=cuffs,compact=compact,support_roll=support_roll,windup=windup,reach=reach,solo=solo,partial=partial)
    original=_audit(tracks,meta,packet,count,conflicts)
    if original.get('rig')=='radial':
        import hammer_review
        if hammer_review.obstruction(original)=='wraps':
            repaired=_reseat(role,take,tracks,original,save)
            if repaired is not None:meta=repaired
    if save:
        root=Path('runs')/role/'clips'/take
        (root/'clearance.json').write_text(json.dumps(meta,indent=2)+'\n')
    return meta


def _reseat(role,take,tracks,original,save):
    import hammer_curl,hammer_review
    arms={r['arm'] for strike in original['strikes'] for r in strike.get('wraps',())
          if not hammer_review.wrap_ok(r)}
    if not arms:return None
    seats=hammer_curl.propose(tracks,arms,sampler)
    if not seats:return None
    candidate,meta,packet=bake.solve(role,take,save=False,seats=seats,
                                     partial=original.get('arc_source')=='partial')
    if any(meta.get(k)!=original.get(k) for k in ('motion','film','take','role','arc_source')):return None
    # The linear displacement estimate does not see the chain's change of
    # approach. Repeat every existing check, then test encoded joints.
    _audit(candidate,meta,packet,len(candidate[0][0].a.surface()['v']),None)
    if not hammer_review.quality(meta):return None
    meta['wrap_shift_cm']={str(i):v[3].tolist() for i,v in seats.items()}
    meta['packed_wraps']=hammer_curl.packed_contacts(candidate[0][0].a,packet,sampler)
    if not hammer_review.quality(meta):return None
    if save:bake.save_packet(Path('runs')/role/'clips'/take,packet,meta)
    return meta


def _audit(tracks,meta,packet,count,conflicts):
    a=tracks[0][0].a
    m=a.surface()
    ids=np.unique(np.round(np.linspace(0,len(m['v'])-1,min(len(m['v']),count))).astype(int))
    joints=m['joints'][ids].astype(int)
    weight=m['weights'][ids]
    verts=m['v'][ids]
    part=joints[np.arange(len(ids)),weight.argmax(1)]
    # The palms, fingers, and two wrapping tentacles intentionally touch
    # the shaft. They may never intersect the much larger striking head.
    hand=np.zeros(len(ids),dtype=bool)
    for j,name in enumerate(a.names):
        if name.startswith(('wrist','palm')) or (a.kind=='radial' and name.startswith(
                tuple(f't{i}_' for i in a.aux['gripArms'])) and int(name.split('_')[-1])>=6):
            hand|=part==j
    if 'one_hand' in meta:
        # The counterbalancing hand is part of the body for this take.
        # It must stay clear of the shaft and the striking head.
        hand=np.isin(part,[j for j,n in enumerate(a.names)
                           if n.startswith(('wristR','palmR','fingerR','digitR'))])
        dominant=(np.isin(joints,[a.index['palmR'],a.index['wristR']])*weight).sum(1)>.55
        free=(np.isin(joints,[a.index['palmL'],a.index['wristL']])*weight).sum(1)>.55
        if not dominant.any() or not free.any():raise ValueError('Missing palm surface')
    curled={}
    if a.kind=='radial':
        for arm in a.aux['gripArms']:
            curled[arm]=np.isin(part,[a.index[f't{arm}_{i}'] for i in range(6,10)])
    transform=sampler(joints,weight,verts,a.p)
    collisions=set()
    for track,summary in zip(tracks,meta['strikes']):
        head,shaft,floor,arm=[],[],[],[]
        touch,away=[],[]
        contacts={k:[] for k in curled}
        for j,p in enumerate(track):
            transformed=transform(p)
            w=(transformed-p.weapon)@p.weaponR/p.weaponS
            # Capsules overestimate contact at the cap bevels by <=.8 cm.
            barrel=(np.maximum(np.abs(w[:,0])-21.,np.hypot(w[:,1],w[:,2]-65.)-12.4))*p.weaponS
            rod=np.maximum(np.hypot(w[:,0],w[:,1])-2.62,np.maximum(-13-w[:,2],w[:,2]-55))*p.weaponS
            for limb,m in curled.items():
                if m.any():
                    d=rod[m]
                    contacts[limb].append((float(d.min()),float((d< -1.).mean())))
            if 'one_hand' in meta:
                palm=w[dominant]
                gap=np.hypot(np.hypot(palm[:,0],palm[:,1]),np.maximum(0.,np.abs(palm[:,2]-6.)-18.))-2.55
                touch.append(float(gap.min()*p.weaponS))
                away.append(float(rod[free].min()))
            rod[hand]=np.inf
            if a.kind=='biped':
                collisions.update(part[rod<-.3].tolist())
            if conflicts is not None and a.kind=='biped' and ((rod < -.3).any() or (barrel <= 0).any()):
                # The shell around a collision protects adjacent vertices as
                # they enter and leave the dangerous part of a strike.
                conflicts.update(ids[(rod<.12)|(barrel<.4)].tolist())
            foot=p.transfer[2]+p.weapon[2]+65.*p.weaponS*p.weaponR[2,2]-p.weaponS*(
                21.*abs(p.weaponR[2,0])+12.4*np.hypot(*p.weaponR[2,1:3]))
            head.append((float(barrel.min()),a.names[part[barrel.argmin()]],j))
            shaft.append((float(rod.min()),a.names[part[rod.argmin()]],j))
            floor.append(float(foot))
            arm.append(int((rod<-.3).sum()))
        if curled:
            summary['wraps']=[dict(arm=int(k),nearest=min(r[0] for r in values),
                               farthest=max(r[0] for r in values),deep=max(r[1] for r in values))
                              for k,values in contacts.items() if values]
        if touch:
            summary.update(palm_contact=max(touch),free_gap=min(away),grasp_frames=len(touch))
        summary.update(bell=min(head),handle=min(shaft),minFloor=min(floor),badGrip=max(arm))
    # The worst point alone can hide the other sleeve. Only a pair of
    # forearms, with no third body part involved, gets the opposed retry.
    if {a.names[j] for j in collisions}=={'elbowL','elbowR'}:meta['both_cuffs']=True
    if 'one_hand' in meta:
        # A millimetre of separation can disappear after the client rounds
        # skin weights. Try another hold now, while the take is recoverable.
        # The exporter repeats this on the final fingers and sleeve links.
        import hammer_seat,hammer_review
        if hammer_review.quality(meta):
            try:
                hammer_seat.finished(a,packet,{},windup=True,solo=meta['one_hand'])
            except hammer_seat.ClearanceError as error:
                meta['quantized_failure']=error.check
    return meta


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('roles',nargs='+')
    p.add_argument('--samples',type=int,default=15360)
    args=p.parse_args()
    for role in args.roles:
        info=measure(role,count=args.samples)
        rows=info['strikes']
        def hot(field):
            v,name,at=min(row[field]for row in rows)
            return '%.1f %s %d'%(v,name,at)
        print(role[:9],info['rig'],'bell',hot('bell'),'shaft',hot('handle'),
            'count',max(row['badGrip']for row in rows),'floor',round(min(row['minFloor'] for row in rows),1),flush=True)
