"""Fixed-camera diagnostic playback on Sabin. Compare film, fit and edited bone tracks."""
import argparse,json
from pathlib import Path
import cv2
import numpy as np
import pose,study,studio,camera,arsenal

def get(a,clip,i):
    f=pose.Pose(a)
    f.p=clip['positions'][i].copy()
    f.r=clip['rotations'][i].copy()
    if 'prop' in clip and int(clip['gun'])>=0:
        f.mount(int(clip['gun']),clip['prop'][i],clip['q'][i],float(clip['scale'][i]))
    return f

def review(role,name,stage='clips',size=365,angles=[90],indices=None,marked=False,zoom=1.,columns=4):
    cfg=json.loads((Path('assets')/role/'creature.json').read_text())
    a=pose.Actor(cfg['bind'])
    path=Path('runs')/role/stage
    archive=path/(name+'.npz') if stage not in ('pilot','clips') else path/name/'fit.npz'
    data=dict(np.load(archive))
    count=len(data['positions'])
    indices=indices or np.linspace(0,count,columns*2,endpoint=False).astype(int)
    rows=[]
    for angle in angles:
        cells=[]
        for i in indices:
            p=get(a,data,i%count)
            image=study.capture(a,p,angle,size=size,marked=marked,zoom=zoom)
            cv2.putText(image,str(i%count),(11,22),cv2.FONT_HERSHEY_SIMPLEX,.55,(191,202,222),1,cv2.LINE_AA)
            cells.append(image)
        while len(cells)%columns:cells.append(cells[0])
        rows+=[np.hstack(cells[i:i+columns]) for i in range(0,len(cells),columns)]
    dest=Path('Angles')
    dest.mkdir(exist_ok=True)
    out=dest/f'{role}_{name}_{stage}.jpg'
    cv2.imwrite(str(out),np.vstack(rows)[:,:,::-1],[cv2.IMWRITE_JPEG_QUALITY,97])
    print(out,flush=True)

if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('role')
    ap.add_argument('name')
    ap.add_argument('--stage',default='clips')
    ap.add_argument('--size',type=int,default=365)
    ap.add_argument('--angles',type=float,nargs='+',default=[90])
    ap.add_argument('--indices',type=int,nargs='+')
    ap.add_argument('--marked',action='store_true')
    ap.add_argument('--zoom',type=float,default=1.)
    ap.add_argument('--columns',type=int,default=4)
    args=ap.parse_args()
    review(**vars(args))
