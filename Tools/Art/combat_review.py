"""Build the local frame viewer from the verified UE videos and their marker logs."""
from pathlib import Path
import argparse,base64,json,re,subprocess

ROOT=Path(__file__).resolve().parents[2]
OUT=ROOT/'Proof'/'Combat'
CACHE=ROOT/'Saved'/'QA'/'CombatPreview'

def build(clip,reread):
    record=json.loads((OUT/f'{clip}.json').read_text())
    fps=record['rate']
    data=record['markers']
    assert fps==60
    if clip=='Shatter':
        shots=[
            ('sol','Sol','Knight','The crest and visor catch the first gold lines. The plates on the boots leave last.'),
            ('sumi','Sumi','Octopus','Follow the light around the mantle and down each curled tentacle. The tips hold their shape after the centre opens.'),
            ('dash','Dash','Corgi','Dash is running as the shot lands. Watch the pulse cross the goggles and pass down the legs.'),
            ('kite','Kite','Manta ray','The wave fans out from the body. The two wingtips separate far from the centre of the hit.'),
            ('kiko','Kiko','Student','Kiko is in midair when the shot lands. Watch the shoes separate as the last pieces of the silhouette disappear.')]
        scenes=[]
        for name,title,role,detail in shots:
            scenes.append((f'Fracture_{name}_35',title+' · '+role,detail))
    elif clip=='Lab':
        source=json.loads((OUT/'Roster.json').read_text())
        assert record['reference']==source['source'] and list(source['skins'])==list(data)
        scenes=[]
        for name,item in source['skins'].items():
            maker='Meshy' if name.endswith('_meshy') else 'TRELLIS.2'
            detail=f"{maker}  ·  {item['triangles']:,} triangles. Recorded at half speed in the Motion Lab."
            scenes.append((name,item['name'],detail))
    elif clip=='Duel':
        blocked=75-int(re.search(r'(\d+) blocked',record['hit'])[1])
        scenes=[
          ('Ward','Shield hit','Sol absorbs 17 damage. The honeycomb spreads from the impact point and his health stays at 100.'),
          ('Crack','Shield break','The next hit takes the last 33 shield. Watch the glass break away from Sol’s armour.'),
          ('Wound','Health hit','With no shield left, Sol loses 18 HP. The red spray follows the angle of impact.'),
          ('Shatter','Damage through shield',f'Sumi’s shield absorbs {blocked}. The remaining 9 come off health, so both numbers appear.'),
          ('Burst','Elimination','Cracks run across Sumi’s last pose. The tentacles break apart as weapons and Nectar fall.'),
          ('Spoils','Loot drop','Three guns and two Nectar bottles land separately. The gold shotgun still holds 3 rounds with 9 in reserve.'),
          ('Gold','Legendary pickup','Sol equips the shotgun. The extra rifle brings his Uncommon rifle up to Epic.'),
          ('Farewell','Storm damage','The storm takes the last of Sol’s health through 45 shield. His equipment scatters with the burst.')]
    else:
        scenes=[]
        for tag in data:
            if tag=='Cover':continue
            name,tier=tag.split('_')
            if name=='Sunstreak':
                lvl=len(scenes)
                detail=['Black grips and a cream receiver pick out the standard rifle.',
                    'A matching rifle adds a green enamel finish.',
                    'Blue steel and machined bands appear on the barrel.',
                    'Purple metalwork frames an inset four-point crest.',
                    'Polished gold, black enamel and a ruby centre catch the moving highlight.'][lvl]
                scenes.append((tag,tier+' rifle',detail+(' Damage rises '+str(lvl*8)+'% over Common.' if lvl else '')))
            else:
                group={'Saltpop':'pistol','Mako':'SMG','Conch':'shotgun','Nightglass':'sniper'}[name]
                detail={'Saltpop':'The flash crosses the slide and the muzzle while Sol holds the pistol in both hands.',
                    'Mako':'Look for the red crest above the magazine and the black bands around the muzzle.',
                    'Conch':'Light moves from the receiver across the foregrip and the wide vented barrel.',
                    'Nightglass':'The scope, barrel and stock carry the same finish along the length of the rifle.'}[name]
                scenes.append((tag,name+' '+group,detail))
    # The first item is already highlighted before playback starts.
    # Keep the artwork in sync with its caption, weapon and model.
    poster=scenes[0][0]
    rows=[]
    for key,title,description in scenes:
        at=data[key]['Intact'] if clip=='Lab' else round(data[key]*fps)
        frame=at+42 if clip=='Armory' else at+4 if key=='Burst' else at
        start=at if clip=='Armory' else max(0,at-10)
        row=dict(key=key,title=title,description=description,frame=frame,start=start)
        if clip=='Shatter':
            tag,name,_=key.split('_')
            row['start']=max(0,round(data[f'{tag}_{name}_04']*fps)-8)
            row['stops']=[round(data[f'{tag}_{name}_{step}']*fps) for step in (33,35,39)]
            row['plates']=record['plates'][name]
        if clip=='Lab':
            params=data[key]
            alt=key.removesuffix('_meshy') if key.endswith('_meshy') else key+'_meshy'
            row.update(start=params['start'],plates=source['skins'][key]['plates'],
                       stops=[params[label] for label in ('Intact','Cracks','Split','Scatter')])
            if alt in data:
                row.update(alternate=list(data).index(alt),compare='See Meshy' if alt.endswith('_meshy') else 'See TRELLIS.2')
        rows.append(row)
    rows[0]['start']=0
    assert all(0<=r['frame']<record['frames'] for r in rows)
    assert all(a['frame']<b['frame'] for a,b in zip(rows,rows[1:]))
    sub=CACHE/record['source']/clip
    sub.mkdir(parents=True,exist_ok=True)
    for i,r in enumerate(rows):
        shot=sub/(r['key']+'.jpg')
        cover=OUT/(clip+'Cover.jpg')
        for path,width in [(shot,224)]+([(cover,1440)] if r['key']==poster else []):
            if not reread or not path.exists():
                subprocess.run(['ffmpeg','-v','error','-y','-threads','2','-ss',f"{r['frame']/fps:.7f}",
                    '-i',str(OUT/(clip+'.mp4')),'-frames:v','1','-vf',f'scale={width}:-2','-q:v','2',str(path)],check=True)
        r['thumbnail']='data:image/jpeg;base64,'+base64.b64encode(shot.read_bytes()).decode('ascii')
    return dict(key=clip,frames=record['frames'],fps=fps,rows=rows,span=record.get('framesPerSkin',0))

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cached',action='store_true',help='Reuse existing poster and thumbnail captures when styling.')
    parser.add_argument('--stills',action='store_true')
    args=parser.parse_args()
    data=[build(c,args.cached) for c in ['Shatter','Duel','Armory','Lab']]
    if args.stills:return
    template=Path(__file__).with_suffix('.html').read_text()
    assert template.count('__CHAPTERS__')==1
    doc=template.replace('__CHAPTERS__',json.dumps(data,ensure_ascii=False,separators=(',',':')))
    (OUT.parent/'Combat.html').write_text(doc)
    print('Combat.html',sum(len(c['rows']) for c in data),'key frames')

if __name__=='__main__':main()
