"""Plan and verify Unreal exterior shots for all buildings in the room census."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import math
import re

import numpy as np
from PIL import Image
from rooms import SAVE, ROOT, EVIDENCE, load, check, point

def framing(data):
    """Fit the actual building to the camera, leaving breathing room above the roof."""
    from scipy.spatial.transform import Rotation
    from scipy.spatial import cKDTree
    from rooms import CORNERS
    blocks=[r for r in data if r['kind']=='block' and int(r['panel'])>=0]
    centers=np.asarray([point(r)for r in blocks])
    half=np.asarray([point(r,'ax ay az')for r in blocks])
    q=Rotation.from_quat([point(r,'bx by bz w')for r in blocks]).as_matrix()
    corner=centers[:,None]+(CORNERS[None]*half[:,None])@q.transpose(0,2,1)
    index=cKDTree(centers[:,:2])

    def arrange(name,lot,doors,turn):
        num=int(name[1:])
        if name[0]=='S':
            # Stand just in front of the central banner. Look back across
            # the counter from eye height, below the lanterns and awning.
            door=doors[num]
            x,y,z=point(door)
            heading=math.atan2(float(door['by']),float(door['bx']))
            yaw=heading+turn*(1 if num%2 else -1)*.121
            distance=754. if turn>0 else 492.
            eye=166. if turn>0 else 167.
            pitch=3.6 if turn>0 else 5.1
            lens=89. if turn>0 else 104.
        else:
            x,y,z=point(lot)
            near=index.query_ball_point([x,y],.86*float(lot['ax']))
            p=(corner[near]-[x,y,z]).reshape(-1,3)
            p=p[(p[:,2]>=-65.)&(p[:,2]<=3800.)]
            check(len(p)>0,'No solid geometry '+name)
            high=p[:,2].max()
            kind=int(lot['panel'])
            tall=kind>=30 or kind in (8,9)
            camp=20<=kind<30
            phase=math.sin(1.82*num+2.93)
            direction=1 if num%3==1 else -1
            yaw=float(lot['bx'])+direction*(.31+phase*.128)*turn
            eye=max(251.,high*(.56+.14*phase if turn>0 else .93))
            lens=55. if tall else 65. if camp else 59.
            if kind==15:
                # The beacon sits between five stalls. See the full ring.
                eye=1252.
                lens=67.
            if camp:eye=max(333.,eye)
            side=p[:,0]*math.sin(yaw)-p[:,1]*math.cos(yaw)
            fore=p[:,0]*math.cos(yaw)+p[:,1]*math.sin(yaw)
            dz=p[:,2]-eye
            # A few ornaments have no blocking volume. Reserve space above
            # the highest solid for ridge caps, sails and wind vanes.
            margin=72. if tall else 34. if camp else 51.
            tan=math.tan(math.radians(lens/2))
            fov=math.atan(tan*9/16)*2
            low=max(fore.max()+20.,1060. if camp else 1300.)
            high=8950.
            def fits(d):
                fwd=d-fore
                top=np.arctan2(dz+margin,fwd).max()
                bottom=np.arctan2(dz-margin*.5,fwd).min()
                center=(top+bottom)*.5
                width=np.abs(side)/(np.cos(center)*fwd+np.sin(center)*dz)
                ok=top-bottom<=fov*(.81 if tall else .83) and width.max()<=tan*.88
                return ok,math.degrees(center)
            for _ in range(14):
                mid=(low+high)*.5
                if fits(mid)[0]:high=mid
                else:low=mid
            distance=high
            pitch=fits(distance)[1]
        px=x+distance*math.cos(yaw)
        py=y+distance*math.sin(yaw)
        return f'{name},{px:.2f},{py:.2f},{z+eye:.2f},{pitch:.3f},{180+math.degrees(yaw):.4f},{lens:g},water'
    return arrange


def plan(tag,turn,portrait=False):
    data=list(load(SAVE/(tag+'-solids.csv')))
    lots={int(x['index']):x for x in data if x['kind']=='lot'}
    doors={int(x['index']):x for x in data if x['kind']=='door'}
    buildings=[r['name'] for r in load(SAVE/'ChestAudit.csv') if r['scope']=='building']
    check(len(set(buildings))==len(buildings),'duplicate building')
    # Verify the wayside camera list against the rooms in the matching
    # island survey. Lots and shop door numbers use different namespaces.
    foot={int(x['room']):point(x) for x in load(SAVE/'ChestRooms.csv') if int(x['lot'])<0}
    optional=[k for k in buildings if k.startswith('W')]
    special={}
    if optional:
        cameras=re.findall(r'with a socket\. Camera (-?\d+), (-?\d+), (-?\d+) yaw (-?\d+) pitch (-?\d+)\.',
                           (SAVE/(tag+'.log')).read_text())
        check(len(cameras)==len(foot)==len(optional),'Missing roadside camera')
        for i,c in zip(sorted(foot),cameras):
            x,y,z,yaw,pitch=map(int,c)
            check(np.linalg.norm(foot[i][:2]-[x,y])<2000.,'Wrong camera')
            key=f'W{i:04d}'
            if turn<0:
                a=math.radians(yaw)
                x+=round(240.*math.sin(a))
                y-=round(240.*math.cos(a))
                yaw+=12
                z+=220
                pitch-=9
            special[key]=f'{key},{x},{y},{z},{pitch},{yaw},77,water'
    if any(int(v['panel'])>=40 for v in lots.values()):
        images={r['image']:','.join(r[x] for x in 'x y z pitch yaw fov scene'.split())
                for r in load(EVIDENCE/'LookoutCameras.csv')}
        for i,lot in lots.items():
            if int(lot['panel'])<40:continue
            key=f'L{i:04d}'
            angle='back' if turn<0 else 'front'
            special[key]=key+','+images['a'+lot['panel']+'_'+str(int(float(lot['ay'])))+angle]
    if portrait:
        place=framing(data)
        return [special[key] if key in special else place(key,lots.get(int(key[1:])),doors,turn)for key in buildings]
    lines=[]
    for key in buildings:
        if key in special:
            lines.append(special[key])
            continue
        i=int(key[1:])
        if key.startswith('S'):
            door=doors[i]
            x,y,z=point(door)
            yaw=math.atan2(float(door['by']),float(door['bx']))
            distance=925.
            height=540.
            eye=533.
            yaw+=.31*turn
        else:
            lot=lots[i]
            kind=int(lot['panel'])
            x,y,z=point(lot)
            yaw=float(lot['bx'])
            if kind>=30:
                distance=3800.
                height=(1410,1590,1520,1900,1820,2200,1720,1530)[kind-30]
                eye=height*.86
            elif kind>=20:distance,height,eye=1310.,632.,639.
            elif kind==15:distance,height,eye=1760.,1020.,810.
            elif kind>=8:distance,height,eye=3340.,1420.,1535.
            else:distance,height,eye=1780.,835.,798.
            yaw+=.38*turn
        reach=distance*(1. if turn>0 else .9)
        if turn<0:eye*=.59
        px,py=x+math.cos(yaw)*reach,y+math.sin(yaw)*reach
        pitch=math.degrees(math.atan2(height*.4-eye,reach))
        lines.append(f'{key},{px:.2f},{py:.2f},{z+eye:.2f},{pitch:.3f},{180+math.degrees(yaw):.4f},64,water')
    return lines


def run(args):
    lines=plan(args.land,-1 if args.reverse else 1,args.portrait)
    path=SAVE/'Views'/(args.views+'.csv')
    if not args.shots:
        if args.include:
            keys=set(args.include.read_text().split())
            lines=[r for r in lines if r.split(',')[0]in keys]
            check(len(lines)==len(keys),'Missing shot')
        path.write_text('\n'.join(lines)+'\n')
        print(path,len(lines))
        return
    check(lines==path.read_text().splitlines(),'Mismatched cameras')
    dest=SAVE/'QA'/args.shots/'Rooms' if args.preview else ROOT/'Proof/Island/Rooms'
    dest.mkdir(exist_ok=True,parents=True)
    chosen={}
    if args.alternates:
        for row in load(args.alternates):chosen[row['building']]=row['album']
    check(set(chosen)<={r.split(',')[0]for r in lines},'Unknown alternate')
    poses={}
    for album in sorted({args.shots,*chosen.values()}):
        check(re.fullmatch('[a-z0-9_]+',album),'Invalid album')
        views=(SAVE/'Views'/(album+'.csv')).read_text().splitlines()
        poses[album]={r.split(',')[0]:r for r in views}
        check(len(poses[album])==len(views),'Repeated camera')
    check(lines==list(poses[args.shots].values()),'Retake the primary album')
    def picture(line):
        key=line.split(',')[0]
        folder=chosen.get(key,args.shots)
        check(key in poses[folder],'No camera for '+key)
        with Image.open(SAVE/'Shots'/folder/(key+'.png')) as raw:
            pic=raw.convert('RGB')
            check(pic.width*9==pic.height*16 and pic.width>=784,key)
            pic.thumbnail((1152,648),Image.Resampling.LANCZOS)
            thumb=np.asarray(pic.resize((96,54)),float)
            check(thumb.std()>9. and np.mean(thumb)>13.,'Blank view '+key)
            pic.save(dest/(key+'.jpg'),quality=89,optimize=True)
        return key,folder,*[round(u,1)for u in (thumb.mean(),thumb.std())]
    with ThreadPoolExecutor(max_workers=3)as pool:
        facts=list(pool.map(picture,lines))
    (SAVE/'QA'/('census-'+args.shots+'.csv')).write_text('building,album,luma,contrast\n'+
        ''.join(','.join(map(str,f))+'\n'for f in facts))
    EVIDENCE.mkdir(exist_ok=True,parents=True)
    ((dest.parent if args.preview else EVIDENCE)/'HouseCameras.csv').write_text('building,x,y,z,pitch,yaw,lens,height\n'+
        '\n'.join(poses[album][key]for key,album,*_ in facts)+'\n')
    print(len(facts),'views in',dest)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('land')
    p.add_argument('views')
    p.add_argument('--portrait',action='store_true')
    p.add_argument('--include',type=Path)
    p.add_argument('--reverse',action='store_true')
    p.add_argument('--shots')
    p.add_argument('--preview',action='store_true')
    p.add_argument('--alternates',type=Path)
    run(p.parse_args())
