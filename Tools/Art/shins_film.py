"""Rehearse one sprint with and without the short-shin bind on the same mesh."""
import argparse
from contextlib import redirect_stdout
from functools import lru_cache
import io
import math
from pathlib import Path
import subprocess
import tempfile
from unittest.mock import patch

import cv2
import numpy as np
from PIL import Image,ImageDraw
from crouch_film import S,COLORS,face,light
import studio
import short_leg_replay as replay


def sprint(source,path,after):
    fn=replay.shortwing.shins if after else lambda names,v,w:w
    with patch.object(replay.shortwing,'shins',fn):
        replay.case_replay.rebind(source,path)
    actor=replay.pose.Actor(path)
    passes=replay.rehearsal(actor,False)
    next(passes)
    return next(c for c in next(passes) if c.name=='sprint')


def footage(root,tmp):
    with redirect_stdout(io.StringIO()):
        source=next(a for a in replay.fixtures(root) if len(a.surface()['v'])==55998)
        pair=[sprint(source,tmp,after) for after in (False,True)]
    data=np.array([replay.displacement(c) for c in pair])
    peak=data.max(axis=1)
    print('Peak drift (cm)',peak,'at frame',data.argmax(axis=1))
    if data.shape!=(2,56) or not np.allclose(peak,[42.9618,.7041],atol=.0002):
        raise ValueError('Unexpected mesh, stride or weight repair')
    return pair,data


W,H,RATE=736,834,16
LEAD=14  # Show a quarter cycle before the maximum drift, frame 15 on the page.
FLOOR,EDGE,DETAIL=418,446,704
SCALE,ZOOM=1.88,4.95


@lru_cache(2)
def stage(side):
    u=np.arange(W*S,dtype='f')/(W*S)-.5
    v=np.arange(H*S,dtype='f')[:,None]/S
    l=np.where(v<EDGE,(v-275.)/450.,(v-556.)/344.)
    fade=np.exp(-4.8*u**2-3.5*l**2)
    tint=np.array([(73.,38.,51.),(15.,50.,78.)][side],dtype='f')
    rgb=Image.fromarray((np.array([12.,18.,41.])+fade[:,:,None]*tint).astype('uint8'))
    draw=ImageDraw.Draw(rgb,'RGBA')
    for floor,scale,start in ((FLOOR,SCALE,56),(DETAIL,ZOOM,EDGE+5)):
        for i in range(-19,20):
            x=round((W*.5+i*scale*10)*S)
            for y in np.arange(floor,floor-18*scale*10,-scale*10):
                if y<start:break
                cy=round(y*S)
                draw.ellipse((x-2,cy-2,x+2,cy+2),(255,255,255,34))
        for i in range(-48,W,20):
            draw.line((i*S,(floor+26)*S,(i+25)*S,(floor+1)*S),(*COLORS[side],22),2)
        draw.line((0,floor*S,W*S,floor*S),(*COLORS[side],170),width=3)
    draw.line((0,EDGE*S,W*S,EDGE*S),(6,12,25,235),width=S*4)
    draw.line(((W-1 if side==0 else 0)*S,0,(W-1 if side==0 else 0)*S,H*S),(6,12,25,235),width=S*5)
    draw.text((W*S//2,36*S),('ORIGINAL WEIGHTS','REPAIRED WEIGHTS')[side],
              font=face('BarlowCondensed-ExtraBold',45),fill=COLORS[side],anchor='mm')
    return np.asarray(rgb)


def shot(rgb,mesh,angle,scale,top,floor):
    cam=studio.camera(angle)
    view=mesh['v']@cam
    x=view[:,0]*scale+W/2
    y=view[:,1]*scale+floor
    if top==60 and (x.min()<0 or x.max()>W or y.min()<top):
        raise ValueError('Body out of frame')
    ground=(floor-top)*S
    frame,_=studio.project(mesh,W*S,ground+18*S,cam,1./(scale*S),ground,lighting=light)
    area=rgb[top*S:(floor+18)*S]
    shadow=np.zeros((36*S,W*S),np.uint8)
    for px in x[y>floor-5*scale][::4]:
        cv2.ellipse(shadow,(round(px*S),18*S),(S*14,3*S),0,0,360,140,-1)
    shadow=cv2.GaussianBlur(shadow,(0,0),sigmaX=11*S,sigmaY=3*S)
    under=area[-36*S:]
    under[:]=np.rint(under*(1.-shadow[:,:,None]/255.)).astype('uint8')
    mask=frame[:,:,3]>0
    area[mask]=frame[mask,:3]


def render(side,c,i,drift):
    mesh=c.actor.deform(c.poses[i])
    rgb=stage(side).copy()
    phase=i/len(c.poses)
    shot(rgb,mesh,47.+23*math.cos(math.tau*phase),SCALE,60,FLOOR)
    shot(rgb,mesh,74.+10*math.sin(math.tau*phase),ZOOM,EDGE+2,DETAIL)
    im=Image.fromarray(rgb)
    d=ImageDraw.Draw(im,'RGBA')
    d.text((W*S//2,773*S),f'{drift:.1f} cm drift',font=face('Reef-Bold',39),
           fill=(255,250,239),anchor='mm')
    return cv2.resize(np.asarray(im),(W,H),interpolation=cv2.INTER_AREA)


def run(root,out,poster):
    with tempfile.TemporaryDirectory() as tmp:
        pair,data=footage(root,Path(tmp))
        def frame(i):
            return np.hstack([render(j,c,i,data[j,i]) for j,c in enumerate(pair)])
        mark=int(data[0].argmax())
        still=frame(mark)
        if not cv2.imwrite(str(out.with_suffix('.jpg')),still[:,:,::-1],[cv2.IMWRITE_JPEG_QUALITY,96]):
            raise ValueError('Failed writing poster')
        if poster:return
        with subprocess.Popen(['ffmpeg','-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgb24',
                '-s',f'{2*W}x{H}','-r',str(RATE),'-i','-','-an','-c:v','libx264',
                '-threads','5','-preset','slow','-g','8','-crf','16','-pix_fmt','yuv420p',
                '-movflags','+faststart',str(out.with_suffix('.mp4'))],stdin=subprocess.PIPE) as p:
            for index in range(data.shape[1]):
                i=(index+mark-LEAD)%data.shape[1]
                p.stdin.write((still if i==mark else frame(i)).tobytes())
        if p.returncode:raise ValueError('Video encoding failed')


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('root',type=Path)
    ap.add_argument('--out',type=Path,required=True)
    ap.add_argument('--poster',action='store_true')
    args=ap.parse_args()
    run(args.root,args.out,args.poster)
