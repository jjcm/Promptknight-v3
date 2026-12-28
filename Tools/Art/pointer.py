"""Build the game's native cursors in logical pixels and double-density pixels.

The tip and hotspot stay at (3, 3) in all three states. macOS takes the
multi-resolution TIFF. Unreal's other desktop platforms can load the PNGs.
"""
from pathlib import Path
import math
import numpy as np
from PIL import Image,ImageDraw,ImageFilter,ImageFont
import tifffile

ROOT=Path(__file__).resolve().parents[2]
OUT=ROOT/'Content'/'Pointers'
SIZE=36
INK='#0B1230'
CREAM='#fffef1'
LIME='#dbff42'
MINT='#63f1ff'
SKY='#30afff'
GOLD='#ffbd48'
STATES=('Arrow','Ready','Press')

def draw(index,density):
    scale=density*12
    n=SIZE*scale
    page=Image.new('RGBA',(n,n))
    def pt(v):return tuple(round(a*scale) for a in v)
    def shape(points,color,stroke=0):
        layer=Image.new('RGBA',page.size)
        brush=ImageDraw.Draw(layer)
        path=[pt(v) for v in points]
        brush.polygon(path,color)
        if stroke:
            r=stroke*scale
            brush.line(path+[path[0]],color,round(r*2),joint='curve')
            for x,y in path:brush.ellipse((x-r,y-r,x+r,y+r),color)
        page.alpha_composite(layer)
    # The arrow and folded lower fin stay rigid at the hit point.
    p=[(3,3),(27,17.2),(16.8,19.3),(21.6,28.5),(16.5,31.2),(11.6,21.6),(4,28.2)]
    shape(p,INK,1.65)
    shadow=page.getchannel('A').filter(ImageFilter.GaussianBlur(.87*scale))
    page=Image.new('RGBA',(n,n))
    shade=Image.new('RGBA',page.size,'#02061c')
    shade.putalpha(shadow.point(lambda x:round(.46*x)))
    page.paste(shade,pt((.51,1.15)))
    shape(p,INK,1.55)
    face=[CREAM,LIME,MINT][index]
    edge=[LIME,CREAM,CREAM][index]
    accent=[MINT,SKY,GOLD][index]
    shape(p,face)
    shape([(4.8,6.2),(14.2,18),(11.55,19.6),(5.5,24.7)],edge)
    shape([(4.2,4.7),(14.7,17.95),(23.8,16.85)],edge)
    shape([(14.62,18.12),(11.75,19.33),(16.99,29.28),(19.64,27.9)],accent)
    shape([(3.3,3.68),(14.58,17.58),(16.96,17.21)],'#ffffff')
    # Curved four-point spark echoes Sol’s polished visor.
    def spark(x,y,r,fill):
        star=[]
        for j in range(80):
            a=j*math.pi/40
            c,s=math.cos(a),math.sin(a)
            star.append((x+r*.88*c*abs(c)**1.55,y+r*s*abs(s)**1.55))
        shape(star,INK,1.22)
        shape(star,fill)
    spark(26.55,9.18,[4.9,6.64,4.0][index],[LIME,CREAM,GOLD][index])
    if index==1:spark(32.2,15.62,2.30,CREAM)
    return page.resize((SIZE*density,)*2,Image.Resampling.LANCZOS)

def build():
    OUT.mkdir(exist_ok=True)
    for i,name in enumerate(STATES):
        with tifffile.TiffWriter(OUT/(name+'.tiff')) as out:
            for d in (1,2):
                img=draw(i,d)
                img.save(OUT/(name+('' if d==1 else '@2x')+'.png'))
                out.write(np.asarray(img),photometric='rgb',extrasamples='unassalpha',
                          resolution=(72*d,72*d),resolutionunit='inch',metadata=None)
        with tifffile.TiffFile(OUT/(name+'.tiff')) as tif:
            assert len(tif.pages)==2
            for j,p in enumerate(tif.pages):
                assert p.shape==((j+1)*SIZE,(j+1)*SIZE,4)
                assert p.asarray()[(j+1)*3,(j+1)*3,3]>240

def proof():
    """Render the three hardware cursor drawings directly at 4x and 1x."""
    art=Image.new('RGBA',(960,326),INK)
    brush=ImageDraw.Draw(art)
    font=lambda size: ImageFont.truetype(str(ROOT/'Content/Type/BarlowCondensed-ExtraBold.ttf'),size)
    brush.text((36,16),'PROMPTKNIGHT',font=font(32),fill=CREAM)
    brush.text((922,22),'36 PT   /   1×  +  2×',font=font(23),fill=MINT,anchor='rt')
    for i,action in enumerate(('DEFAULT','HOVER','PRESS')):
        x=36+i*300
        brush.rounded_rectangle((x,72,x+286,252),radius=16,fill='#25345B')
        art.alpha_composite(draw(i,4),(x+48,93))
        art.alpha_composite(draw(i,1),(x+218,210))
        brush.text((x+143,286),action,font=font(25),fill=CREAM,anchor='mm')
    dest=ROOT/'Proof/Combat'
    dest.mkdir(exist_ok=True,parents=True)
    art.convert('RGB').save(dest/'Pointer.png')

if __name__=='__main__':
    build()
    proof()
