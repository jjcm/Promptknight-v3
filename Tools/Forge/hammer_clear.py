"""Projected clearance of the Tidebreaker mesh against the actual deformed skin."""
from pathlib import Path
import argparse
import json
import numpy as np
import hammer_motion as bake


def measure(role,take='swing',count=24000,save=False,conflicts=None,cuffs=()):
    tracks,meta,_=bake.solve(role,take,save=save,cuffs=cuffs)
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
    curled={}
    if a.kind=='radial':
        for arm in a.aux['gripArms']:
            curled[arm]=np.isin(part,[a.index[f't{arm}_{i}'] for i in range(6,10)])
    for track,summary in zip(tracks,meta['strikes']):
        head,shaft,floor,arm=[],[],[],[]
        contacts={k:[] for k in curled}
        for j,p in enumerate(track):
            transformed=np.zeros_like(verts)
            for i in range(4):
                idx=joints[:,i]
                x=np.einsum('vij,vj->vi',p.r[idx],verts-a.p[idx])+p.p[idx]
                transformed+=weight[:,i,None]*x
            w=(transformed-p.weapon)@p.weaponR/p.weaponS
            # Capsules overestimate contact at the cap bevels by <=.8 cm.
            barrel=(np.maximum(np.abs(w[:,0])-21.,np.hypot(w[:,1],w[:,2]-65.)-12.4))*p.weaponS
            rod=np.maximum(np.hypot(w[:,0],w[:,1])-2.62,np.maximum(-13-w[:,2],w[:,2]-55))*p.weaponS
            for limb,m in curled.items():
                if m.any():
                    d=rod[m]
                    contacts[limb].append((float(d.min()),float((d< -1.).mean())))
            rod[hand]=np.inf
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
        summary.update(bell=min(head),handle=min(shaft),minFloor=min(floor),badGrip=max(arm))
    root=Path('runs')/role/'clips'/take
    (root/'clearance.json').write_text(json.dumps(meta,indent=2)+'\n')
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
