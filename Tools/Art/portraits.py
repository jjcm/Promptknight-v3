"""Contact print made from paired, unaltered, in-engine camera captures."""
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
import argparse,json

def compare(take,output):
    base=Path('Saved/Plates')/take
    cues=json.loads(base.with_suffix('.json').read_text())
    labels=['Kiko','Dash','Sumi','Sol','Pea Pilot','Kite']
    desc=['Skin & eyes','Eyes & fur','Eyes & mantle','Steel & plume','Leaf ears & eyes','Fins & eyes']
    indices=[0,1,2,3,4,5]
    shots=[(833,416,808),(816,409,769),(734,419,790),(807,402,796),(789,417,750),(775,376,718)]
    bg='#10142d'
    im=Image.new('RGB',(2096,1646),bg)
    draw=ImageDraw.Draw(im)
    def type_at(x,y,text,size,color='#f3f8ff',font='Reef-Bold',pos='lm'):
        f=ImageFont.truetype(str(Path('Content/Type')/(font+'.ttf')),size)
        draw.text((x,y),text,fill=color,font=f,anchor=pos)
    mark=Image.open('Content/Ink/Wordmark.png').convert('RGBA')
    mark.thumbnail((246,130),Image.Resampling.LANCZOS)
    im.paste(mark,(65,29),mark)
    tall='BarlowCondensed-ExtraBold'
    accent='#d2ff32'
    blue='#72e7ff'
    muted='#a3b3d5'
    draw.line((354,41,354,144),width=3,fill='#3c4870')
    type_at(410,94,'CHARACTER CLOSE-UPS',66,font=tall)
    type_at(2034,73,'TRELLIS.2    /    SABIN',32,blue,tall,'rm')
    type_at(2034,117,'Same idle motion and camera in Unreal Engine',24,muted,'Reef-Medium','rm')
    for col in range(2):
        a=62+col*1001
        for i in range(2):
            x=a+i*481
            draw.rectangle((x,186,x+470,188),fill=accent if i else '#576a96')
            type_at(x,218,['ORIGINAL FIT','REFINED FIT'][i],27,accent if i else muted,tall)
    for at,k in enumerate(indices):
        left=62+(at%2)*1001
        y=250+(at//2)*457
        x0,y0,h=shots[k]
        w=int(h*470/364)
        for off in (0,1):
            shot=Image.open(base/f'{2*k+off:06d}.png').convert('RGB')
            assert shot.size==(1600,900)
            assert all(cues[2*k][name]==cues[2*k+1][name] for name in ['angle','at','clip','pitch','zoom'])
            crop=shot.crop((x0-w//2,y0-h//2,x0+w//2,y0+h//2))
            im.paste(crop.resize((470,364),Image.Resampling.LANCZOS),(left+off*481,y))
        type_at(left,y+399,labels[k].upper(),36,font=tall)
        type_at(left+951,y+399,desc[k],24,muted,'Reef-Medium','rm')
    output.parent.mkdir(exist_ok=True,parents=True)
    im.save(output,quality=96,subsampling=0)

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument("take")
    parser.add_argument("--out",type=Path,default=Path("Proof/Performance/Closeups.jpg"))
    args=parser.parse_args()
    compare(args.take,args.out)
