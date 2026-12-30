"""Render the same public corgi rig with the old and new rehearsal stride."""
import argparse
import contextlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from unittest.mock import patch

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'Skills/prompt-to-rig/scripts'))
import engine
import workshop


N=96
W,H=696,526
SS=2
CENTER=np.array([0.,0.,56.])
PIXEL=.27
ANGLE=-79.
EL=5.


def fixed(p,base,hinge,ankle,contact,side,fore,walk,rise):
    # The original bend plane. For the straight uncrouched run below,
    # this is the only changed operation on a leg target.
    p.ik(base,hinge,ankle,contact,[-1 if fore else 1,side*.155,0])


def rehearsal(a):
    import pose
    poses=[pose.sample(a,i/N,speed=2.) for i in range(N)]
    j=a.index['kneeL']
    path=np.array([p.p[j] for p in poses])
    steps=np.linalg.norm(path-np.roll(path,1,axis=0),axis=-1)
    return poses,dict(max_knee_step_cm=round(float(steps.max()),3),step_at=int(steps.argmax()))


def mat(color):
    w,h=W*SS,H*SS
    y,x=np.mgrid[0:h,0:w].astype('f')
    d=np.minimum(1.,np.hypot((x/w-.5)*1.49,(y/h-.59)*1.28))
    rgb=np.array([15,24,49])+((1.-d)**1.4)[:,:,None]*np.array([26,52,68])
    out=Image.fromarray(rgb.astype('u1'))
    pen=ImageDraw.Draw(out,'RGBA')
    for r in (1,.91,.82):
        a,b=.43*r,.08*r
        pen.ellipse(((.5-a)*w,(.876-b)*h,(.5+a)*w,(.876+b)*h),
                    outline=color+(54 if r==1 else 17,),width=SS)
    pen.line((SS,0,SS,h),fill=(174,204,241,38),width=SS)
    return np.asarray(out)


def view(a,p,bg,color):
    import studio
    w,h=W*SS,H*SS
    cam=studio.camera(ANGLE,EL)
    scale=PIXEL/SS
    mesh=a.deform(p)
    mesh['n']=studio.normalize(mesh['n'])
    base=.52*h
    rgb,_=studio.project(mesh,w,h,cam,scale,base,CENTER)
    def proj(x):
        return (x-CENTER)@cam[:,:2]/scale+[w*.5,base]
    x,y=proj(mesh['v']).T
    if min(x.min(),y.min(),w-x.max(),h-y.max())<SS*5:
        raise ValueError('The rehearsal broke the camera margin')
    ground=Image.new('L',(w,h))
    pen=ImageDraw.Draw(ground)
    for k in ('backR','backL','frontR','frontL'):
        pos=p.at(k).copy()
        opacity=round(155*np.clip(1.-(pos[2]-5.)/24,.15,1.))
        pos[2]=0
        x,y=proj(pos)
        pen.ellipse((x-36*SS,y-6*SS,x+36*SS,y+6*SS),fill=opacity)
    dim=1.-np.array(ground.filter(ImageFilter.GaussianBlur(7*SS)),dtype='f')[:,:,None]/255.
    out=Image.fromarray(np.where(rgb[:,:,3:]>0,rgb[:,:,:3],bg*dim).astype('u1'))
    pen=ImageDraw.Draw(out,'RGBA')
    line=[tuple(proj(p.at(k))) for k in ('hipL','kneeL','hockL','backL')]
    pen.line(line,fill=(10,17,33,202),width=8*SS,joint='curve')
    pen.line(line,fill=color+(255,),width=4*SS,joint='curve')
    for i,(x,y) in enumerate(line):
        r=SS*(9 if i==1 else 6)
        pen.ellipse((x-r,y-r,x+r,y+r),fill=color,outline=(11,18,42),width=2*SS)
        if i==1:
            pen.ellipse((x-r/3,y-r/3,x+r/3,y+r/3),fill=(13,22,46))
    return out.resize((W,H),Image.Resampling.LANCZOS)


def main(out,preview):
    import pose
    out.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory() as folder,contextlib.chdir(folder):
        workshop.canonical(ROOT/'Art/Local/dash.glb',Path('rest.glb'))
        a,_=workshop.bind(Path('rest.glb'),workshop.route('A little corgi dog on four legs'),
                           Path(folder),dict(attempts=[]))
        with patch.object(pose,'paw_swing',fixed):
            raw,first=rehearsal(a)
        repaired,last=rehearsal(a)
        print(first,last)
        compare=dict(steps=N,target='kneeL',units='cm',fixed=first,carried=last)
        if compare['carried']['max_knee_step_cm'] >= .65*compare['fixed']['max_knee_step_cm']:
            raise ValueError('Knee spike returned')
        (out/'gait.json').write_text(json.dumps(compare,indent=2)+'\n')
        old=(255,157,102)
        new=(99,232,255)
        mats=mat(old),mat(new)
        def pair(i):
            sheet=Image.new('RGB',(2*W,H))
            for j,(poses,c) in enumerate([(raw,old),(repaired,new)]):
                sheet.paste(view(a,poses[i],mats[j],c),(W*j,0))
            return sheet
        poster=pair(first['step_at']+1)
        poster.save(out/'stride.jpg',quality=95,subsampling=0)
        if preview:return
        args=['ffmpeg','-v','error','-nostdin','-f','rawvideo','-s',f'{W*2}x{H}',
              '-pix_fmt','rgb24','-r','24','-i','-','-c:v','libx264','-threads','3','-g','12',
              '-pix_fmt','yuv420p','-crf','17','-movflags','+faststart','-n',str(out/'stride.mp4')]
        with subprocess.Popen(args,stdin=subprocess.PIPE) as sink:
            for i in range(N):
                sink.stdin.write(pair(i).tobytes())
        if sink.returncode:
            raise ValueError('Video export failed')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out',type=Path,required=True)
    parser.add_argument('--preview',action='store_true')
    args=parser.parse_args()
    with engine.private_imports():
        main(args.out.resolve(),args.preview)
