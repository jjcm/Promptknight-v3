"""Side-by-side contact prints. All pictures come from the Unreal back buffer."""
from pathlib import Path
import argparse, hashlib, json
from PIL import Image, ImageDraw, ImageFont
from measure import ROOT, PROOF, REPORTS

FONT=ROOT/'Content/Type'
CAPTURE=ROOT/'Saved/Plates'
FOLDER=PROOF/'Performance'
INK='#f2f5ff'
LIME='#d3ff35'
ICE='#77e9ff'
GREY='#a9b9d7'
BASE='#0e122a'

def read(tag,i):
    base=CAPTURE/tag
    entries=[s.split() for s in (base/'cues.txt').read_text().splitlines()]
    entry,=[row for row in entries if int(row[-1])==i]
    frame=base/f'{i:06d}.png'
    return Image.open(frame).convert('RGB'),entry[1:-1],hashlib.sha256(frame.read_bytes()).hexdigest()

def contact(args):
    if args.fox:
        title='FROST POUCH'
        artist='COAT RECONSTRUCTION'
        proof='Tailoring'
        pair=[('facesweep15','EARLY BIND',[36,37,38]),(args.fox,'FITTED COAT',[0,1,2])]
        labels=['HEAD TURN','BLINK','RETURN']
        crop=(459,214,1121,702)
        report=REPORTS/'Live/fox'
        study=json.loads((report/'felt.json').read_text())
        assert study['watertight']
        notes=[('AT THE COLLAR','Loose fur left holes when the fox turned. A continuous surface now carries the original color and relief.'),
               ('SURFACE',f"{study['faces']:,} triangles  /  {study['texture']:,} px texture")]
        info='The same idle take at three camera angles'
    else:
        title='BUOY BOLT'
        artist='WEAPON FIT'
        proof='Stock'
        pair=[('pad01','EARLY BIND',[0,2,4]),(args.bolt,'FITTED STOCK',[args.start,args.start+2,args.start+4])]
        labels=['AIM','CARRY','RELOAD']
        crop=(178,99,1422,794)
        report=REPORTS/'Live/bolt'
        notes=[('AT THE SHOULDER','The suit hid the stock during a run. Both hands now move with the rifle to clear the chest plate.'),
               ('MOTION','3 rifle takes  /  2 arm chains')]
        info='The same action, lens and time in both rows'
    specs=json.loads((report/'bundle.json').read_text())
    assert len(specs['tracks'])==51
    records={}
    cover=Image.new('RGB',(2112,1490),BASE)
    draw=ImageDraw.Draw(cover)
    def write(x,y,copy,size,tint=INK,style='BarlowCondensed-ExtraBold',anchor='lm',limit=0):
        font=ImageFont.truetype(str(FONT/(style+'.ttf')),size)
        if limit:assert font.getlength(copy)<=limit,(copy,font.getlength(copy))
        draw.text((x,y),copy,fill=tint,font=font,anchor=anchor)
    mark=Image.open(ROOT/'Content/Ink/Wordmark.png').convert('RGBA')
    mark.thumbnail((211,113),Image.Resampling.LANCZOS)
    cover.paste(mark,(60,42),mark)
    draw.line((321,48,321,147),fill='#364167',width=3)
    write(378,98,title,94)
    write(2051,74,artist,49,ICE,anchor='rm')
    write(2051,126,info,26,GREY,'Reef-Medium','rm')
    baseline=[]
    for i,(tag,legend,frames) in enumerate(pair):
        y=185+555*i
        color=(GREY,LIME)[i]
        write(60,y+26,legend,36,color)
        draw.line((354,y+26,2052,y+26),fill='#314068',width=2)
        shots=[]
        for j,idx in enumerate(frames):
            photo,params,digest=read(tag,idx)
            if i:assert baseline[j]==params,(baseline[j],params)
            else:baseline.append(params)
            assert photo.size==(1600,900)
            shots.append(dict(cue=params,image_sha256=digest))
            x=60+j*672
            tile=photo.crop(crop)
            if args.fox:tile=tile.resize((648,478),Image.Resampling.LANCZOS)
            else:
                tile=photo.crop((161,147,1336,813))
                # Frame both hands and the stock. Leave the original aspect intact.
                tile.thumbnail((648,478),Image.Resampling.LANCZOS)
            cover.paste(tile,(x,y+59+(478-tile.height)//2))
            draw.rectangle((x,y+59,x+5,y+59+478),fill=color)
            if not args.fox:
                write(x+20,y+85,labels[j],26,INK)
                write(x+648,y+85,f"{float(params[2]):.3f} s",22,GREY,'Reef-Medium','rm')
        records[tag]=shots
    draw.line((60,1313,2051,1313),fill='#314068',width=3)
    for x,(cap,desc),width in zip([60,1574],notes,[1461,478]):
        write(x,1365,cap,28,ICE)
        write(x,1417,desc,25,INK,'Reef-Medium',limit=width)
    FOLDER.mkdir(exist_ok=True,parents=True)
    cover.save(FOLDER/(proof+'.jpg'),quality=96,subsampling=0)
    folder=REPORTS/'Prints'
    folder.mkdir(exist_ok=True)
    (folder/(proof+'.json')).write_text(json.dumps(records,indent=2)+'\n')

if __name__=='__main__':
    p=argparse.ArgumentParser()
    g=p.add_mutually_exclusive_group(required=True)
    g.add_argument('--fox')
    g.add_argument('--bolt')
    p.add_argument('--start',type=int,default=0)
    contact(p.parse_args())
