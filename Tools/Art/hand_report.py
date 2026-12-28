"""Make an annotated matched-pair contact sheet from two Unreal grip passes."""
import argparse
import json
from PIL import Image, ImageDraw, ImageFont
from hand_replay import ROOT, CAST, ACTORS, SKINS, installed


def draw(before,after,dest):
    names=dict(row.split('\t')[:2] for row in (CAST/'Samples.pnt').read_text().splitlines() if '\t' in row)
    sheet=Image.new('RGB',(1408,1434),'#0c192b')
    pen=ImageDraw.Draw(sheet)
    def label(x,y,s,size=22,c='#dce7f6',face='Reef-Bold',anchor='ls'):
        f=ImageFont.truetype(str(ROOT/'Content/Type'/(face+'.ttf')),size)
        pen.text((x,y),s,font=f,fill=c,anchor=anchor)
    mint,muted='#65e0cc','#aac0da'
    label(46,49,'PROMPTKNIGHT     /     MOTION STUDIES      •      02',18,mint)
    label(1362,49,'UNREAL ENGINE     /     IMPACT FRAME',18,muted,anchor='rs')
    label(44,122,'TWO HANDS ON THE HAMMER',70,'white','BarlowCondensed-ExtraBold')
    label(46,165,'Same skin, camera and filmed swing. Each hand is tested at 122 points across the two swings.',23,muted,'Reef-Medium')
    label(328,223,'CAPTURED MOTION',19,muted)
    label(854,223,'FITTED TO THE HANDLE',19,mint)
    missed=count=0
    for k,n in enumerate(('guest_pea','guest_marin','guest_iris','guest_bulk')):
        a=json.loads((SKINS.parent/'Hands'/(n+'.json')).read_text())
        assert installed(n,a['performance'])==a['refit']
        lost=sum(hand['empty']for hand in a['before'].values())
        gone=sum(hand['empty']for hand in a['hands'].values())
        total=sum(hand['empty']+hand['contact']for hand in a['hands'].values())
        assert gone==0 and lost>0 and total==244
        missed+=lost
        count+=total
        y=244+k*260
        pen.line((46,y-9,1362,y-9),fill='#263850',width=1)
        label(46,y+74,names[n].upper(),40,'white','BarlowCondensed-ExtraBold')
        label(46,y+123,'Missed contacts',20,muted)
        label(46,y+164,f'{lost} / {total}',26,'#ffbc80')
        label(46,y+198,f'{gone} / {total}  after fitting',20,mint)
        for i,p in enumerate([before,after]):
            with Image.open(ROOT/'Saved/Plates'/p/('%06d.png'%(ACTORS.index(n)*7))) as im:
                assert im.width*9==im.height*16
                w,h=im.size
                tile=im.crop((0,round(h*.06),round(w*.87),round(h*.79))).resize((510,241),Image.Resampling.LANCZOS)
                sheet.paste(tile,(328+526*i,y))
    label(46,1321,f'{missed:,} missed contacts reduced to zero across {count:,} hand samples.',28,'white')
    label(46,1361,'A miss means the nearest part of the hand is more than 4.8 mm from the handle. This test checks separation.',20,muted,'Reef-Medium')
    label(46,1394,'A solid glove can still overlap the handle. Thumb position and wrist shape need a separate visual check.',20,muted,'Reef-Medium')
    sheet.save(dest,quality=95,subsampling=0)
    print(dest,missed,count)


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('before')
    cli.add_argument('after')
    draw(**vars(cli.parse_args()),dest=SKINS.parent/'Hands.jpg')
