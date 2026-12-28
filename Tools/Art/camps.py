"""Space the hand-built camps by trade, without moving their doors, chests or paths."""
import argparse
import csv
import hashlib
import json
import math
from pathlib import Path
import random
import shutil
import struct
import zlib

ROOT=Path(__file__).resolve().parents[2]
SHOALS=ROOT/'Content/Archipelago'
DATA=ROOT/'Proof/Validation/Island'
FLAG=1<<22
DESIGNS={
    20:['Harvest gate','Weigh station','Tea racks','Roasting fire','Airing wheel','Carter’s halt'],
    21:['Wall tent','Mountain refuge','Freight depot','Mountain hoist','Gondola','Snow ring'],
    22:['Carp seller','Boat repair','Boatwright','Kite makers','Trap weaver','Carp mast'],
    23:['Fairground booth','Show wagon','Shadow theatre','Carousel','Clockwork heron','Wave machine'],
    24:['Silk wagon','Dune yacht','Carpet court','Pottery kiln','Spice merchant'],
    25:['Honey stall','Hay cart','Bee house','Whirligig','Travelling beekeeper'],
    26:['Assay court','Crystal hoist','Saw yard','Stone balance','Glass furnace','Split geode'],
    27:['Lily raft','Giant mushroom','Firefly nursery','Spore organ','Collecting punt','Cane glasshouse']
}


def artist(edition):
    """Low two bits preserve the original side and depth of the loot socket."""
    return (edition&(FLAG-1))>>2 if edition&FLAG else edition


def design(kind,key):
    """Match the story and palette selectors in the four C++ camp builders."""
    n=artist(key)
    if kind in (21,23):
        return int(math.modf(n*.6180339887498949)[0]*6),None,None
    if kind in (20,22):
        return n%6,n//6%4,None
    if kind in (24,25):
        lap=n//5
        return n%5,lap%4,(lap+lap//4)%2
    lap=n//6
    return n%6,(lap+n%6)%4,(lap+lap//4)%4


def distance(a,b):
    return math.hypot(a['x']-b['x'],a['y']-b['y'])


def story_map(sites,kind):
    # Run at bake time. Each layout appears floor(n/k) or ceil(n/k)
    # times. Maximise the minimum distance to a repeat while favouring
    # variety on the nearest paths, where two stalls can share a view.
    count,types=len(sites),len(DESIGNS[kind])
    neighbors=[sorted((distance(a,b),j)for j,b in enumerate(sites) if i!=j)
               for i,a in enumerate(sites)]
    pairs=sorted((d,i,j) for i,row in enumerate(neighbors)for d,j in row if j<i)
    near={tuple(sorted((i,j))) for i,row in enumerate(neighbors) for _,j in row[:2]}
    def loss(order):
        return sum((1000/(d+1))**3+10000*((j,i)in near)
                   for d,i,j in pairs if order[i]==order[j])
    rng=random.Random(981721+kind)
    rank=float('inf')
    best=[]
    start=list(range(types))
    for k in range(38):
        rng.shuffle(start)
        order=[start[j%types]for j in range(count)]
        rng.shuffle(order)
        now=loss(order)
        # Pair exchanges preserve the mix, including sparse districts.
        for _ in range(20):
            change=None
            for _,i,j in pairs:
                if order[i]==order[j]:continue
                order[i],order[j]=order[j],order[i]
                cost=loss(order)
                order[i],order[j]=order[j],order[i]
                if cost<now-1e-6:
                    now=cost
                    change=(i,j)
            if change is None:break
            i,j=change
            order[i],order[j]=order[j],order[i]
        if now<rank:
            best,rank=order,now
    return best


def arrange(lots):
    for kind in DESIGNS:
        sites=[p for p in lots if p['kind']==kind]
        if not sites:continue
        if all(p['edition']&FLAG for p in sites):continue
        assert all(0<=p['edition']<1_000_000 for p in sites)
        assignment=story_map(sites,kind)
        used=[]
        for i,(site,trade) in enumerate(zip(sites,assignment)):
            old=site['edition']
            choices=[]
            for n in range(max(1,old-192),min(1_000_000,old+193)):
                role,tint,flip=design(kind,n)
                if role!=trade or any(n==code for code,_,_,_,_ in used):continue
                # Preserve the old random brushwork whenever two neighbours
                # would not repeat it. Prefer a fresh dye for each trade.
                penalty=0.
                for code,k,c,f,other in used:
                    if tint is None or c!=tint:continue
                    gap=distance(site,other)
                    penalty+=(120/(1+gap))**2
                    if k==role:penalty+=10+(100 if f==flip else 0)
                choices.append((penalty,abs(n-old),n,tint,flip))
            _,_,key,tint,flip=min(choices)
            used.append((key,trade,tint,flip,site))
            site['edition']=FLAG | (key<<2) | (old&3)
            assert 0<key<1<<20 and design(kind,site['edition'])[0]==trade
            assert site['edition']%4==old%4


def survey(lots):
    public=[]
    stats={}
    for kind,labels in DESIGNS.items():
        sites={i:p for i,p in enumerate(lots) if p['kind']==kind}
        counts=[0]*len(labels)
        nearest_repeat=0
        same=[]
        for i,site in sites.items():
            edition=site['edition']
            role,tint,flip=design(kind,edition)
            counts[role]+=1
            close=sorted((distance(site,q),j)for j,q in sites.items()if j!=i)
            near=[(d,j) for d,j in close if design(kind,sites[j]['edition'])[0]==role]
            nearest_repeat+=bool(near and near[0]==close[0])
            if near:same.append(near[0][0])
            public.append(dict(building=f'L{i:04d}',kind=kind,edition=edition,design=labels[role],
                               variant=role+1,colour=None if tint is None else tint+1,orientation=flip,
                               nearest=f'L{close[0][1]:04d}'if close else None,
                               next_same_m=round(near[0][0],2) if near else None))
        stats[kind]=dict(counts=counts,nearest_repeat=nearest_repeat,spacing_m=round(min(same),2)if same else None)
    return public,dict(camps=len(public),designs=len({r['design']for r in public}),
                       nearest_repeat=sum(v['nearest_repeat']for v in stats.values()),
                       minimum_m=min(v['spacing_m']for v in stats.values()if v['spacing_m']),regions=stats)


def write_reports(lots,dest):
    rows,facts=survey(lots)
    dest.mkdir(parents=True,exist_ok=True)
    with (dest/'Camps.csv').open('w')as f:
        out=csv.DictWriter(f,fieldnames=list(rows[0]))
        out.writeheader()
        out.writerows(rows)
    (dest/'Camps.json').write_text(json.dumps(facts,indent=2)+'\n')
    return facts


def stage(old,dest):
    # Change the small camp seeds only. All other site metadata and all
    # landscape fields, grass, collision trunks and shrub instances stay put.
    from woodland import plant
    assert old.resolve()!=dest.resolve()
    plots=json.loads((old/'plots.json').read_text())
    original=bytearray((old/'Lantern.pni').read_bytes())
    header,n,step,count=struct.unpack_from('<4sIII',original)
    assert header==b'PNI2' and n==1025 and step==18 and len(plots)==count
    assert not any(site['edition']&FLAG for site in plots)
    _,before=survey(plots)
    arrange(plots)
    check=bytearray(original)
    for i,site in enumerate(plots):
        offset=16+i*28
        fields=struct.pack('<5fi',site['x']*100,site['y']*100,site['height']*100,
                           site['radius']*100,site['yaw'],site['kind'])
        assert original[offset:offset+24]==fields
        seed=struct.unpack_from('<i',original,offset+24)[0]
        assert site['edition']%4==seed%4
        if site['kind'] in DESIGNS:
            struct.pack_into('<i',check,offset+24,site['edition'])
        else:assert site['edition']==seed
    facts=write_reports(plots,dest)
    assert facts['nearest_repeat']==0 and facts['minimum_m']>before['minimum_m']
    assert all(max(d['counts'])-min(d['counts'])<=1 for d in facts['regions'].values())
    print('Camps',facts['camps'])
    for k in ['designs','nearest_repeat','minimum_m']:print(k,before[k],facts[k],flush=True)
    (dest/'plots.json').write_text(json.dumps(plots,indent=1))
    (dest/'Lantern.pni').write_bytes(check)
    assert check[16+28*count:]==original[16+28*count:]
    plant(dest/'Lantern.pni',dest)
    for name in ('Briar.pnf','Copse.pnf'):
        old_data=(old/name).read_bytes()
        new=(dest/name).read_bytes()
        assert new[:4]==old_data[:4] and new[8:]==old_data[8:]
        assert struct.unpack_from('<I',new,4)[0]==zlib.crc32(check)
    shutil.copyfile(old/'Palette.png',dest/'Palette.png')
    proof=dict(before=before,after=facts,source=hashlib.sha256(original).hexdigest(),
               target=hashlib.sha256(check).hexdigest(),terrain=hashlib.sha256(check[16+28*count:]).hexdigest(),
               chest_positions_preserved=True,cover_preserved=True)
    (dest/'CampSpacing.json').write_text(json.dumps(proof,indent=2)+'\n')


def publish(folder):
    proof=json.loads((folder/'CampSpacing.json').read_text())
    old=hashlib.sha256((SHOALS/'Lantern.pni').read_bytes()).hexdigest()
    assert old in {proof['source'],proof['target']},'Other landscape changes require a fresh bake'
    p=(folder/'Lantern.pni').read_bytes()
    assert hashlib.sha256(p).hexdigest()==proof['target']
    for name in ('Briar.pnf','Copse.pnf'):
        data=(folder/name).read_bytes()
        assert data[8:]==(SHOALS/name).read_bytes()[8:]
        assert struct.unpack_from('<I',data,4)[0]==zlib.crc32(p)
    for name in ('Briar.pnf','Copse.pnf','Lantern.pni'):
        tmp=SHOALS/(name+'.new')
        shutil.copyfile(folder/name,tmp)
        tmp.replace(SHOALS/name)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('folder',type=Path)
    p.add_argument('--source',type=Path)
    p.add_argument('--publish',action='store_true')
    args=p.parse_args()
    if args.source:stage(args.source,args.folder)
    if args.publish:publish(args.folder)
