"""Validate a complete -NightExercise=skipper -NightAuditLoot round.

Example from the project root
    bash Tools/ue.sh exercise -NightSandbox -NightExercise=skipper -NightAuditLoot \
        -NightSkin=sol -NightOut=solo1 -NightCache=solo1 -NightSeed=324 -NightTempo=5 \
        -NightLimit=405 -NightHz=30 -NoVSync -nullrhi >Saved/solo1.log 2>&1
    python3 Tools/check_loot.py Saved/solo1.log

Use --require-fruit to reject a run that never dropped a carried fruit.
"""
import argparse
import collections
import json
import re
from pathlib import Path

def inspect(source,require_fruit=False):
    log=source.read_text(errors='replace')
    assert all(flag in log for flag in ('-NightSandbox','-NightExercise=skipper','-NightAuditLoot'))
    assert not any(key in log.lower() for key in (
        'ensure condition failed','fatal error:', 'drop discrepancy', 'inventory slot discrepancy', 'assertion failed',
        'failed to compile material','error: failed to load'))
    [(skin,size)]=re.findall(r'Night deployed with (\w+) \((\d+) in match\)',log)
    assert int(size)==100
    assert log.count('Night champion ')==1
    assert list(map(int,re.findall(r'Night finish #(\d+)',log)))==list(range(100,1,-1))
    [(place,tags,wins,pool)]=re.findall(r'Night result #(\d+) of 100, (\d+) tags. Wins (\d+) Blender (\d+)',log)
    assert (wins,pool)==(('1','0') if place=='1' else ('0','1'))
    assert f'Trial settled {skin} rank {place} score {tags} saved {wins} blended {pool} in progress 0' in log
    drops,claims,checked={},set(),{}
    piles={}
    took=collections.Counter()
    recovered=collections.Counter()
    tiers=collections.Counter()
    fruit=collections.Counter()
    extra_fields=None
    counts=collections.defaultdict(collections.Counter)
    for row in log.splitlines():
        if 'Drop payload ' in row:
            rank,token,*cargo=row.split('Drop payload ',1)[1].split()
            k,grade,mag,spare,family=map(int,cargo)
            assert token not in drops and token not in claims,(token,row)
            drops[token]=cargo[:4]
            target=counts[int(rank)]
            if k==5:
                assert (grade,mag)==(0,-1) and spare>0 and 0<=family<=4
                assert (rank,family) not in piles.values()
                piles[token]=(rank,family)
                target['piles']+=1
                target['rounds']+=spare
            elif k in (6,7):
                assert (grade,mag,spare,family)==(0,-1,0,-1)
                target['nectar' if k==6 else 'shells']+=1
            elif 8<=k<=24:  # FNightFruit::Kind encodes region and shield in the pickup kind.
                assert (grade,mag,spare,family)==(0,-1,0,-1)
                target['fruit']+=1
                target['bounce' if k==24 else 'restorative']+=1
                fruit['bounce' if k==24 else 'shield' if k%2 else 'health']+=1
            else:
                assert 0<=k<=4 and 0<=grade<=4 and mag>=0 and spare==0 and family==-1
                tiers[grade]+=1
                target['guns']+=1
                target['rounds']+=mag+spare
        elif 'Ammo collected ' in row:
            token,kind,n,left=row.split('Ammo collected ',1)[1].split()
            assert token not in claims and int(n)>0 and int(left)>=0
            if token in drops:
                assert token in piles and int(kind)==piles[token][1]
                assert int(drops[token][3])==int(n)+int(left)
                drops[token][3]=left
                took[int(kind)]+=int(n)
        elif 'Loot collected ' in row:
            token,*cargo,flying=row.split('Loot collected ',1)[1].split()
            assert token not in claims and flying=='0',(token,row)
            if token in drops:
                assert cargo==drops[token],(token,cargo,drops[token])
                if token in piles:assert cargo[3]=='0'
                kind=int(cargo[0])
                category='fruit' if 8<=kind<=24 else {6:'nectar',7:'shells',5:'piles'}.get(kind,'guns')
                recovered[category]+=1
            claims.add(token)
        elif 'Drop checked ' in row:
            rank,guns,tonics,rounds,stacks,*extra=map(int,row.split('Drop checked ',1)[1].split())
            # Fruit and shells were added in separate versions.
            if extra_fields is None:extra_fields=len(extra)
            assert len(extra)==extra_fields<=2 and rank not in checked
            pieces,shells=(extra+[0,0])[:2]
            assert counts[rank]['bounce']<=3 and counts[rank]['restorative']<=3
            assert 0<=tonics<=3 and 0<=shells<=2
            keys=('guns','nectar','rounds','piles','fruit','shells')
            assert (guns,tonics,rounds,stacks,pieces,shells)==tuple(counts[rank][key] for key in keys)
            checked[rank]=guns+tonics+stacks+pieces+shells
    assert list(checked)==list(range(100,1,-1))
    assert sum(checked.values())==len(drops)>0
    if require_fruit:assert fruit,'No fruit in any elimination'
    return dict(seed=int(re.search(r'Night launch 1 humans on seed (\d+)',log)[1]),
        storm_speed=float(re.search(r'-NightTempo=([\d.]+)',log)[1]),
        rendered='-nullrhi' not in log,mode='Solo, automated player and 99 bots',skin=skin,place=int(place),
        eliminations=int(tags),destination='Locker' if wins=='1' else 'Blender',
        eliminations_checked=len(checked),players_carrying_loot=sum(bool(x) for x in checked.values()),
        dropped_items=len(drops),dropped_guns=sum(tiers.values()),dropped_nectar=sum(x['nectar'] for x in counts.values()),
        dropped_shells=sum(x['shells'] for x in counts.values()),
        dropped_fruit=sum(fruit.values()),fruit_by_effect=dict(health=fruit['health'],shield=fruit['shield'],bounce=fruit['bounce']),
        ammo_piles=len(piles),reserve_rounds_collected=sum(took.values()),
        dropped_rounds=sum(x['rounds'] for x in counts.values()),drops_by_gun_rarity={
            name:tiers[i] for i,name in enumerate(('common','uncommon','rare','epic','legendary'))},
        collected_from_players=dict(guns=recovered['guns'],nectar=recovered['nectar'],fruit=recovered['fruit'],
                                    shells=recovered['shells'],ammo_piles=recovered['piles']),
        total_pickups=len(claims),inventory_mismatches=0,duplicate_pickups=0,in_flight_pickups=0)

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sources',type=Path,nargs='+')
    parser.add_argument('--require-fruit',action='store_true',help='Require at least one carried fruit in death loot')
    parser.add_argument('--publish',action='store_true')
    args=parser.parse_args()
    results=[inspect(p,args.require_fruit) for p in args.sources]
    report=json.dumps(results,indent=2)
    print(report)
    if args.publish:
        output=Path(__file__).resolve().parents[1]/'Proof'/'Combat'/'Solo.json'
        output.parent.mkdir(exist_ok=True,parents=True)
        output.write_text(report+'\n')
