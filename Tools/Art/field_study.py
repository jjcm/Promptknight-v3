"""Side-by-side engine captures, with exactly matched camera and lens."""
from pathlib import Path
import argparse
import csv

from PIL import Image,ImageDraw,ImageFont

ROOT=Path(__file__).resolve().parents[2]
SAVED=ROOT/'Saved'
PROOF=ROOT/'Proof/Validation/Island'
SIZE=(832,468)
PAIRS=[
    ('SnowSaltLow','01','Snowcap Ridge to Mirror Flats','Frost now follows patches of grass. The pink cast has gone from the snow.'),
    ('TeaSnow','02','Tea Terraces to Snowcap Ridge','Clusters of conifers and broadleaf trees follow the same transition as the grass below.'),
    ('SaltMoonHigh','03','Mirror Flats to Moonlit Marsh','Irregular reefs break up the shallows. The shore fades through pale green into open water.')]
PIGMENT=[
    ('MapleDunesHigh','01','Maple Vale to Saffron Dunes','Rust and copper give way to pale dunes. The end of the road thins out as it reaches the sand.'),
    ('TeaSnow','02','Tea Terraces to Snowcap Ridge','Clumps of trees cast a broad wash of shade. Smaller strokes follow the slopes into the snow.'),
    ('TeaMapleLow','03','At player height','The warm ground under the maple grove breaks into smaller patches of grass toward the tea fields.')]

def comparison(before,after,out,rows=PAIRS):
    def cameras(tag):
        return {row[0]:row[1:] for row in csv.reader((SAVED/'Views'/(tag+'.csv')).read_text().splitlines()) if row}
    a,b=cameras(before),cameras(after)
    canvas=Image.new('RGB',(1792,200+len(rows)*574+26),'#0d1229')
    draw=ImageDraw.Draw(canvas)
    def label(x,y,content,scale=22,face='Reef-Medium',ink='#f7faff'):
        font=ImageFont.truetype(str(ROOT/'Content/Type'/(face+'.ttf')),scale)
        draw.text((x,y),content,font=font,fill=ink,anchor='lm')
        return draw.textlength(content,font=font)
    mint='#7cf7dd'
    lemon='#e0ff60'
    label(52,48,'PROMPTKNIGHT     /     LANTERN SHOALS',21,'Reef-Bold',mint)
    label(50,109,'WHERE THE BIOMES MEET',66,'BarlowCondensed-ExtraBold')
    label(52,176,'FIRST PASS',21,'Reef-Bold','#aac2da')
    label(908,176,'REVISED',21,'Reef-Bold',lemon)
    label(1452,49,'UNREAL ENGINE     /     5.9',20,'Reef-Bold','#aac2da')
    for n,(shot,number,title,body) in enumerate(rows):
        if a[shot]!=b[shot]:raise ValueError('Different cameras in '+shot)
        top=200+n*574
        for j,path in enumerate([before,after]):
            with Image.open(SAVED/'Shots'/path/(shot+'.png')) as im:
                if im.width*9!=im.height*16:raise ValueError('Unexpected aspect ratio')
                canvas.paste(im.convert('RGB').resize(SIZE,Image.Resampling.LANCZOS),(52+856*j,top))
        label(53,top+510,number,29,'Reef-Bold',mint)
        width=label(112,top+510,title,26,'Reef-Bold')
        end=144+width
        length=label(end,top+510,body,21,ink='#b2c7e4')
        if end+length>1750:raise ValueError('Caption too long')
    out.parent.mkdir(parents=True,exist_ok=True)
    canvas.save(out,quality=94,subsampling=0,optimize=True)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('before')
    p.add_argument('after')
    p.add_argument('--out',type=Path,default=PROOF/'ClimateStudy.jpg')
    p.add_argument('--pigment',action='store_true')
    args=p.parse_args()
    comparison(args.before,args.after,args.out,PIGMENT if args.pigment else PAIRS)
