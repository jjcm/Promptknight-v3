"""Film the synthetic chicken crouch through the same level camera on both sides."""
import argparse
from functools import lru_cache
import math
from pathlib import Path
import subprocess
import sys

import cv2
import numpy as np
from PIL import Image,ImageDraw,ImageFont

ROOT=Path(__file__).resolve().parents[2]
sys.path[:0]=[str(ROOT/'Tools'/'SkinQA'),str(ROOT/'Tools'/'Forge')]
import crouch_replay as replay
import studio

WIDTH,HEIGHT,S=736,812,2
FLOOR=624
PIXELS=2.84
RATE=16
COLORS=((255,158,130),(107,237,255))


@lru_cache(None)
def face(name,pixels):
    return ImageFont.truetype(str(ROOT/'Content'/'Type'/(name+'.ttf')),pixels*S)


@lru_cache(2)
def stage(side):
    x=((np.arange(WIDTH*S,dtype='f')/S-WIDTH/2)/WIDTH)[None,:]
    y=(np.arange(HEIGHT*S,dtype='f')/S)[:,None]
    strength=np.exp(-5.4*x*x-2.9*((y-.46*HEIGHT)/HEIGHT)**2)
    bg=np.array((12,18,41),dtype='f')+strength[:,:,None]*np.array(
           (65,34,52) if side==0 else (17,52,78),dtype='f')
    bg+=np.exp(-abs(y-FLOOR)/48.)[:,:,None]*np.array(COLORS[side],dtype='f')*.058
    bg[FLOOR*S:]*=.60
    rgb=Image.fromarray(bg.astype('uint8'))
    draw=ImageDraw.Draw(rgb,'RGBA')
    for j in range(-5,18,1):
        cy=round((FLOOR-j*10*PIXELS)*S)
        for i in range(-11,12):
            cx=round((WIDTH//2+i*10*PIXELS)*S)
            draw.ellipse((cx-2,cy-2,cx+2,cy+2),(255,255,255,34))
        if j%5==0 or j<0:
            size=27 if j%5==0 else 15
            draw.line((S*18,cy,S*(18+size),cy),(255,255,255,105),2)
            draw.line((S*(WIDTH-18-size),cy,S*(WIDTH-18),cy),(255,255,255,105),2)
    for i in range(-110,WIDTH,19):
        draw.line((i*S,(FLOOR+91)*S,(i+89)*S,(FLOOR+2)*S),(*COLORS[side],18),2)
    draw.text((S*WIDTH//2,58*S),('FIXED DEPTH','MEASURED DEPTH')[side],
              font=face('BarlowCondensed-ExtraBold',51),fill=COLORS[side],anchor='mm')
    return np.asarray(rgb)


def light(normals):
    n=studio.normalize(normals)
    key=np.maximum(0,n@np.array([-.52,-.7,.53]))
    rim=(1.-np.abs(n[:,2]).clip(0.,1.))**3
    fill=np.maximum(0,n@np.array([.82,-.1,-.48]))
    color=np.tile(np.array([170.,223.,255.,0.]),(len(n),1))
    color[:,3]=rim*.17
    return .76+.33*key+.28*fill+.08*rim,color


def render(side,mesh,angle):
    rgb=stage(side).copy()
    cam=studio.camera(angle,0)
    v=mesh['v']@cam
    v[:,1]*=-1  # The rasterizer uses screen Y, the ruler uses height.
    ground=FLOOR*S
    scale=S*PIXELS
    assert -WIDTH*.49<(v[:,0]*PIXELS).min() and (v[:,0]*PIXELS).max()<WIDTH*.49
    assert 90<FLOOR-PIXELS*v[:,1].max() and FLOOR-PIXELS*v[:,1].min()<FLOOR+90
    frame,_=studio.project(mesh,WIDTH*S,HEIGHT*S,cam,1./scale,ground,lighting=light)
    # Floor effects are measured from the posed geometry in front of this camera.
    foot=v[(v[:,1]<5.)]
    sh=np.zeros((64*S,WIDTH*S),np.uint8)
    for x,y,_ in foot[::3]:
        cv2.ellipse(sh,(round((WIDTH/2+x*PIXELS)*S),32*S),(S*21,5*S),0,0,360,127,-1)
    sh=cv2.GaussianBlur(sh,(0,0),sigmaX=16*S,sigmaY=6*S)
    region=rgb[ground-32*S:ground+32*S]
    region[:]=np.rint(region*(1.-sh[:,:,None]/255.)).astype('uint8')
    mask=frame[:,:,3]>0
    rgb[mask]=frame[mask,:3]
    sub=rgb[ground:]
    under=mask[ground:]
    sub[under]=np.rint(sub[under]*.57+np.array(COLORS[side])*.43).clip(0,255).astype('uint8')
    rgb[ground-S:ground+S]=np.array(COLORS[side])
    below=-float(v[:,1].min())
    image=Image.fromarray(rgb)
    draw=ImageDraw.Draw(image,'RGBA')
    if below>=2.:
        # Mark the depth on the ruler even when the lowest point is hidden.
        y=ground+round(below*scale)
        x=(WIDTH-78)*S
        draw.line((x,ground,x,y),COLORS[side],S*2)
        draw.line((x-14*S,y,x+14*S,y),COLORS[side],S*2)
        for cx in range(WIDTH//2+52,WIDTH-96,10):
            draw.line((cx*S,y,(cx+4)*S,y),(*COLORS[side],120),S)
    caption=f'{abs(below):.1f} cm '+('below' if below>0 else 'above')+' ground'
    draw.text((S*WIDTH//2,754*S),'At ground level' if abs(below)<.05 else caption,
              font=face('Reef-Bold',33),fill=(255,250,239),anchor='mm')
    return cv2.resize(np.asarray(image),(WIDTH,HEIGHT),interpolation=cv2.INTER_AREA)


def run(roots,out):
    for name,a in replay.reference_contacts.variants(roots):
        if name=='chicken' and replay.prepare(a):break
    else:raise ValueError('Need the synthetic chicken fixture')
    pair=[replay.motion(a,'crouch_walk','deep',k) for k in ('original','measured')]
    floor=np.array([[a.deform(f)['v'][:,2].min() for f in m.poses] for m in pair])
    print('Centimetres, minimum for each side',floor.min(axis=1),'at',floor.argmin(axis=1))
    if not np.allclose(floor.min(axis=1),[-24.2554,-.6859],atol=.001):
        raise ValueError('Unexpected skeleton or rehearsal')
    mark=int(floor[0].argmin())
    with subprocess.Popen(['ffmpeg','-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgb24',
            '-s',f'{2*WIDTH}x{HEIGHT}','-r',str(RATE),'-i','-','-an','-c:v','libx264',
            '-threads','5','-preset','slow','-g','8','-crf','16','-pix_fmt','yuv420p',
            '-movflags','+faststart',str(out.with_suffix('.mp4'))],stdin=subprocess.PIPE) as pipe:
        for i in range(floor.shape[1]):
            angle=57+26*math.cos(math.tau*(i-mark)/floor.shape[1])
            frame=np.hstack([render(side,a.deform(m.poses[i]),angle) for side,m in enumerate(pair)])
            if i==mark:
                cv2.imwrite(str(out.with_suffix('.jpg')),frame[:,:,::-1],[cv2.IMWRITE_JPEG_QUALITY,95])
                print('Poster at',i,'signed floor height',floor[:,i])
            pipe.stdin.write(frame.tobytes())
    if pipe.returncode:raise ValueError('Encoding failed')


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('fixtures',type=Path,nargs='+')
    ap.add_argument('--out',type=Path,required=True)
    args=ap.parse_args()
    run(args.fixtures,args.out)
