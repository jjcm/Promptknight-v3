"""Draw the same captured poses and report both contact tests."""
from pathlib import Path
import argparse,json
from PIL import Image,ImageDraw,ImageFont
from measure import ROOT,PROOF,REPORTS
from underside import study

def panel(plates,test):
    base=ROOT/'Saved/Plates'/plates
    raw=REPORTS/'Studies'/'JadeOriginal'/'sources.json'
    new=REPORTS/'Live'/'moss'/'sources.json'
    load=lambda p:json.loads(p.read_text())
    before,after=map(load,(raw,new))
    assert before['films']==after['films'] and before['library']==after['library']
    reports=[load(REPORTS/'Calibration'/(name+'.json')) for name in ('JadeOriginal','JadeStance')]
    assert all(len(info['tracks'])==48 and info['samples']==4678 for info in reports)
    ground=study(test)
    (REPORTS/'Calibration'/'JadeGrade.json').write_text(json.dumps(ground,indent=2)+'\n')
    canvas=Image.new('RGB',(1792,1168),'#10152e')
    d=ImageDraw.Draw(canvas)
    ice='#81e1ff'
    lime='#d1ff44'
    muted='#b2c6e6'
    tall='BarlowCondensed-ExtraBold'
    def label(x,y,words,size,color='white',font=tall,anchor='lm'):
        d.text((x,y),words,font=ImageFont.truetype(str(ROOT/'Content/Type'/(font+'.ttf')),size),
               anchor=anchor,fill=color)
    mark=Image.open(ROOT/'Content/Ink/Wordmark.png').convert('RGBA')
    mark.thumbnail((192,110),Image.Resampling.LANCZOS)
    canvas.paste(mark,(51,19),mark)
    label(271,52,'JADEFLOW',61)
    label(274,101,'River dragon    /    TRELLIS.2    /    20 joints',22,muted,'Reef-Medium')
    label(1741,54,'TAIL CONTACT',42,ice,tall,'rm')
    label(1741,99,'Identical camera takes and timing',22,muted,'Reef-Medium','rm')
    for i,entry in enumerate(reports):
        x=50+i*858
        color=lime if i else ice
        label(x,178,'ORIGINAL FIT' if not i else 'ADAPTIVE FIT',36,color)
        label(x+839,178,f"{entry['near_percent']:.1f}%  within 2 cm of the floor",26,color,'Reef-Bold','rm')
        for row,word in enumerate(('IDLE','RUN')):
            y=216+row*382
            im=Image.open(base/(str(row*2+i).zfill(6)+'.png')).convert('RGB')
            w,h=im.size
            box=(0,int(h*.126),w,int(h*.904))
            canvas.paste(im.crop(box).resize((838,366),Image.Resampling.LANCZOS),(x,y))
            label(x+22,y+31,word,26)
        grade=ground['skins'][('jade01','jade02')[i]]['skinned']
        label(x,1000,'Largest terrain gap or overlap',23,muted,'Reef-Medium')
        label(x+836,1000,f"{grade['worst_cm']:.2f} cm",31,color,'Reef-Bold','rm')
    d.line([(50,1040),(1743,1040)],fill='#334061',width=2)
    label(51,1084,'Floor contact uses 14 points along the underside across 4,678 grounded poses.',24,'white','Reef-Medium')
    label(51,1124,'The terrain test measures the lowest part of the animated skin across 6,403 samples on 32 island routes.',23,muted,'Reef-Medium')
    dest=PROOF/'Play/Dragon/Contact.png'
    canvas.save(dest,optimize=True)
    print(dest)

if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('plates')
    ap.add_argument('trial')
    args=ap.parse_args()
    panel(args.plates,args.trial)
