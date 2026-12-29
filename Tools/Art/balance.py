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
    code=(ROOT/'Source/PromptsNight/NightRules.cpp').read_text()
    # The hit-zone comparison has one representative per class. Match the
    # default models in the film and the tier order in NightRules::Part.
    header=(ROOT/'Source/PromptsNight/NightRules.h').read_text()
    data=[]
    for name,typ,line in re.findall(r'{TEXT\("(\w+)"\),TEXT\("(\w+)"\),([^}]+)}',code):
        if not line.startswith('0x') or any(g['kind']==typ for g in data):continue
        specs=line.split(',')
        data.append(dict(name=name,kind=typ,count=int(specs[3]),base=float(specs[5].strip('f')),
                         reload=float(specs[6].strip('f')),spread=float(specs[7].strip('f')),
                         reach=float(specs[8].strip('f'))/100,mag=int(specs[1])))
    assert len(data)==5
    kit=code.split('static constexpr FUpgrade Kit')[1].split('if(Kind<0')[0]
    parts=re.findall(r'\{P::(\w+),(\d+),TEXT\("(.+?)"\)\}',kit)
    assert len(parts)==20 and re.search(r'MaxTier\s*=\s*4\b',header)
    for i,gun in enumerate(data):
        stats=dict(reload=gun['reload'],spread=gun['spread'],reach=gun['reach'],mag=gun['mag'],part='')
        gun['ranked']=[stats.copy()]
        for kind,value,part in parts[4*i:4*i+4]:
            amount=int(value)
            if kind=='Magazine':stats['mag']+=amount
            if kind=='Spread':stats['spread']*=1-amount/100
            if kind=='Reload':stats['reload']*=1-amount/100
            if kind=='Range':stats['reach']*=1+amount/100
            stats['part']=part
            gun['ranked'].append(stats.copy())
    return data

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
    data=dict(people=people,guests=guests,readings=facts,arms=weapons(),tiers=rarities(),file=path,test=test,labels=labels,rays=probes,errors=errors)
    aim='Spread' if path=='Balance' else 'LeadSpread'
    if (REPORTS/(aim+'.json')).exists():
        data['spread']=read(REPORTS/(aim+'.json'))
        data['spread']['source']='Validation/'+aim+'.csv'
    trials=REPORTS/'Range.json'
    if trials.is_file():
        audit=read(trials)
        if audit["skins"]==len(facts)-5:data['trials']=audit
    menu=(HERE/'comparison.html').read_text()
    shared=menu.split('<style>')[1].split('</style>')[0]
    page=(HERE/'balance.html').read_text().replace('%%STYLE%%',shared)
    page=page.replace('%%DATA%%',json.dumps(data,ensure_ascii=False).replace('</','<\\/'))
    page=page.replace('%%COUNT%%',str(min(9,len(people))))
    (PROOF/'Balance.html').write_text(page)
    print('Verified',len(facts)-5,'characters,',len(data['arms']),'weapons,',len(data['tiers']),'tiers,',probes,'rays')
if __name__=='__main__':build()
