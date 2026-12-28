"""Put matched Unreal screenshots side by side. Keep exact poses and colour intact."""
from PIL import Image,ImageDraw,ImageFont
from pathlib import Path
import json,sys
import argparse

def sheet(folder,out,action,headline,subtitle):
    roles=[('sol','Sol','Knight'),('sumi','Sumi','Octopus'),('dash','Dash','Corgi'),('kiko','Kiko','School kid'),('kite','Kite','Manta ray')]
    w,h=730,462
    m,sep=54,8
    total=w*2+m*2+sep
    title=226
    image=Image.new('RGB',(total,title+5*h+4*sep+96),'#0f1226')
    draw=ImageDraw.Draw(image)
    def text(x,y,value,pt,index=0,color='#f4f8ff',anc='lm'):
        font=ImageFont.truetype('/System/Library/Fonts/Avenir Next.ttc',pt,index)
        draw.text((x,y),value,anchor=anc,font=font,fill=color)
    lime='#dfff58'
    text(m,46,'PROMPTKNIGHT',34,9,lime)
    text(total-m,46,'UNREAL ENGINE  5.9',22,2,'#97b0d7','rm')
    text(m,107,headline,56,0)
    text(m,191,'TRELLIS.2',34)
    text(m+196,193,'Sabin',24,5,'#a3b7de')
    text(m+w+sep,191,'Meshy 7.5',34)
    text(m+w+sep+193,193,'Image to 3D',24,5,'#a3b7de')
    for row,(id,name,form) in enumerate(roles):
        for col,suffix in enumerate(['','_meshy']):
            file=folder/(id+suffix+'_'+action+'_00000.png')
            raw=Image.open(file).convert('RGB')
            raw=raw.resize((round(raw.width*h/raw.height),h),Image.Resampling.LANCZOS)
            x=m+col*(w+sep)
            y=title+row*(h+sep)
            left=(raw.width-w)//2
            image.paste(raw.crop((left,0,left+w,h)),(x,y))
            if not col:
                if id=="kite":y+=344
                text(x+23,y+42,name,30)
                text(x+23,y+75,form,19,2,'#cbe1ff')
    text(m,image.height-46,subtitle,25,5,'#c5d3e8')
    image.save(out,quality=96,subsampling=0)

if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('folder',type=Path)
    ap.add_argument('out',type=Path)
    ap.add_argument('--action',default='rifle')
    ap.add_argument('--headline',default='Five silhouettes, one fitting')
    ap.add_argument('--subtitle',default='Same concept, lens, gear and lighting. First rig test before fitting the filmed motion.')
    args=ap.parse_args()
    sheet(**vars(args))
