"""Select real roof approaches for -NightVisit using Unreal's sprint and walking traces.

Run -NightCheck -NightTerraces -NightAllApproaches and -NightConstruction first.
Use the resulting plans with -NightRunUp and the recorded walk IDs. Plans are
numeric starting positions and an expected balcony height, never waypoints that
place the actor at the chest.
"""
from __future__ import annotations

import argparse
from collections import defaultdict
import csv
import json
from math import dist
from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[2]
SAVED = ROOT / 'Saved'
LOTS = [(k, 0) for k in range(40, 48)] + [(k, e) for k in range(60, 68) for e in range(3)]
RATES = (24, 30, 45, 60, 90, 120)


def measure(tag):
    groups = defaultdict(list)
    with (SAVED / (tag + '.csv')).open() as file:
        for row in csv.DictReader(file):
            item = {k: float(x) for k, x in row.items()}
            k = int(item['kind']), int(item['edition'])
            groups[k].append(item)
    assert sorted(groups) == LOTS
    return groups


def plans(groups):
    with (SAVED / 'ChestRooms.csv').open() as file:
        chests = {int(r['room']): tuple(float(r[c]) for c in 'xyz') for r in csv.DictReader(file)}
    targets = defaultdict(list)
    with (SAVED / 'Construction.csv').open() as file:
        for loc in csv.DictReader(file):
            if loc['type'] == 'clear' and float(loc['localZ']) > 175:
                key = int(loc['kind']), int(loc['edition'])
                targets[key].append((int(loc['id']), tuple(float(loc[c]) for c in 'xyz'), chests[int(loc['panel'])]))
    choices = {}
    for k, group in sorted(groups.items()):
        tested = defaultdict(list)
        for item in group:
            key = tuple(item[c] for c in ('x', 'y', 'z', 'yaw', 'pz'))
            tested[key].append(item)
        best = []
        for entry, attempts in tested.items():
            robust = sum(a['success'] for a in attempts) / len(attempts)
            item = next((a for a in attempts if a['success'] and a['hz']==30
                         and a['held'] and not a['sprint']), None)
            if not item or not all(item[t] for t in ('outside', 'terrace', 'back', 'eave')):
                continue
            guard = item['wall'] - item['height']
            for walk, p, chest in targets[k]:
                if abs(p[2] - entry[-1]) > 20:
                    continue
                landing = item['dx'], item['dy'], item['dz']
                # A closed chest blocks a body sweep. Allow boot room at the
                # end of the pull as well as on the very edge of the deck.
                if dist(chest, landing) < 122 or dist(chest, (item['px'], item['py'], item['pz'])) < 110:
                    continue
                run = dist(p, landing)
                score = (1-robust, abs(355 - run) + (90 if guard < 30 else 0))
                best.append((score, walk, entry, run, robust))
        assert best, k
        choices[k] = sorted(best)
    return choices


def write(label, rows):
    assert re.fullmatch('[a-z0-9_]{1,30}',label)
    folder = SAVED / 'Approaches'
    folder.mkdir(exist_ok=True)
    with (folder / (label+'.csv')).open('w') as f:
        for k, (_, walk, entry, run, robust) in rows:
            print(f'{k[0]}.{k[1]}   {label:<11} walk {walk}  last {run/100:.1f} m   {robust:.1%} of starts')
            print(walk, *entry, sep=',', file=f)


def check_edges(groups, plans):
    """Each edge is tried with both input timings, at a jog and at a sprint."""
    report = {}
    for k, trials in sorted(groups.items()):
        edges = defaultdict(list)
        for r in trials:
            edges[tuple(r[c] for c in ('x','y','z','yaw','pz'))].append(r)
        covered = 0
        outside = {}
        for key, seq in edges.items():
            keys = {(a['hz'], a['held'], a['sprint']) for a in seq}
            assert len(seq) == len(keys) == len(RATES)*4
            assert keys == {(h, r, s) for h in RATES for r in (0,1) for s in (0,1)}
            assert all((not a['grabbed'] or a['landed']) for a in seq)
            flags = {tuple(a[c] for c in ('outside','back','eave','terrace')) for a in seq}
            assert len(flags)==1
            if all(next(iter(flags))):
                outside[key] = seq
            else:
                covered += 1
        reliable = {a for a,q in outside.items() if all(r['success'] for r in q)}
        assert reliable, ('no reliable outdoor landing', k)
        route = plans[k][0]
        _,walk,entry,run,robust = route
        assert entry in reliable, ('selected route unsteady', k)
        report[f'{k[0]}.{k[1]}'] = dict(
            candidates=len(edges), filtered_out=covered,
            exterior=len(outside), reliable=len(reliable),
            sometimes=sum(any(r['success'] for r in q) and not all(r['success'] for r in q)
                          for q in outside.values()),
            blocked=sum(not any(r['success'] for r in q) for q in outside.values()),
            grabbed=sum(int(r['grabbed']) for r in trials),
            landed_on_target=sum(int(r['success']) for r in trials),
            route=dict(walk=walk, origin=list(entry[:3]), yaw=entry[3], balcony=entry[4],
                       stocked_chest_approach_m=round(run/100,2)))
    totals = {c:sum(v[c] for v in report.values()) for c in next(iter(report.values())) if c!='route'}
    return dict(
        tests_per_edge=len(RATES)*4, rates=list(RATES), buildings=len(report),
        procedure='An Unreal character starts 3.45 m in front of each nominated edge and runs straight ahead. Hold jump from the start or jump within 1.77 m, with and without sprint. The approach, near edge and landing must be open to the sky with clear camera space behind the start to count as exterior. Walls, closed windows and narrow walkways can all block a run.',
        success='Complete a pull, stand within 12 cm of the intended floor height and at least 24 cm onto the deck. Reliable means the same start passed every input and frame rate. The route field nominates a real chest to try next.',
        totals=totals, lots=report)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('tag', help='Name of the Unreal -NightTerraces result')
    cli.add_argument('label', help='First part of each plan filename')
    cli.add_argument('--publish', action='store_true', help='Verify all approach variants before saving the report')
    cli.add_argument('--kinds', nargs='+', type=int)
    cli.add_argument('--editions', action='store_true', help='Include the other two palettes')
    cli.add_argument('--choose',nargs='+',default=[],help='Kind.edition=index for individual takes')
    opts = cli.parse_args()
    groups = measure(opts.tag)
    choices = plans(groups)
    if opts.publish:
        if opts.choose or opts.kinds:
            cli.error('Publish needs every lot and automatic selection')
        report = check_edges(groups, choices)
        path = ROOT / 'Proof' / 'Validation' / 'Island' / 'Terraces.json'
        path.parent.mkdir(exist_ok=True,parents=True)
        path.write_text(json.dumps(report,indent=2,allow_nan=False)+'\n')
        print(report['totals'])
    custom = {tuple(map(int, r.split('=')[0].split('.'))): int(r.split('=')[1]) for r in opts.choose}
    routes = [(k, cases[custom.get(k, 0)]) for k, cases in choices.items()
              if (not opts.kinds or k[0] in opts.kinds) and (opts.editions or k[1] == 0)]
    for k, route in routes:
        write(f'{opts.label}_{k[0]}_{k[1]}',[(k, route)])
    write(opts.label, routes)


if __name__ == '__main__':
    main()
