"""Publish an offline calculator backed by the game's own balance and weapon data."""
import csv, json, re, subprocess
from pathlib import Path
from measure import PROOF, REPORTS, ROOT, NOTES, read

HERE=Path(__file__).resolve().parent
CAST=[key+('_meshy' if note[1]=='meshy' else '') for key,note in NOTES.items()]
PRESETS=['Standard','Large','Small','Broad body · tiny head','Tiny body · large head']
def samples():
    library=ROOT/'Content/Wardrobe/Samples.pnt'
    out={}
    if library.exists():
        for item in csv.reader(library.read_text().splitlines(),delimiter='\t'):
            if not item:continue
            actor,title,kind,_=item
            assert re.fullmatch(r"guest_[a-z0-9_]+",actor)
            assert all(re.fullmatch(r"[a-zA-Z0-9 .'-]+",s) for s in (title,kind))
            bundle=read(REPORTS/'Live'/actor.removeprefix('guest_')/'catalog.json')
            rig=ROOT/'Art/Live'/(bundle['source']+'.glb')
            assert rig.exists() and bundle['shipped_as']==actor
            out[actor]=dict(name=title,kind=kind,path='../'+str(rig.relative_to(ROOT)))
    return out

def rows(name):
    with (REPORTS/(name+'.csv')).open() as f:
        return list(csv.DictReader(f))

def weapons():
    """Read models in inventory order. Fail closed if a row or curve changes shape."""
    code=(ROOT/'Source/PromptsNight/NightRules.cpp').read_text()
    header=(ROOT/'Source/PromptsNight/NightRules.h').read_text()
    source=code.split('static const FNightGun Arms[][Variants]=')[1].split('static_assert')[0]
    rows=re.findall(r'{TEXT\("(\w+)"\),TEXT\("(\w+)"\),([^}]+)}',source)
    kit=code.split('static constexpr FUpgrade Kit')[1].split('if(Kind<0')[0]
    parts=re.findall(r'\{P::(\w+),(\d+),TEXT\("(.+?)"\)\}',kit)
    def values(tag,convert):
        return [convert(n) for n in re.findall(r'[\d.]+',code.split(tag+'=')[1].split(';')[0])]
    mags=values('Bonus[3][Variants]',int)
    limits=values('Limits[Ammo]',float)
    speeds=values('Speeds[Ammo][Variants]',float)
    assert len(mags)==9 and len(limits)==5 and len(speeds)==len(rows)==15
    assert len(parts)==20 and re.search(r'MaxTier\s*=\s*4\b',header)
    result=[]
    for index,(name,kind,values_) in enumerate(rows):
        family,variant=divmod(index,3)
        if not variant:
            result.append(dict(kind=kind,limit=limits[family],models=[]))
        assert result[family]['kind']==kind
        spec=values_.split(',')
        stat=dict(reload=float(spec[6].strip('f')),spread=float(spec[7].strip('f')),
                  reach=float(spec[8].strip('f'))/100,mag=int(spec[1]),part='')
        ranked=[stat.copy()]
        for item,amount,part in parts[4*family:4*family+4]:
            percent=int(amount)/100
            if item=='Magazine':stat['mag']+=mags[index]
            elif item=='Spread':stat['spread']*=1-percent
            elif item=='Reload':stat['reload']*=1-percent
            elif item=='Range':stat['reach']*=1+percent
            elif item not in ('Optic','Cycle','Finder'):raise ValueError(item)
            stat['part']=part
            ranked.append(stat.copy())
        icon=f'gear{family}'+('','b','c')[variant]
        assert all((ROOT/'Content/Ink'/(icon+suffix+'.png')).is_file() for suffix in ('','_1','_2','_3','_4'))
        result[family]['models'].append(dict(name=name,icon=icon,count=int(spec[3]),
            base=float(spec[5].strip('f')),speed=speeds[index],ranked=ranked))
    assert [x['kind'] for x in result]==['Pistol','SMG','Rifle','Shotgun','Sniper']
    return result

def falloff():
    header=(ROOT/'Source/PromptsNight/NightRules.h').read_text()
    rule=''.join(header.split('const float Loss=Pellets>1?')[1].split(';')[0].split())
    pattern=(r'([\d.]+)f\*FMath::SmoothStep\(Falloff,([\d.]+)f\*Falloff,Distance\)'
             r':FMath::Clamp\(\(Distance/Falloff-1\.f\)\*([\d.]+)f,0\.f,([\d.]+)f\)')
    match=re.fullmatch(pattern,rule)
    if not match:raise ValueError('Check FNightGun::Impact before exporting the range curve')
    return dict(zip(('shellLoss','shellEnd','rate','cap'),map(float,match.groups())))

def rarities():
    code=(ROOT/'Source/PromptsNight/NightRules.cpp').read_text()
    part=code.split('const TCHAR* Rarity(int Tier)')[1].split('FString WeaponIcon')[0]
    names=re.findall(r'TEXT\("(\w+)"\)',part.split('uint32 TierColor')[0])
    colors=re.findall(r'0x([0-9a-fA-F]{6})',part)
    header=(ROOT/'Source/PromptsNight/NightRules.h').read_text()
    step=int(re.search(r'\bDamageStep\s*=\s*(\d+)',header).group(1))
    assert len(names)==len(colors)==5
    return [dict(name=name,color='#'+colors[i],damage=(100+step*i)/100) for i,name in enumerate(names)]

def build():
    path='Balance' if (REPORTS/'Balance.csv').exists() else 'LeadBalance'
    test='Surfaces' if (REPORTS/'Surfaces.csv').exists() else 'LeadSurfaces'
    stats=rows(test)
    probes=sum(int(s['rays']) for s in stats)
    labels=all('wrong_zone' in s for s in stats)
    errors=sum(sum(int(s.get(k,0)) for k in ['miss','extra','wrong_zone','depth_over_0.25cm']) for s in stats)
    file=rows(path)
    facts=[]
    for item in file:
        entry=dict(id=item['skin'],b=float(item['body_cm2']),h=float(item['head_cm2']),body=float(item['body_mult']),critical=float(item['crit_mult']))
        facts.append(entry)
    by_id={item['id']:item for item in facts}
    people=[]
    frames=0
    cuts=read(HERE/'Areas.json')
    guests=samples()
    camera_file=REPORTS/'Cameras.json'
    in_studio={r['skin'] for r in read(camera_file)} if camera_file.is_file() else set()
    actors=list(dict.fromkeys(c['actor'] for c in cuts))
    assert actors[:5]==CAST
    assert set(actors)==set(by_id)-{entry['id'] for entry in facts[-5:]}
    for skin in actors:
        pair=[cut for cut in cuts if cut['actor']==skin]
        assert len(pair)==2
        key=skin.removesuffix('_meshy')
        length=sum(c['count'] for c in pair)
        if skin in guests:info=dict(**guests[skin],studio=skin in in_studio)
        else:info=dict(name=key.capitalize(),kind=NOTES[key][0],path=None)
        people.append(dict(**by_id[skin],key=key,start=frames,count=length,split=pair[0]['count'],**info))
        frames+=length
    movie=PROOF/'Studio'/'HitAreas.mp4'
    count=subprocess.check_output(['ffprobe','-v','error','-select_streams','v:0','-show_entries','stream=nb_frames','-of','csv=p=0',movie],text=True).strip()
    assert int(count)==frames
    for v,label in zip(facts[-5:],PRESETS):v['label']=label
    assert facts[-5]['id']=='standard'
    data=dict(people=people,guests=guests,readings=facts,reel='Studio/HitAreas.mp4',file=path,test=test,labels=labels,rays=probes,errors=errors)
    aim='Spread' if path=='Balance' else 'LeadSpread'
    if (REPORTS/(aim+'.json')).exists():
        data['spread']=read(REPORTS/(aim+'.json'))
        data['spread']['source']='Validation/'+aim+'.csv'
    trials=REPORTS/'Range.json'
    if trials.is_file():
        audit=read(trials)
        if audit["skins"]==len(facts)-5:data['trials']=audit
    write(data,'Balance')

def portable():
    """Build from the public game, five measured fighters and the short mask reel."""
    facts=[]
    for row in rows('Balance'):
        if row['skin'] not in CAST and row['skin'] not in ('standard','large','small','broad_tiny_head','little_big_head'):
            continue
        facts.append(dict(id=row['skin'],b=float(row['body_cm2']),h=float(row['head_cm2']),
                          body=float(row['body_mult']),critical=float(row['crit_mult'])))
    assert [r['id'] for r in facts]==CAST+['standard','large','small','broad_tiny_head','little_big_head']
    for v,label in zip(facts[-5:],PRESETS):v['label']=label
    cuts=read(HERE/'Areas.json')
    people=[]
    start=0
    for i,key in enumerate(CAST):
        pair=cuts[i*2:i*2+2]
        assert len(pair)==2 and all(cut['actor']==key for cut in pair)
        length=sum(row['count'] for row in pair)
        people.append(dict(**facts[i],key=key,start=start,count=length,split=pair[0]['count'],
                           name=key.capitalize(),kind=NOTES[key][0]))
        start+=length
    reel='Validation/Island/088/Zones.mp4'
    info=json.loads(subprocess.check_output(['ffprobe','-v','error','-select_streams','v:0','-show_entries',
        'stream=nb_frames,r_frame_rate','-of','json',PROOF/reel]))['streams'][0]
    assert info['r_frame_rate']=='60/1' and int(info['nb_frames'])==start
    write(dict(people=people,readings=facts,guests={},file='Balance',reel=reel,portable=True),'Damage')

def write(data,name):
    data.update(arms=weapons(),tiers=rarities(),falloff=falloff())
    menu=(HERE/'comparison.html').read_text()
    shared=menu.split('<style>')[1].split('</style>')[0]
    page=(HERE/'balance.html').read_text().replace('%%STYLE%%',shared)
    page=page.replace('%%DATA%%',json.dumps(data,ensure_ascii=False).replace('</','<\\/'))
    page=page.replace('%%COUNT%%',str(min(9,len(data['people'])))).replace('%%REEL%%',data['reel'])
    (PROOF/(name+'.html')).write_text(page)
    print('Verified',len(data['people']),'characters,',sum(len(a['models']) for a in data['arms']),
          'weapons,',len(data['tiers']),'tiers')

if __name__=='__main__':
    import argparse
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--portable',action='store_true',help='Build Proof/Damage.html using only files in the repository')
    if parser.parse_args().portable:portable()
    else:build()
