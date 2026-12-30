"""Show the same injected knee occlusion twice, before and after planting."""
import argparse
from functools import lru_cache
from pathlib import Path
import subprocess
import sys

import cv2
import numpy as np
from PIL import Image,ImageDraw,ImageFont

ROOT=Path(__file__).resolve().parents[2]
sys.path[:0]=[str(ROOT/'Tools'/'SkinQA'),str(ROOT/'Tools'/'Forge')]
import crawler_replay as replay
from crouch_film import light
import pose,studio,skitter,crawler_support

W,H,S=736,660,2
DPM=2.33
GROUND=371
RATE=10
COLOURS=((255,162,131),(101,236,255))
INK=(10,18,40)
PAPER=(255,252,240)


@lru_cache(None)
def font(size,body=False):
    name='Reef-Bold' if body else 'BarlowCondensed-ExtraBold'
    return ImageFont.truetype(str(ROOT/'Content'/'Type'/(name+'.ttf')),size*S)


def collect(path):
    actor=pose.Actor(path)
    if actor.aux.get('pairs')!=2 or 'claws' not in actor.aux:
        raise ValueError('Need the four walking feet and two raised arms of the mantis')
    clip,forward=replay.trajectory(actor,'heal','dip')
    raw=skitter.filtered(clip)
    initial=clip.matrices()
    skitter.solve(clip,forward,False,raw)
    old=crawler_support.verify(clip)
    crawler_support.refine(clip,initial,lambda reserve:
        skitter.solve(clip,forward,False,raw,guide=crawler_support.guide,reserve=reserve))
    new=crawler_support.verify(clip)
    for state in (old,new):
        r=state['r'][:,actor.index['knee0R']]
        cosine=((r[1:]*r[:-1]).sum(axis=(1,2))-1.)*.5
        state['turns']=np.degrees(np.arccos(np.clip(cosine,-1.,1.)))
    mark=int(old['turns'].argmax())
    if (mark!=49 or len(clip.poses)!=57 or
            not np.allclose([old['turns'].max(),new['turns'].max()],[178.56,3.81],atol=.01)):
        raise ValueError('Unexpected fixture or timing')
    return actor,(old,new),mark


@lru_cache(2)
def stage(side):
    x=((np.arange(W*S,dtype='f')/S-W*.5)/W)[None,:]
    y=(np.arange(H*S,dtype='f')/S)[:,None]
    haze=np.exp(-4.8*x*x-2.8*((y-.49*H)/H)**2)
    hue=(64,33,54) if side==0 else (12,51,76)
    rgb=np.array(INK,dtype='f')+haze[:,:,None]*np.asarray(hue,dtype='f')
    rgb+=np.exp(-np.abs(y-GROUND)/58.)[:,:,None]*np.array(COLOURS[side])*.047
    rgb[GROUND*S:]*=.79
    im=Image.fromarray(rgb.astype('uint8'))
    draw=ImageDraw.Draw(im,'RGBA')
    for i in range(-7,8):
        for j in range(1,7):
            x=round(S*(W/2+i*20*DPM))
            y=round(S*(GROUND-j*20*DPM))
            draw.ellipse((x-2,y-2,x+2,y+2),(251,245,235,32))
    for j in range(6):
        y=round((GROUND+30*j)*S)
        draw.line((0,y,W*S,y),(*COLOURS[side],29 if j else 96),width=2)
    for i in range(-9,10):
        x=round((W/2+i*DPM*20)*S)
        draw.line((x,S*GROUND,x,S*514),(*COLOURS[side],24),width=2)
    draw.text((W*S//2,53*S),('ORIGINAL','REPAIRED')[side],
              font=font(52),fill=COLOURS[side],anchor='mm')
    draw.line((0,S*514,W*S,S*514),(*COLOURS[side],78),width=2)
    return np.asarray(im)


def trail(draw,color,points):
    pts=[tuple(x) for x in np.rint(points).astype(int)]
    for width,tone in [(11,(*INK,211)),(5,color)]:
        draw.line(pts,tone,width*S,joint='curve')
    for i,(x,y) in enumerate(pts):
        radius=S*(12 if i==1 else 8)
        draw.ellipse((x-radius,y-radius,x+radius,y+radius),
                     fill=INK,outline=color,width=S*4)
        if i==1:
            k=radius+S*7
            draw.ellipse((x-k,y-k,x+k,y+k),outline=(*PAPER,204),width=2*S)


def chart(im,side,turns,i):
    draw=ImageDraw.Draw(im,'RGBA')
    color=COLOURS[side]
    left,right=29,W-30
    x=np.linspace(left,right,len(turns))
    y=617.-76.*turns/180.
    j=min(i,len(turns)-1)
    pts=[(round(t*S),round(z*S)) for t,z in zip(x,y)]
    for h in (541,579,617):
        draw.line((S*(344 if h==579 else left),h*S,S*right,h*S),(*color,53),width=S)
    draw.polygon([*pts,(right*S,617*S),(left*S,617*S)],(*color,39))
    draw.line(pts,(*color,165),S*3,joint='curve')
    draw.line(pts[:j+1],color,S*4,joint='curve')
    t,z=pts[j]
    draw.line((t,S*(601 if t<338*S else 528),t,S*633),(*PAPER,180),2*S)
    draw.ellipse((t-7*S,z-7*S,t+7*S,z+7*S),color,outline=INK,width=2*S)
    draw.text((S*29,S*571),'KNEE TURN',font=font(31),anchor='lm',fill=color)
    label=(f'{turns[i]:.1f}°' if i<len(turns) else 'End')
    draw.text((S*196,S*570),label,font=font(40,True),anchor='lm',fill=PAPER)


def draw_frame(actor,state,i,side):
    f=pose.Pose(actor)
    f.p=state['p'][i]
    f.r=state['r'][i]
    mesh=actor.deform(f)
    scale=DPM*S
    cam=studio.camera(22,3)
    rgb=stage(side).copy()
    rgba,_=studio.project(mesh,W*S,H*S,cam,1./scale,GROUND*S,lighting=light)
    xyz=mesh['v']@cam
    if abs(xyz[:,0]).max()*DPM>W/2-4:raise ValueError('Actor clipped')
    if xyz[:,1].min()*DPM+GROUND<88 or xyz[:,1].max()*DPM+GROUND>510:
        raise ValueError('Leg outside stage')
    # The shadow comes from that frame's projection on the floor.
    shadow=np.zeros((H*S,W*S),np.uint8)
    for x,y,_ in xyz[mesh['v'][:,2]<3.5][::3]:
        point=(round(W*S*.5+x*scale),round(GROUND*S+y*scale))
        cv2.ellipse(shadow,point,(S*27,S*5),0,0,360,157,-1)
    shadow=cv2.GaussianBlur(shadow,(0,0),sigmaX=11*S,sigmaY=5*S)
    rgb[:]=np.rint(rgb*(1.-shadow[:,:,None]/255.)).astype('uint8')
    inside=rgba[:,:,3]>0
    rgb[inside]=rgba[inside,:3]
    image=Image.fromarray(rgb)
    draw=ImageDraw.Draw(image,'RGBA')
    chain=[actor.index[b] for b in skitter.leg(0,'R')]
    dots=(f.p[chain]@cam)[:,:2]*scale+[W*S/2,GROUND*S]
    trail(draw,COLOURS[side],dots)
    chart(image,side,state['turns'],i)
    return cv2.resize(np.asarray(image),(W,H),interpolation=cv2.INTER_AREA)


def film(folder,out,preview=False):
    a,pair,mark=collect(folder)
    def render(i):return np.hstack([draw_frame(a,r,i,side) for side,r in enumerate(pair)])
    still=render(mark)
    cv2.imwrite(str(out.with_suffix('.jpg')),still[:,:,::-1],[cv2.IMWRITE_JPEG_QUALITY,95])
    if preview:return
    with subprocess.Popen(['ffmpeg','-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgb24',
            '-s',f'{2*W}x{H}','-r',str(RATE),'-i','-','-an','-c:v','libx264',
            '-threads','5','-preset','slow','-g','6','-crf','16','-pix_fmt','yuv420p',
            '-movflags','+faststart',str(out.with_suffix('.mp4'))],stdin=subprocess.PIPE) as pipe:
        for i in range(len(pair[0]['p'])):pipe.stdin.write(render(i).tobytes())
    if pipe.returncode:raise ValueError('Encoder failed')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('bind',type=Path)
    p.add_argument('--out',type=Path,required=True)
    p.add_argument('--preview',action='store_true')
    args=p.parse_args()
    film(args.bind,args.out,args.preview)
