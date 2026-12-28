import cv2
import pose,palmfit,grip,studio,arsenal,export
from pathlib import Path
import numpy as np
import sys,json
def panel(a,q,angle,el=7,w=374):
    m=a.deform(q)
    center=q.weapon+q.weaponR@([5,0,1] if q.weaponId==0 else [13,0,2])*q.weaponS
    args=w,round(.716*w),q.weaponR@studio.camera(angle,el),(.2 if q.weaponId==0 else .263)*q.weaponS*283/w,round(.716*w)*.5,center
    img,z=studio.project(m,*args)
    for part in arsenal.equip(q):studio.project(part,*args,buffer=(img,z))
    img[img[:,:,3]==0,:3]=[53,76,114]
    return img[:,:,:3][:,:,::-1]
def test(key,out,names,mode=1):
    a=pose.Actor(json.load(open('assets/'+key+'/creature.json'))['bind'])
    a.shape_grip=mode==1
    a.trial=mode
    rows=[]
    for name in names:
        c=export.load_clip(a,Path('runs')/key/'cut',name)
        q=c.poses[len(c.poses)//2]
        g=c.gun
        if mode:
            if a.kind=='radial':grip.octopus(q,g,q.weapon,q.weaponR,q.weaponS,lock=True)
            elif a.kind=='biped':grip.human(q,g,q.weapon,q.weaponR,q.weaponS,aiming=True,lock=True)
        def part(k):
            d=palmfit.read_grip(a,k,q,palmfit.shell(g))
            return '%.1f/%.1f/%.1f/%.1f'%(d['deep_cm2'],d['worst_cm'],d['volume_cm3'],d['touch_cm2'])
        print(key,name,part(0),part(1),flush=True)
        rows.append(np.hstack([panel(a,q,angle,el) for angle,el in [(72,7),(130,-10),(259,6),(338,-13)]]))
    cv2.imwrite('Tests/'+out+'-'+key+'.jpg',np.vstack(rows),[cv2.IMWRITE_JPEG_QUALITY,95])
if __name__=='__main__':
    for key in sys.argv[3:]:
        test(key,sys.argv[1],['aim_'+k for k in ('pistol','smg','rifle','shotgun','sniper')],int(sys.argv[2]))
