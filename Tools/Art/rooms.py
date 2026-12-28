"""Publish the checked room positions, floor plans and real server draws in one offline viewer."""
from collections import defaultdict
from pathlib import Path
import argparse
import csv
import hashlib
import json
import re
import shutil

import numpy as np
from scipy.spatial.transform import Rotation
from scipy.spatial import cKDTree

from camps import DESIGNS,design,FLAG
from lookouts import names as destinations
from island import ROOT, HALF, CAPTIONS, PLACES, SAVE, EVIDENCE

BUILDINGS={0:'Tea mill',1:'Lodge',2:'Carp house',3:'Cooperage',4:'Riad',5:'Barn',
           6:'Tide house',7:'Mooncap',8:'Pearl Keep',9:'Sun Citadel'}
for k,(name,_) in enumerate(CAPTIONS[:8]):
    BUILDINGS[30+k]=name.removeprefix('The ').capitalize()
for k in range(8):
    BUILDINGS[20+k]=PLACES[k]+' camp'

LEVELS=['Ground','First floor','Second floor','Third floor','Fourth floor']
PARTS=['Timber','Masonry','Glass','Roof','Floor','Stairs','Furnishing']
CORNERS=np.array([[1 if j&(1<<i) else -1 for i in range(3)] for j in range(8)])
EDGES=np.array([[a,b]for a in range(8) for b in range(a) if (a^b) in (1,2,4)])


def load(p):
    with p.open() as f:yield from csv.DictReader(f)


def point(row,keys='x y z'):
    return np.array([float(row[k]) for k in keys.split()])


def check(ok,message):
    if not ok:raise ValueError(message)


def slice_at(box,h):
    # Slice each actual oriented collision volume, including tilted stairs.
    # A horizontal section is a convex polygon with up to six vertices.
    z=box[:,2]-h
    inside=z>0
    chosen=EDGES[inside[EDGES[:,0]]!=inside[EDGES[:,1]]]
    if not chosen.size:return
    i,j=chosen.T
    w=(z[i]/(z[i]-z[j]))[:,None]
    pts=np.unique(np.round(box[i,:2]*(1.-w)+box[j,:2]*w).astype(int),axis=0)
    if len(pts)<3:return
    u,v=(pts-pts.mean(axis=0)).T
    order=np.argsort(np.arctan2(v,u))
    return pts[order].ravel().tolist()


def traces(land):
    all_boxes=[]
    panels={}
    rooms={}
    lots={}
    shops={}
    for row in load(SAVE/(land+'-solids.csv')):
        i,p=int(row['index']),int(row['panel'])
        kind=row['kind']
        if kind=='block' and p>=0:
            all_boxes.append((p,point(row),point(row,'ax ay az'),point(row,'bx by bz w')))
        elif kind=='panel':panels[i]=(p,int(float(row['ax'])))
        elif kind=='room':rooms[i]=(p,point(row))
        elif kind=='door':shops[i]=point(row)
        elif kind=='lot':lots[i]=(p,point(row),float(row['ax']),int(float(row['ay'])))
    ids,locations,size,quats=map(np.asarray,zip(*all_boxes))
    trees=cKDTree(locations[:,:2])
    rotations=Rotation.from_quat(quats).as_matrix()
    cube=locations[:,None]+(CORNERS[None]*size[:,None])@rotations.transpose((0,2,1))
    low=cube[:,:,2].min(1)
    high=cube[:,:,2].max(1)
    def sections(anchor,diameter,h):
        out=[]
        for j in sorted(trees.query_ball_point(anchor[:2],diameter+320.)):
            panel=int(ids[j])
            typ,hp=panels[panel]
            if typ==3:continue
            # Floors meet the sole, furnishings the shin and walls the waist.
            cut=h-8. if typ==4 else h+36. if typ in (5,6)else h+85.
            if not low[j]<=cut<high[j]:
                if typ not in (5,6) or low[j]>h+135. or high[j]<h+10.:continue
                cut=(max(h,low[j])+min(high[j],h+135.))*.5
            if np.linalg.norm(locations[j,:2]-anchor[:2])>diameter+min(305.,np.linalg.norm(size[j,:2])):continue
            shape=slice_at(cube[j]-anchor,cut-anchor[2])
            if shape:out.append([typ,panel,hp,*shape])
        out.sort(key=lambda q:({4:0,5:1,6:2}.get(q[0],3),q[1]))
        return out
    return lots,shops,rooms,sections


def compile_data(land,falls,buildings,audit=None):
    labels=destinations()
    report=(SAVE/((audit or falls)+'.log')).read_text()
    total=re.search(r'Chest fall\. (\d+) trials, (\d+) drops, (\d+) sideways moves, (\d+) route probes, (\d+) opened, (\d+) items taken, 0 issues',report)
    census=re.search(r'Chest audit draw\. (\d+) seeds, digest ([0-9a-f]+) on island ([0-9a-f]+)\. ([\d.]+)% of rooms change',report)
    guarantee=re.search(r'Chest guarantees\. (\d+) buildings, (\d+) single rooms, (\d+) optional outdoor locations',report)
    check(total and census and guarantee and 'faults in' in report and '0 faults in' in report,'Complete the server chest audit first')
    tests,drops,shifted,probes,opened,prizes=map(int,total.groups())
    check(opened==tests and prizes==opened*2,'Missing supplies')
    lots,shops,real,sections=traces(land)
    cards=list(load(SAVE/'ChestRooms.csv'))
    records=list(load(SAVE/(falls+'.csv')))
    check(len(cards)==len(real) and tests==len(records),'Mismatched counts')
    checked={int(r['panel']) for r in load(SAVE/(buildings+'.csv')) if r['type']=='clear'}
    check(checked==set(real),'Not every room has a verified entrance')
    approaches=defaultdict(lambda:defaultdict(list))
    for r in load(SAVE/'ChestPaths.csv'):
        path=approaches[int(r['room'])][int(r['path'])]
        check(len(path)==int(r['step']),'Path order')
        path.append(point(r))
    seq=defaultdict(dict)
    for r in records:
        check(int(r['ok']) and int(r['items_taken'])==2,'Unrecovered loot')
        seq[int(r['room'])][int(r['sequence'])]=r
    layouts=defaultdict(list)
    for r in load(SAVE/'ChestStock.csv'):
        layouts[int(r['seed'])].append(int(r['room']))
    damage=re.search(r'HammerWallDamage\s*=\s*(\d+)',(ROOT/'Source/PromptsNight/NightRules.h').read_text())
    check(damage,'No hammer value')
    names=defaultdict(int)
    rate={}
    fewest={}
    for r in load(SAVE/'ChestAudit.csv'):
        if r['scope']=='room':rate[int(r['name'])]=float(r['stocked_percent'])
        if r['scope']=='building':fewest[r['name']]=int(r['fewest'])
        if r['scope']=='island':
            extent=[int(r['fewest']),float(r['average']),int(r['most'])]
    groups=defaultdict(list)
    output={}
    houses=[]
    for i,row in enumerate(cards):
        check(i==int(row['room']) and int(row['paths'])==len(approaches[i]),'Missing walk')
        check(int(row['support'])==real[i][0] and np.linalg.norm(point(row)-real[i][1])<.02,'Old surface '+str(i))
        check(set(seq[i])==({0} if real[i][0]<0 else {0,1,2}),'Missing fall case')
        groups[row['building']].append(i)
    # Wayside scenes are placed after lots. Only the stocked scenes append
    # a socket. Match those in construction order and verify each camera
    # stands by the corresponding chest before using a name.
    ways=re.findall(r'Wayside\. ([^\n]+?) in [^,\n]+, with a socket\. Camera (-?\d+), (-?\d+),',
                    (SAVE/(land+'.log')).read_text())
    roadside=[int(c['room']) for c in cards if int(c['lot'])<0]
    # The landscape twin check assembles the same island twice. Both
    # batches must agree before a single set can label the room survey.
    if roadside and len(ways)==2*len(roadside):
        check(ways[:len(roadside)]==ways[len(roadside):], 'Inconsistent wayside scenes')
        ways=ways[:len(roadside)]
    check(len(roadside)==len(ways),'Missing wayside scene')
    locations={}
    for i,(caption,x,y) in zip(roadside,ways):
        check(np.linalg.norm(real[i][1][:2]-np.array([float(x),float(y)]))<=2000.,'Mismatched scene')
        locations[i]=caption.removesuffix(' again')
    for name,ids in groups.items():
        first=cards[ids[0]]
        if name.startswith('W'):
            kind,center,radius,edition=-1,real[ids[0]][1],970.,0
        else:
            kind,center,radius,edition=lots[int(first['lot'])]
        check(kind==int(first['kind']),'Lot changed')
        title=BUILDINGS.get(kind,'Shop')
        if name.startswith('W'):
            title=locations[ids[0]]
        elif name.startswith('S'):
            title='Shop'
            center=shops[int(name[1:])]
            radius=665.
        elif 40<=kind<48:
            title=labels['Forts'][kind%10]
        elif 50<=kind<58:
            title=labels['Outliers' if edition else 'Heights'][kind%10]
        elif 60<=kind<68:
            title=labels['Shops'][kind%10]
        elif kind in DESIGNS:
            title=DESIGNS[kind][design(kind,edition)[0]]
        elif 10<=kind<20:
            title=PLACES[kind-10]
        label=(title,first['area'])
        names[label]+=1
        required=bool(int(first['guaranteed']))
        check(all(int(cards[i]['guaranteed'])==required for i in ids),'Mixed chest rule '+name)
        if required:
            units=defaultdict(list)
            for i in ids:units[cards[i]['wing']].append(i)
            check('' not in units or len(units)==1,'Unnamed house in '+name)
            for wing,family in units.items():
                code=name+'.'+wing if wing else name
                check(fewest[code]>=1 and all(set(family).intersection(draw) for draw in layouts.values()),'Empty building '+code)
                if len(family)==1:check(rate[family[0]]==100,'Missing permanent chest')
                houses.append(family)
        info=dict(title=title,area=first['area'],guaranteed=required,number=names[label],kind=kind,id=name,edition=edition,
                  x=round(center[0]),y=round(center[1]),floors=[],rooms=[])
        health={}
        for floor in sorted({int(cards[i]['floor'])for i in ids}):
            at=next(i for i in ids if int(cards[i]['floor'])==floor)
            shape=sections(center,radius,real[at][1][2])
            health.update({p[1]:p[2]for p in shape})
            info['floors'].append(dict(f=floor,level=round(real[at][1][2]-center[2]),shape=shape))
        # Keep the same scale on every floor. Frame the measured building
        # instead of the larger circle reserved for the whole lot.
        def fit(x,y,*unused):return max(abs(x),abs(y)*.76)
        span=max((fit(x,y)for level in info['floors'] for b in level['shape']
                  for x,y in zip(b[3::2],b[4::2])),default=0.)
        def local(v):return np.rint(v-center).astype(int).tolist()
        for i in ids:
            pos=real[i][1]
            lines=[[local(p) for p in points]for points in approaches[i].values()]
            span=max(span,fit(*local(pos)),max((fit(*p) for line in lines for p in line[1:]),default=0.))
            at=cards[i]
            room=dict(id=i,rate=rate[i],wing=at['wing'],pos=local(pos),floor=int(at['floor']),yaw=float(at['yaw']),
                      slab=int(at['support']),ways=lines)
            if 1 in seq[i]:
                row=seq[i][1]
                landed=point(row)-np.array([0.,0.,1.])
                span=max(span,fit(*local(landed)))
                room.update(land=local(landed),drop=float(row['fall_cm']),shift=float(row['shift_cm']),
                            hp=health.get(room['slab'],0))
            info['rooms'].append(room)
        # Ignore the first outdoor waypoint when fitting the walls to the page.
        info.update(span=round(span+28.))
        output[name]=info
    for q in output.values():
        if names[q['title'],q['area']]==1:q['number']=0
    check(len(layouts)==64 and all(len(set(d))==len(d) and set(d)<=checked for d in layouts.values()),'Invalid draws')
    check(sum(len(ids)for ids in groups.values())==len(cards) and len(records)==len(cards)+drops,'Incomplete census')
    camps=[q for q in output.values() if q['kind']in DESIGNS]
    for q in camps:
        nearby=[b for b in camps if b['kind']==q['kind'] and b['id']!=q['id']]
        dist=lambda b:(b['x']-q['x'])**2+(b['y']-q['y'])**2
        if nearby and q['edition']&FLAG:
            check(min(nearby,key=dist)['title']!=q['title'],'Nearby repeated camp')
    check([len(houses),sum(len(h)==1 for h in houses),len(cards)-sum(map(len,houses))]==list(map(int,guarantee.groups())),'Guarantees disagree with the match')
    return dict(houses=len(houses),camps=len(camps),designs=len({q['title']for q in camps}),buildings=output,rounds=[dict(seed=s,rooms=sorted(v))for s,v in layouts.items()],extent=extent,
                count=len(cards),seeds=int(census[1]),change=float(census[4]),trials=tests,drops=drops,shifted=shifted,probes=probes,
                items=prizes,levels=LEVELS,parts=PARTS,damage=int(damage[1]),half=100*HALF,stamp=census[3],fingerprint=census[2])

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('land')
    p.add_argument('falls')
    p.add_argument('buildings')
    p.add_argument('--preview',action='store_true')
    p.add_argument('--audit-log',help='Log tag when the UE console log differs from the CSV stem')
    args=p.parse_args()
    data=compile_data(args.land,args.falls,args.buildings,args.audit_log)
    report=EVIDENCE if not args.preview else SAVE/'QA/Rooms'
    report.mkdir(exist_ok=True,parents=True)
    files=[SAVE/(args.falls+'.csv'),SAVE/'ChestStock.csv',SAVE/'ChestAudit.csv',SAVE/'ChestRooms.csv',SAVE/'ChestPaths.csv']
    data['sources']={}
    for i,f in enumerate(files):
        dest=report/('ChestFall.csv' if i==0 else f.name)
        shutil.copyfile(f,dest)
        data['sources'][dest.name]=hashlib.sha256(dest.read_bytes()).hexdigest()
    src=Path(__file__).with_suffix('.html').read_text()
    body=json.dumps(data,ensure_ascii=False,separators=(',',':'),allow_nan=False)
    page=src.replace('/*ROOMS*/',body.replace('</','<\\/'))
    target=ROOT/'Proof/Rooms.html' if not args.preview else report/'Rooms.html'
    if args.preview:page=page.replace('<head>','<head><base href="'+(ROOT/'Proof').as_uri()+'/">')
    temp=target.with_suffix('.tmp')
    temp.write_text(page)
    temp.replace(target)
    info={k:v for k,v in data.items() if k not in ('buildings','rounds','levels','parts')}
    info.update(buildings=len(data['buildings']),rounds=len(data['rounds']))
    (report/'Chests.json').write_text(json.dumps(info,indent=2)+'\n')
    print(target,info['buildings'],data['trials'],len(page))


if __name__=='__main__':main()
