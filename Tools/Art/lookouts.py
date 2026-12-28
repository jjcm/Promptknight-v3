"""Build a local field guide from the live UE island, closures and chest survey.

Capture towns16, towns17 and the re-framed towns18 via overlooks.py.
The final sheet comes from a -NightSheets game session with the new plots.
"""
from collections import defaultdict
import argparse
import csv
import hashlib
import json
import math
from pathlib import Path
import re
import shutil
from statistics import median
import subprocess

from PIL import Image
from overlooks import plots,views
from film_forts import HEROES, REV, digest
from roster import ROOT

HERE=Path(__file__).resolve().parent
SAVED=ROOT/'Saved'
PROOF=ROOT/'Proof'
DEST=PROOF/'Lookouts'
ISLAND=PROOF/'Validation/Island'
REGIONS=['Tea Terraces','Snowcap Ridge','Blossom Wood','Maple Vale',
         'Saffron Dunes','Goldwind Downs','Mirror Flats','Moonlit Marsh']
POSES={4:['front','gate','high','atlas','back'],5:['front','trail','back'],6:['front','door','back']}
HOLD_FIRST={'a52_0trail','a53_0trail','a54_1back','a50_0trail','a43_0high'}


def table(p):
    with p.open() as f:
        return list(csv.DictReader(f))


def names():
    text=(ROOT/'Source/PromptsNight/NightDestinations.cpp').read_text()
    rows={}
    for col in ['Forts','Heights','Outliers','Shops']:
        part=text.split(f'{col}[]={{')[1].split('};')[0]
        rows[col]=re.findall(r'TEXT\("(.+?)"\)',part)
        assert len(rows[col])==8
    return rows


def convert(path,out):
    if out.exists() and out.stat().st_mtime_ns>path.stat().st_mtime_ns:return
    subprocess.run(['magick',path,'-alpha','off','-strip','-sampling-factor','4:4:4','-quality','91',out],check=True)
    with Image.open(out) as f:
        assert f.size==(1536,864)
        f.verify()


def export():
    DEST.mkdir(exist_ok=True,parents=True)
    plates={}
    for tag in ['towns16','towns17','towns18']:
        with (SAVED/f'Views/{tag}.csv').open() as f:
            for line in f:
                key=line.split(',',1)[0]
                shot=SAVED/f'Shots/{tag}/{key}.png'
                if key in HOLD_FIRST and tag=='towns18':continue
                if shot.is_file():plates[key]=(tag,line.strip(),shot)
    assert len(plates)==160
    original=set(views(range(40,68)))
    new=set(views(range(40,68),True))
    for key,(tag,recipe,source) in plates.items():
        assert recipe in (new if tag=='towns18' else original),recipe
        convert(source,DEST/(key+'.jpg'))
    record='tag,image,x,y,z,pitch,yaw,fov,scene\n'+''.join(tag+','+row+'\n' for tag,row,_ in plates.values())
    (ISLAND/'LookoutCameras.csv').write_text(record)
    print(len(plates),'views of 48 different locations')


def sheet():
    # This is the engine's own map texture in BGRA channel order.
    raw=SAVED/'Overview.bgra'
    side=math.isqrt(raw.stat().st_size//4)
    assert side==2048
    subprocess.run(['magick','-size',f'{side}x{side}','-depth','8','BGRA:'+str(raw),
                    '-alpha','off','-quality','94',DEST/'Lantern.webp'],check=True)


def facts(flights):
    source=ROOT/'Content/Archipelago/Lantern.pni'
    assert source.read_bytes()==(SAVED/'Reach15/Lantern.pni').read_bytes()
    terrains=list(plots())
    tall=json.loads((ISLAND/'Terraces.json').read_text())
    summary=json.loads((ISLAND/'EveryFacade.json').read_text())
    assert summary['complete_matrix'] and summary['climbs']==32*39
    assert not summary['summary']['playable']['hidden_frames']
    rolls=table(SAVED/(flights+'-flights.csv'))
    assert len(rolls)==18 and sum(int(r['first'])for r in rolls)==16384
    assert sum(int(r['flights'])for r in rolls)==16384*12
    log=(SAVED/(flights+'.log')).read_text(errors='replace')
    assert 'Night check completed OK' in log and '48 place names' in log
    shutil.copyfile(SAVED/(flights+'-flights.csv'),ISLAND/'Flights.csv')
    rolls={r['place']:r for r in rolls}
    room_data=table(SAVED/'ChestRooms.csv')
    assert len({r['room']for r in room_data})==836
    by_lot=defaultdict(list)
    for row in room_data:
        by_lot[int(row['lot'])].append(row)
    rooms={a:rows for a,rows in by_lot.items() if int(rows[0]['kind'])>=40}
    assert len(rooms)==48
    ledger=table(SAVED/'ChestStock.csv')
    count=defaultdict(int)
    by_round=defaultdict(set)
    for row in ledger:
        rid=int(row['round'])
        assert row['room'] not in by_round[rid]
        by_round[rid].add(row['room'])
        count[row['room']]+=1
    assert len(by_round)==64
    labels=names()
    notes=json.loads((HERE/'lookout_notes.json').read_text())
    actors={r['id']:r['name']for r in json.loads((ROOT/'Art/Briefs/cast.json').read_text())}
    for line in (ROOT/'Content/Wardrobe/Samples.pnt').read_text().splitlines():
        key,title,*_=line.split('\t')
        actors[key]=title
    data=[dict(id=i,name=region,sites=[]) for i,region in enumerate(REGIONS)]
    for lot,(x,y,z,r,angle,kind,edition) in enumerate(terrains):
        if kind<40:continue
        i=kind%10
        group=kind//10
        slot=0 if group==4 else 1+edition if group==5 else 3+edition
        title=labels[['Forts','Heights','Outliers','Shops'][min(slot,3)]][i]
        if group==4:
            ref=rolls[title]
            assert ref['fort']=='1' and math.dist([x,y,z],[float(ref[k])for k in 'xyz'])<.1
        spots=rooms[lot]
        assert all(int(e['kind'])==kind for e in spots)
        candidates={e['room'] for e in spots}
        frequencies=[len(candidates & picked) for picked in by_round.values()]
        px=.5+y/384000.
        py=.5-x/384000.
        atlas=f'{chr(65+math.floor(y/50000.)+4)}{4-math.floor(x/50000.)}'
        name=f'a{kind}_{edition}'
        obj=dict(title=title,slot=slot,kind=kind,edition=edition,house=spots[0]['building'],
                 x=round(px,6),y=round(py,6),grid=atlas,z=round(z*.01),
                 views=[name+v for v in POSES[group]],notes=notes[i][min(slot,3)],
                 floors=len(set(row['floor'] for row in spots)),sockets=len(spots),
                 stock=round(sum(frequencies)/len(frequencies),1),rolls=sum(1 for n in frequencies if n))
        if group!=5:
            climbing=tall['lots'][f'{kind}.{edition}']
            approach=climbing['route']
            trips=[trial for trial in summary['routes']if trial['walk']==approach['walk']]
            assert len(trips)==39
            origin=approach['origin']
            course=math.degrees(math.atan2(origin[1]-y,origin[0]-x))%360.
            side=['N','NE','E','SE','S','SW','W','NW'][math.floor((course+22.5)/45)%8]
            gate=next(r for r in table(SAVED/'Construction.csv') if r['type']=='clear' and int(r['id'])==approach['walk'])
            socket=next(j for j,s in enumerate(spots,1) if s['room']==gate['panel'])
            obj.update(room=socket,side=side,seconds=round(median(t['elapsed']for t in trips),1),
                       metres=round(median(t['travel_m']for t in trips),1),
                       gain=round((approach['balcony']-origin[-1])*.01,1))
        if group==4:
            movie=DEST/f'{kind}.mp4'
            if movie.exists():
                take=json.loads((DEST/f'{kind}.json').read_text())
                assert take['sha256']==digest(movie) and take['actor']==HEROES[i] and take['revision']==REV
                assert take['walk']==approach['walk']
                obj.update(movie=kind,actor=actors[take['actor']],frames=take['frames'],fps=take['fps'],
                           opened=take['opened'],path=take['path'])
        data[i]['sites'].append(obj)
    for biome in data:
        biome['sites'].sort(key=lambda r:r['slot'])
        assert [r['slot']for r in biome['sites']]==list(range(6))
    result=dict(districts=data,version=digest(source),views=160)
    return result

def main():
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--export',action='store_true')
    cli.add_argument('--flights',default='flysites03')
    cli.add_argument('--sheet',action='store_true')
    cli.add_argument('--prepare',action='store_true')
    cli.add_argument('--allow-partial',action='store_true')
    args=cli.parse_args()
    data=facts(args.flights)
    n=sum('movie' in site for item in data['districts']for site in item['sites'])
    print('Checked all plots and chest rolls.',n,'routes filmed')
    if args.export:export()
    if args.sheet:sheet()
    if args.prepare:return
    assert n==8 or args.allow_partial
    assert (DEST/'Lantern.webp').is_file()
    assert all((DEST/(label+'.jpg')).is_file()for d in data['districts']for s in d['sites'] for label in s['views'])
    src=(HERE/'lookouts.html').read_text()
    src=src.replace('__WORLD__',json.dumps(data,ensure_ascii=False,separators=(',',':')))
    page=PROOF/'Lookouts.html'
    page.write_text(src)
    print(page)


if __name__=='__main__':
    main()
