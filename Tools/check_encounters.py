"""Validate completed standalone NightBossRound logs, including the contestant loot ledger."""
import argparse
import json
import re
from pathlib import Path

import check_loot


def encounters(log, seed):
    [(draw_seed, roster, relays)] = re.findall(
        r'Hunt seed=(\d+) roster=([\d,]+) relays=([\d,]+)', log)
    bosses = list(map(int, roster.split(',')))
    sites = list(map(int, relays.split(',')))
    assert int(draw_seed) == seed
    assert len(bosses) == len(set(bosses)) == 3 and set(bosses) <= set(range(1, 6))
    assert len(sites) == len(set(sites)) == 2 and set(sites) <= set(range(8))
    events = re.findall(r'Hunt (online|landed) (\d+)([^\r\n]*)', log)
    assert len(events) == 4
    stations = {}
    for event, who, detail in events:
        assert who in ('6', '7')
        if event == 'online':
            assert who not in stations and detail.endswith(' stage 2')
            stations[who] = detail.removesuffix(' stage 2').strip()
        else:
            assert len(stations) == 2 and who in stations
    assert sorted(who for kind, who, _ in events if kind == 'landed') == ['6', '7']
    assert len(set(stations.values())) == 2
    fields = re.findall(
        r'Hunt field (\d+) shots=(\d+) damage=(\d+) taken=(\d+) tags=(\d+) hp=(\d+)', log)
    assert sorted(int(row[0]) for row in fields) == sorted(bosses + [6, 7])
    data = [dict(zip(('id', 'shots', 'damage', 'taken', 'eliminations', 'hp'), map(int, row)))
            for row in fields]
    return dict(sites=sites, stations=stations, guardians=data)


def inspect(path):
    summary = check_loot.inspect(path)
    log = path.read_text(errors='replace')
    summary.update(encounters(log, summary['seed']))
    return summary


if __name__ == '__main__':
    if not __debug__:
        raise SystemExit('Run without -O to enable the audit checks.')
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sources', type=Path, nargs='+')
    print(json.dumps([inspect(path) for path in parser.parse_args().sources], indent=2))
