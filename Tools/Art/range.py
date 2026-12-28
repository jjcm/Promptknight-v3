"""Publish shot-by-shot comparisons from an isolated Unreal authority."""
from measure import ROOT, REPORTS, digest
import csv, argparse, json
from collections import Counter


def verify(tag,publish=False):
    log=ROOT/'Saved'/(tag+'.log')
    source=log.with_suffix('.csv')
    assert 'Range checks passed' in log.read_text(errors='replace')
    with source.open() as f:
        rows=list(csv.DictReader(f))
    with (REPORTS/'Balance.csv').open() as f:
        balance={r['skin']:r for r in list(csv.DictReader(f))[:-5]}
    cast=list(dict.fromkeys(x['skin'] for x in rows))
    if publish:assert set(cast)==set(balance)
    assert cast
    for actor in cast:
        events=[x for x in rows if x['skin']==actor]
        shots=[e for e in events if e['test']!='storm']
        shooters=set(e.get('shooter','sol') for e in shots)
        if publish:assert shooters==set(cast)
        assert shooters=={'sol'} or shooters==set(cast)
        assert len(events)==18*len(shooters)+1 and len(events)==len(shots)+1
        for source_skin in shooters:
            group=[r for r in shots if r.get('shooter','sol')==source_skin]
            assert len(set((v['test'],v['gun'],v['high']) for v in group))==18
            assert Counter(e['test'] for e in group)==dict(close=10,blocked=2,far=2,miss=2,bot=2)
        for r in events:
            assert r['passed']=='1',r
            n=lambda k:int(r[k])
            assert n('body')+n('critical')+n('miss')==n('pellets')
            assert n('health')+n('shield')==n('expected')
            if r['test']=='storm':
                assert n('spent')==n('shield')==0 and n('health')==7
                continue
            assert n('spent')==1 and n('pellets')==(8 if r['gun']=='Shotgun' else 1)
            assert n('shield')==min(n('expected'),50)
            if r['test'] in ('miss','blocked'):assert n('expected')==0
            if r['test']=='close' and r['gun']=='Sniper':
                assert n('high')==n('critical') and n('body')+n('critical')==1
                z='crit_mult' if n('high') else 'body_mult'
                if actor in balance:assert abs(float(r['expected_float'])-96.*float(balance[actor][z]))<.00009
    summary=dict(skins=len(cast),shooters=len(shooters),pairings=len(cast)*len(shooters),events=len(rows),table=digest(source),
        method='A test world on the Unreal authority. Fire a fresh weapon once at a walking or running target. Predict each impact separately with the same spread seed, muzzle and posed target surface. Recompute the expected multiplier, range and bot factor separately. Compare with observed ammo spent, damage taken and shield loss after the real attack. Use a 500 health fixture to measure damage above a normal player’s remaining health without ending the test. Each target also takes an unscaled seven point storm tick.',
        coverage='Close range uses all five weapons, aimed near the middle of an exposed zone. Spread or parallax can carry a pellet elsewhere. The far, cover and deliberate miss tests use the sniper. The bot test uses the pistol. The collision mesh itself is tested separately against a depth rasterizer.',
        mixed_pellet_shots=sum(int(r['body'])>0 and int(r['critical'])>0 for r in rows),
        interrupted=sum(r['test']=='blocked' for r in rows),mismatches=0,
        **{k:sum(int(r[k]) for r in rows) for k in ('spent','pellets','body','critical','miss')})
    print({k:v for k,v in summary.items() if isinstance(v,int)})
    if publish:
        (REPORTS/'Range.csv').write_bytes(source.read_bytes())
        (REPORTS/'Range.json').write_text(json.dumps(summary,indent=2,ensure_ascii=False)+'\n')

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('tag')
    p.add_argument('--publish',action='store_true')
    verify(**vars(p.parse_args()))
