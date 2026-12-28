"""Visualize the server surface cast classifications from -NightSurface."""
from pathlib import Path
import csv,sys,math
from PIL import Image,ImageDraw,ImageFont

src=Path('Saved/SurfaceChecks')
dst=Path('Proof/Validation')
dst.mkdir(exist_ok=True,parents=True)
source=src/'checks.csv'
data=list(csv.DictReader(source.open()))
library=Path('Content/Wardrobe/Samples.pnt')
guest={id:title for id,title,kind,prompt in csv.reader(library.read_text().splitlines(),delimiter='\t')} if library.exists() else {}
roles=list(dict.fromkeys(r['skin'] for r in data))
columns=dict(run='Running',aim_rifle='Rifle sight',carry_smg='SMG carry',jump='Jump from above')
if len(sys.argv)<2 or sys.argv[1]=='Surfaces':
    from roster import expected_cast
    from itertools import product
    observed={(r['skin'],r['clip']) for r in data}
    if observed!=set(product(expected_cast(),columns)) or len(data)!=len(observed):
        raise ValueError('Expected all four camera angles for every character')
dark='#111532';card='#1b2245';typeface='#f5faff';secondary='#a3b9dd'
acid='#ddff33';mint='#56f1ed';rose='#ff5656'
width=1440
height=342+len(roles)*245
out=Image.new('RGB',(width,height),dark)
p=ImageDraw.Draw(out)
def title(x,y,msg,size,face='Reef-Medium',color=typeface,anchor='lm'):
    font=ImageFont.truetype('Content/Type/'+face+'.ttf',size)
    p.text((x,y),msg,font=font,fill=color,anchor=anchor)
strong='BarlowCondensed-ExtraBold';bold='Reef-Bold'
title(60,52,'PROMPTKNIGHT     /     SERVER CHECKS',20,bold,mint)
title(58,113,'DO SHOTS FOLLOW THE SKIN?',64,strong)
for k,(caption,color) in enumerate([('Body',mint),('Critical',acid),('Error',rose)]):
    u=973+144*k
    p.ellipse((u,51,u+19,70),fill=color);title(u+31,60,caption,19,bold)
def count(key):return sum(int(r[key]) for r in data)
errors=count('miss')+count('extra')+count('depth_over_0.25cm')+sum(int(r.get('wrong_zone',0)) for r in data)
title(60,184,f"{count('rays'):,} rays     /     {count('hits'):,} hit the mesh     /     {errors:,} mismatches     /     {count('cover_leaks'):,} leaks in {count('cover_checks'):,} cover checks",23,bold)
for i,c in enumerate(columns.values()):title(384+i*278,249,c,20,bold,secondary,'mm')
for j,role in enumerate(roles):
    y=276+j*245
    label=guest.get(role,role.replace('_meshy','')).upper()
    title(60,y+87,label,min(44,335//len(label)*2),strong)
    title(60,y+133,'Meshy 7.5' if role.endswith('_meshy') else 'TRELLIS.2',21,bold,secondary)
    for i,clip in enumerate(columns):
        u=384+i*278
        p.rounded_rectangle((u-132,y,u+132,y+228),17,card)
        probes=(src/(role+'_'+clip+'.raw')).read_bytes()
        n=round(math.sqrt(len(probes)))
        def rgb(hex):return tuple(bytes.fromhex(hex[1:]))
        hue={0:rgb(card),112:rgb(mint),192:rgb(acid),233:rgb(rose),234:rgb(rose),255:rgb(rose)}
        probe=Image.new('RGB',(n,n));probe.putdata([hue[b] for b in probes])
        out.paste(probe.resize((222,222),Image.Resampling.NEAREST),(u-111,y+3))
title(60,height-32,'Server triangle queries compared with a separate depth rasterizer. Each view is scaled to the actor. Weapons are excluded.',19,'Reef-Medium',secondary)
print(len(roles),'actors',count('rays'),'rays',errors,'errors',count('cover_checks'),'cover checks')
tag=sys.argv[1] if len(sys.argv)>1 else 'Surfaces'
out.save(dst/(tag+'.png'))
(dst/(tag+'.csv')).write_bytes(source.read_bytes())
