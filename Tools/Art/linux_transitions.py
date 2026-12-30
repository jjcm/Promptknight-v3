"""Bound the longest frame ending in the first 100 ms of a Linux drop or battle."""

import argparse
import json
import math
from pathlib import Path
from statistics import median


def bounds(window):
    """Use whole microseconds, as recorded by FNightPacing. Zero means no lower bound."""
    peak = round(window['peak'] * 1000)
    end = round((window['at'] - window['a']) * 1_000_000)
    span = round((window['b'] - window['a']) * 1_000_000)
    # 'at' and 'a' are each rounded to 0.1 ms. A peak straddling the
    # cutoff can neither establish a lower bound nor be ruled out.
    if peak <= 0 or end < peak - 100 or end > span or span < 100_100:
        raise ValueError('Invalid peak or phase interval')
    low = peak if end + 100 <= 100_000 else 0
    high = peak
    count = window['n']
    if type(count) is not int or count <= 0:
        raise ValueError('Missing frames')
    for key, threshold in [('slow', 25_000), ('late', 50_000), ('stall', 100_000)]:
        over = window[key]
        if type(over) is not int or not 0 <= over <= count or bool(over) != (peak > threshold):
            raise ValueError(f'Inconsistent {key} count')
        count = over
        # If the only frame above the threshold ended later, every
        # frame in the opening interval is at or below that threshold.
        if end - 100 > 100_000 and over == 1:
            high = min(high, threshold)
    return low, high, end


def transitions(run):
    if [w['phase'] for w in run] != ['countdown', 'drop', 'drop', 'battle', 'battle']:
        raise ValueError('Expected the complete five-window route')
    if any(a['b'] != b['a'] for a, b in zip(run, run[1:])):
        raise ValueError('Discontinuous run')
    results = {}
    for w in run:
        if not all(math.isfinite(w[k]) for k in ('a', 'b', 'at', 'peak', 'total')):
            raise ValueError('Non-finite timing')
        if abs((w['b'] - w['a']) * 1000 - w['total']) > .1 + .0005 * w['n']:
            raise ValueError('Frame total disagrees with interval')
        results.setdefault(w['phase'], bounds(w))
    return results


def compare(paths):
    rows = {'drop': [], 'battle': []}
    version = None
    seen = set()
    for path in paths:
        report = json.loads(path.read_text())
        if (report['platform'] != 'Linux Shipping' or report['location'] != 'Tea Terraces'
                or report['resolution'] != [1600, 900] or report['mapClick'] != [659, 467]
                or report['roster'] != 100 or report['combatSeconds'] != 30 or not report['pairs']):
            raise ValueError(f'Unexpected test setup in {path}')
        if version is not None and report['version'] != version:
            raise ValueError('Compare one game version at a time')
        version = report['version']
        for index, pair in enumerate(report['pairs'], 1):
            for key in ('cold', 'warm'):
                run = json.dumps(pair[key], sort_keys=True)
                if run in seen:
                    raise ValueError(f'Repeated run in {path}')
                seen.add(run)
            cold, warm = transitions(pair['cold']), transitions(pair['warm'])
            for phase in rows:
                low, _, end = cold[phase]
                _, high, _ = warm[phase]
                rows[phase].append((f'{path.stem}/{index}', low, high, end))
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('reports', nargs='+', type=Path, help='JSON reports from shipping.mjs')
    try:
        rows = compare(parser.parse_args().reports)
    except (OSError, ValueError, TypeError, KeyError, OverflowError) as exc:
        parser.error(str(exc))
    for phase, pairs in rows.items():
        print(f'{phase} | first 100 ms | all times in ms')
        print('pair                 cold peak start–end   cold min   warm max   gap min')
        gaps = []
        for name, low, high, end in pairs:
            interval = f'{(end-low)/1000:.3f}–{end/1000:.3f}' if low else 'unknown'
            gap = low - high
            gaps.append(gap)
            print(f'{name:20} {interval:>19} {low/1000:10.3f} {high/1000:10.3f} {gap/1000:9.3f}')
        print(f'Cold peak demonstrably longer in {sum(g > 0 for g in gaps)}/{len(gaps)} pairs.'
              f' Median paired difference at least {median(gaps)/1000:.4f} ms.\n')


if __name__ == '__main__':
    main()
