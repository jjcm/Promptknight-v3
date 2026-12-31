"""Generate a loadout reference from the shipped cards and NightRules.cpp."""
from pathlib import Path
import re
from PIL import Image,ImageFont,ImageDraw

ROOT=Path(__file__).resolve().parents[2]
INK=ROOT/'Content/Ink'
TYPE=ROOT/'Content/Type'
OUT=ROOT/'Proof/Arsenal.png'

def rows():
    s=(ROOT/'Source/PromptsNight/NightRules.cpp').read_text()
    # Keep the compact trait. The two longer strings are for the in-game inventory.
    values=re.findall(r'\{TEXT\("(\w+)"\),TEXT\("(\w+)"\),0x[0-9a-f]+,([^{}]+?),TEXT\("([^"]+)"\),'
                      r'\s*TEXT\("[^"]+"\),TEXT\("[^"]+"\)\}',s)
    assert len(values)==15
    for i,(name,family,stats,trait) in enumerate(values):
        mag,supply,shots,interval,dmg,reload,*_=stats.replace('f','').split(',')
        yield i//3,i%3,name,family,mag,shots,float(dmg),float(reload),float(interval),trait

def draw():
    img=Image.new('RGB',(1472,1354),'#09162b')
    d=ImageDraw.Draw(img)
    def write(x,y,s,pt,c='#f2f6ff',style='BarlowCondensed-ExtraBold',anchor='lm'):
        f=ImageFont.truetype(str(TYPE/(style+'.ttf')),pt)
        d.text((x,y),s,font=f,fill=c,anchor=anchor)
    def medium(x,y,s,pt=17,c='#c9d7f2'):
        write(x,y,s,pt,c,'Reef-Medium')
    write(49,60,'PROMPTKNIGHT',54)
    write(362,60,'/   FIELD ARMORY',54,'#dfff47')
    medium(52,111,'Common stats  /  Body damage before falloff, armor and size scaling. Each row shares a quick slot.',19)
    write(1415,63,'15 MODELS   /   5 CLASSES',27,'#7addf5',anchor='rm')
    for k,v,name,family,mag,pellets,damage,sec,interval,trait in rows():
        x=50+465*v
        y=151+225*k
        paint=['#ff8c76','#67e4cb','#f3c06b','#fb86bd','#bda5ff'][k]
        d.rounded_rectangle((x,y,x+441,y+207),radius=15,fill='#101f38',outline='#273b5d',width=2)
        d.rounded_rectangle((x+17,y+20,x+22,y+42),radius=2,fill=paint)
        write(x+33,y+30,name.upper(),31)
        write(x+419,y+30,family.upper(),22,paint,anchor='rm')
        pic=Image.open(INK/('gear'+str(k)+('','b','c')[v]+'.png')).convert('RGBA')
        pic.thumbnail((241,103),Image.Resampling.LANCZOS)
        img.paste(pic,(x+132-pic.width//2,y+106-pic.height//2),pic)
        medium(x+270,y+78,trait,17,'#ffffff')
        medium(x+270,y+109,mag+' in mag')
        medium(x+270,y+138,f'{sec:g}s reload')
        d.line((x+20,y+166,x+420,y+166),fill='#2d405e',width=1)
        power=(pellets+' × ' if int(pellets)>1 else '')+f'{damage:g}'
        medium(x+20,y+185,power+' damage',16,paint)
        write(x+420,y+185,('Reload after every shot' if mag=='1' else f'{interval:g}s between shots'),16,'#aebedc','Reef-Medium','rm')
    medium(51,1304,'Tap E to pick up. Hold E to replace a different model. Walk over the same model to upgrade.',21,'#e2ff78')
    img.save(OUT,optimize=True)

if __name__=='__main__':draw()
