"""Audit the live game camera throughout each rig's victory, including its return to idle."""
import json
import argparse
import csv
from collections import defaultdict
from pathlib import Path
import math
import hashlib

ROOT=Path(__file__).resolve().parents[2]
CHECKS=('card','top','right','bottom')


def run(tag, publish):
    file=ROOT/'Saved'/(tag+'.csv')
    actors=defaultdict(list)
    with file.open() as f:
        for raw in csv.DictReader(f):
            key=raw.pop('actor')
            row={k: float(v) for k,v in raw.items()}
            assert all(math.isfinite(x) for x in row.values())
            actors[key].append(row)
    assert actors
    study={}
    notes=[]
    for key,rows in actors.items():
        assert len(rows)==4*364
        assert len(set((r['at'],r['ratio']) for r in rows))==len(rows)
        assert set(r['ratio'] for r in rows)=={round(a,4) for a in [4/3,1.6,16/9,21/9]}
        assert min(r['vertices'] for r in rows)>1000
        clear={name:min(r[name] for r in rows) for name in CHECKS}
        margins={k:round(x*100,3) for k,x in clear.items()}
        low=min(rows,key=lambda a:a['low'])
        settled=[r for r in rows if r['at']>r['gesture']+.38]
        assert settled
        rest=[r['low'] for r in settled]
        clip=min(margins.values())
        bundle=ROOT/'Content'/'Wardrobe'/(key+'.pns')
        study[key]=dict(skin=hashlib.sha256(bundle.read_bytes()).hexdigest() if bundle.exists() else None,
            poses=len(rows)//4,frames=len(rows),vertices=int(rows[0]['vertices']),
            min_margin_pct=margins,nearest_cm=min(r['near'] for r in rows),
            lowest_cm=low['low'],lowest_at=low['at'],idle_cm=[min(rest),max(rest)])
        if clip<1 or low['low']<-2. or study[key]['nearest_cm']<10:
            notes.append(key)
        print(f"{key:18} " + "  ".join(f"{v:6.2f}" for v in margins.values()) +
              f"  lowest {low['low']:5.1f} at {low['at']:4.2f} s  rest {min(rest):5.1f} to {max(rest):4.1f}")
    output=dict(skins=len(study),framed=sum(q['frames'] for q in study.values()),
          poses=sum(q['poses'] for q in study.values()),
          vertex_projections=sum(q['frames']*q['vertices'] for q in study.values()),
          ratios=['4:3','16:10','16:9','21:9'],flagged=notes,
          measurements="Per-vertex perspective bounds for the live winner animation at 60 fps. Measure every third frame for 18.2 s. Margins are fractions of the viewport in percent. Card clearance uses the right edge of the wider reward panel. Deck height is zero.",
          min_margin_pct={name:min(row['min_margin_pct'][name] for row in study.values()) for name in CHECKS},
          rig=study)
    print(output['framed'],'views',output['vertex_projections'],'vertices',len(notes),'flagged',notes)
    dest=ROOT/'Saved'/(tag+'.json')
    dest.write_text(json.dumps(output,indent=2)+'\n')
    if publish:
        assert {f.stem for f in (ROOT/'Content'/'Wardrobe').glob('*.pns')}==set(actors)
        assert not notes
        (ROOT/'Proof'/'Validation'/'Victory.json').write_bytes(dest.read_bytes())
    return output


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('tag')
    p.add_argument('--publish',action='store_true')
    args=p.parse_args()
    run(args.tag,args.publish)
