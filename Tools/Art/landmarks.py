"""Shoot public landmarks in local approach coordinates on the playable island."""
from pathlib import Path
import argparse
import math
from shoreline import atlas, ROOT

HALLS=['Playhouse','Aerie','Orchid','Foundry','Oasis','Hangar','Prism','Nocturne']


def cameras(project):
    lots,_=atlas(project/'Content/Archipelago/Lantern.pni')
    views=[]
    for x,y,z,_,yaw,kind,edition in lots:
        if kind-30 not in range(8):continue
        name=HALLS[kind-30]
        height=[1410,1590,1520,1900,1820,2200,1720,1530][kind-30]
        for suffix,angle,distance,rise,target,fov in [
              ('Gate',0,2220,181,554,83),('Roof',-.53,4110,1465,height*.45,65),
              ('Back',2.55,3870,771,height*.45,69),('Floor',-.02,705,166,224,90),
              ('Sky',.35,2580,3940,height*.16,74),
              ('Front',.24,3430,410,height*.43,78)]:
            heading=yaw+angle
            px=x+distance*math.cos(heading)
            py=y+distance*math.sin(heading)
            pitch=math.degrees(math.atan2(target-rise,distance))
            views.append(f'{name}{suffix},{px:.2f},{py:.2f},{z+rise:.2f},{pitch:.2f},{math.degrees(heading)+180:.2f},{fov},water')
    assert len(views)==6*len(HALLS)
    return views


if __name__=='__main__':
    cli=argparse.ArgumentParser()
    cli.add_argument('--project',type=Path,default=ROOT)
    args=cli.parse_args()
    out=args.project/'Saved/Views/civic.csv'
    out.parent.mkdir(parents=True,exist_ok=True)
    out.write_text('\n'.join(cameras(args.project))+'\n')
