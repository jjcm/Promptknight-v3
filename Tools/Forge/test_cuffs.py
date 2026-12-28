"""Compare clean bind placements and final skinned contacts for each setup."""
from pathlib import Path
import json,sys,argparse
import numpy as np
from scipy.spatial.transform import Rotation
import pose,gauntlet,palmfit,export,inspect_motion

def test(a,actor,prev):
    out=[]
    for g,gun in enumerate(pose.WEAPONS):
        clip=export.load_clip(a,Path('runs')/actor/prev,'aim_'+gun)
        shot=clip.poses[len(clip.poses)//2]
        scale=shot.weaponS
        field=palmfit.shell(g)
        for k in [0,1]:
            w,j=palmfit.group(a,k)
            vertices,area=palmfit.samples(a,k)
            p=a.surface()['v'][vertices]-a.p[j]
            axis=pose.unit(a.rel[j])
            L=np.linalg.norm(a.rel[j])
            relevant=p@axis>-.90*L
            pos,r=gauntlet.seat(a,g,k,scale)
            d=field((pos+p@r.T)/scale)*scale
            edit=inspect_motion.vertices(a,shot.p[None],shot.r[None],vertices)[0]
            ref=field((edit-shot.weapon)@shot.weaponR/scale)*scale
            report=lambda gap:[round(float(v),3) for v in [gap.min(),gap[relevant].min(),area[gap<-1].sum(),area[(gap>-.68)&(gap<.37)].sum()]]
            record=dict(g=g,k=k,scale=float(scale),goal=pos.tolist(),turn=r.tolist(),new=report(d),old=report(ref))
            out.append(record)
            print(g,k,record['new'],record['old'],flush=True)
    return out
if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('actor')
    p.add_argument('prior')
    p.add_argument('out',type=Path)
    args=p.parse_args()
    role=args.actor
    a=pose.Actor(json.loads((Path('assets')/role/'creature.json').read_text())['bind'])
    args.out.write_text(json.dumps(test(a,role,args.prior),indent=2))
