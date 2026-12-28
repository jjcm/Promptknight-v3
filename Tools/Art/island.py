"""Build an offline, interactive atlas directly from Unreal QA sessions."""
from pathlib import Path
from PIL import Image
import argparse
import csv
import hashlib
import json
import math
import re
import shutil
import sys

from shoreline import atlas, ROOT, TITLES, HALF, CELL
from landmarks import HALLS
import groundcheck
import transects


FIELDS=['Tea Terraces','Snowcap Ridge','Blossom Wood','Maple Vale','Saffron Dunes',
        'Goldwind Downs','Mirror Flats','Moonlit Marsh']
PLACES=['Lantern Plaza','Beacon Hill','Koi Gardens','Night Market','Sunwash','Windward',
        'Saltglass','Moon Steps','Pearl Keep','Sun Citadel']
HUBS='Lantern Beacon Koi Market Sunwash Windward Salt Moon Pearl Citadel'.split()
CAPTIONS=[
    ('The puppet theatre','Two carved waves frame the entrance. Cross the stage or take the outer stairs to look down into the stalls.'),
    ('The observatory','Follow the brass stars to the telescope dome. Two exterior ramps make it possible to climb without crossing the main hall.'),
    ('The orchid house','A giant pink bloom rises through curved glass panels. Climb around the planting hall to reach the upper galleries.'),
    ('The firework guild','Look for the fluted chimney above the maples. Circle the workshop past the hanging bell and duck inside under the green eaves.'),
    ('The caravanserai','Blue tile marks the way to a shaded courtyard. The tower and the long upper arcade give cover above the well.'),
    ('The airpost','The balloon is a landmark for gliders. Pass the windsocks into the packing hall and follow the baggage ramps to the loft.'),
    ('The glassworks','A brass lens hangs between two glass fans. The steps outside the workshop lead to an elevated crossing.'),
    ('The jazz pavilion','A gold horn marks the open stage. Cross the courtyard between the two sails or take the steps to the balcony.'),
    ('Pearl Keep','Look for the layered green roofs above the southern cliffs. Move through the red gate and climb the keep for a view along the ridge.'),
    ('Sun Citadel','A walled courtyard sits beneath copper towers. Find the upper gallery for a sightline over the approach.')]
BEACHES=dict(Cargo='The spilled cargo',Sail='The torn sail',Bell='The ship’s bell',Anchor='The lost anchor',
             Lantern='The stern lamp',Ribs='The shipwreck',Carp='The figurehead',Helm='The helm',
             Clock='The sun clock',Turtles='The turtle trail',Mender='The boat mender',Rowboat='The skiff',
             Gulls='The gulls',Pans='The salt pans',Floats='Glass floats',Midden='Shell bank',
             Chimes='Wind chimes',Kayak='The kayak',Clam='The giant clam',Net='The drying net',
             Fleet='The toy fleet',Castle='The sandcastle')
SAVE=ROOT/'Saved'
OUT=ROOT/'Proof/Island'
EVIDENCE=ROOT/'Proof/Validation/Island'


def ensure(condition,label):
    if not condition:raise ValueError(label)


def sheet(name):
    raw=(SAVE/(name+'.bgra')).read_bytes()
    side=math.isqrt(len(raw)//4)
    ensure(len(raw)==4*side**2 and side>=1024,'Bad chart '+name)
    return Image.frombytes('RGBA',(side,side),raw,'raw','BGRA')


def charts():
    sheet('Overview').convert('RGB').save(OUT/'Overview.webp',quality=94,method=5)
    sheet('Detail').convert('RGB').save(OUT/'Detail.webp',quality=89)
    crests=sheet('Crests')
    w=crests.width//4
    for i in range(11):
        x,y=i%4*w,i//4*w
        crests.crop((x,y,x+w,y+w)).save(OUT/f'Pin{i}.png')


def locate(x,y):
    return [round(.5+float(y)/(200*HALF),6),round(.5-float(x)/(200*HALF),6)]


def table(file):return list(csv.DictReader(file.read_text().splitlines()))


def course_data(tag,field):
    records=table(SAVE/(tag+'-metrics.csv'))
    points=table(SAVE/(tag+'-courses.csv'))
    ensure(not any(q['status']=='fail' for q in records),'Island check failed')
    def metric(group,key):
        return {q['metric']:float(q['value']) for q in records if q['section']==group and q['id']==key}
    def region(p):
        j,i=[round((float(p[t])*.01+HALF)/CELL)for t in ('y','x')]
        return int(field['w'][j,i].argmax())
    clock=metric('crossing','island')
    routes=[]
    for key in sorted({p['route'] for p in points if re.fullmatch('D[0-9]{3}',p['route'])}):
        plan=metric('crossing',key)
        walk=[p for p in points if p['route']==key]
        driven=[]
        for pace in 'RS':
            run=metric('driven',key+pace)
            if run:
                ensure(run['snags']==0 and .98<run['against_plan']<1.02,'Route left ground')
                driven.append(round(run['time']*60,2))
        ensure(10<=plan['run']<=15 and 10<=plan['sprint']<=15,'Route misses budget')
        routes.append(dict(heading=int(key[1:]),start=region(walk[0]),end=region(walk[-1]),
                      distance=round(plan['route'],1),climb=round(plan['climb']),test=driven,
                      seconds=[round(plan[t]*60,2) for t in ('run','sprint')],
                      steps=[[*locate(p['x'],p['y']),float(p['metres']),round(float(p['z'])*.01,1)] for p in walk]))
    ensure(len(routes)==12 and sum(len(r['test'])for r in routes)==8,'Incomplete route sweep')
    return dict(routes=routes,speed=[clock[k+'_speed']*.01 for k in ('run','sprint')],
                trailKm=metric('road','island')['length'])


def compile_data(args):
    level=ROOT/'Content/Archipelago/Lantern.pni'
    lots,land=atlas(level)
    coast=json.loads((SAVE/'Reach/Shore/shore.json').read_text())
    ensure(hashlib.sha256(level.read_bytes()).hexdigest()==coast['source'],'Mismatched map')
    data=dict(course_data(args.land,land),area=coast['landKm2'],fields=FIELDS,names=TITLES,bridges=[],towns=[],shore=[])
    entries=[d for d in table(SAVE/(args.buildings+'.csv')) if d['type']=='clear']
    log=(SAVE/(args.buildings+'.log')).read_text()
    checks=re.search(r'Construction tests. (\d+) panels. (\d+) paths to (\d+) rooms. (\d+) raised. (\d+) capsule samples. \d+ edits. 0 issues.',log)
    ensure(checks and len(entries)==int(checks[2]) and len(set(d['panel']for d in entries))==int(checks[3]),'Incomplete tour')
    data.update(zip(['panels','walks','rooms','upstairs','samples'],map(int,checks.groups())))
    area=land['z']>32
    w=land['w'].astype('f')
    data['mixed']=round(float((w.max(2)[area]/w.sum(2)[area]<.95).mean())*100,1)
    for k,spot in enumerate(PLACES):
        if k<8:
            kind=30+k
            lot=next(l for l in lots if l[5]==kind)
            field=k
            art=HALLS[k]
            photos=[art+'Front',art+'Gate',art+'Floor',art+'Roof',HUBS[k]+'Loft']
            # A few very tall towers work better from below than across.
            if k==0:photos[0],photos[1]=photos[1],photos[0]
        else:
            kind=k
            lot=lots[k]
            field=round(land['w'][round((lot[1]*.01+HALF)/CELL),round((lot[0]*.01+HALF)/CELL)].argmax())
            photos=[HUBS[k]+suffix for suffix in ['','Gate','Hall','Upper','Loft']]
        rows=[d for d in entries if int(d['kind'])==kind]
        title,body=CAPTIONS[k]
        data['towns'].append(dict(name=spot,field=field,title=title,body=body,images=photos,at=locate(*lot[:2]),
                        paths=len(rows),rooms=len(set(d['panel'] for d in rows)),height=round(lot[2]*.01)))
    for entry in coast['transitions']:
        label=entry['edge']
        pair=[i for i,k in enumerate(TITLES) if k in label]
        data['bridges'].append(dict(name=label,pair=pair,**transects.cross(land,entry,pair),p95=entry['p95Step'],
              at=locate(*(v*100 for v in entry['worldM'])),images=[label,label+'Low',label+'High','Bed'+label]))
    shots=SAVE/'Shots'/args.views
    survey=list(csv.reader((SAVE/'Views'/(args.views+'.csv')).read_text().splitlines()))
    ensure(len({row[0] for row in survey})==len(survey),'Camera name collision')
    for name,x,y,*_ in survey:
        if name in BEACHES:
            data['shore'].append(dict(name=name,title=BEACHES[name],at=locate(x,y),images=[name]))
    ensure(len(data['shore'])==len(BEACHES),'Missing coast')
    ensure(len(data['bridges'])==14,'Missing transitions')
    data['sources']=dict(level=coast['source'],camera=args.views,survey=args.land,walks=args.buildings)
    if not args.page:
        charts()
        for src,target in [(args.land+'-courses.csv','Crossings.csv'),(args.land+'-metrics.csv','Routes.csv'),
                           (args.buildings+'.csv','Rooms.csv'),('Reach/Shore/shore.json','Shore.json'),
                           ('Views/'+args.views+'.csv','Views.csv')]:
            shutil.copyfile(SAVE/src,EVIDENCE/target)
        groundcheck.check(ROOT,shots,EVIDENCE/'Ground.json')
        images={p for name in ('towns','bridges','shore') for entry in data[name] for p in entry['images']}
        images.update('Bed'+k for k in TITLES)
        from concurrent.futures import ThreadPoolExecutor
        def transcode(tag):
            with Image.open(shots/(tag+'.png')) as raw:
                img=raw.convert('RGB')
                if not tag.startswith('Bed'):img.thumbnail((1600,900))
                img.save(OUT/(tag+'.jpg'),quality=91,subsampling=1,optimize=True)
                if tag.startswith('Bed'):
                    import cv2
                    ctrl=groundcheck.control(cv2.imread(str(shots/(tag+'.png'))))
                    cv2.imwrite(str(OUT/(tag+'Repeat.jpg')),ctrl,[cv2.IMWRITE_JPEG_QUALITY,91])
        with ThreadPoolExecutor(max_workers=5) as pool:list(pool.map(transcode,sorted(images)))
    data['samplesGround']=json.loads((EVIDENCE/'Ground.json').read_text())
    data['films']={}
    for label,name in [('Loft','drum04'),('Strike','cabin09'),('Chest','cabin12'),('Arms','cabin10'),('Dash','cabin11')]:
        src=SAVE/'Reach/Film'/(name+'.mp4')
        if not args.page:shutil.copyfile(src,OUT/(label+'.mp4'))
        data['films'][label]=json.loads(src.with_suffix('.json').read_text())
    return data


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--land',default='land20')
    parser.add_argument('--views',default='guide02')
    parser.add_argument('--buildings',default='solid18')
    parser.add_argument('--page',action='store_true')
    args=parser.parse_args()
    for directory in (OUT,EVIDENCE):directory.mkdir(exist_ok=True,parents=True)
    data=compile_data(args)
    markup=Path(__file__).with_suffix('.html').read_text().replace('/*ISLAND*/',json.dumps(data,ensure_ascii=False,separators=(',',':')))
    target=OUT.with_suffix('.html')
    temp=target.with_suffix('.tmp')
    temp.write_text(markup)
    temp.replace(target)
    print(target,len(data['bridges']),'boundaries',len(data['routes']),'crossings')


if __name__=='__main__':main()
