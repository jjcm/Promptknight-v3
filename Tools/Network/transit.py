"""Summarize three completed --transit runs. Exports no log or account data."""
import argparse
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def record(name, delay):
    receipt = ROOT / 'Saved/Tests/Salvage' / name / 'audit.json'
    data = json.loads(receipt.read_bytes())
    if not (data['transport'] == 'loopback' and data['render_guest'] and data['lag_ms'] == delay and
            data['loss_percent'] == (2 if delay else 0) and data['lag_variance_ms'] == (15 if delay else 0)):
        raise ValueError('Wrong network profile in ' + name)
    result = dict(lag_ms=delay, variance_ms=data['lag_variance_ms'], loss_percent=data['loss_percent'])
    for side in ('host', 'guest'):
        stats = data[side]
        frame = stats['displayed']
        contact = stats['contact']
        checks = [stats[k] == 1 for k in ('door', 'chest', 'cable')] + [
            stats['speed'] >= 1900, stats['train'] > stats['landed'] > 0,
            frame['frames'] >= 118, frame['misses'] == stats['misses'] == 0,
            frame['grabbed'] == 1, max(frame['drift'], frame['shown']) <= 30,
            frame['hitches'] == (2 if delay == 135 and side == 'guest' else 0),
            frame['step'] <= 8, stats['loot'] <= 3,
            contact['stopped'] >= 12, contact['raised'] >= 12,
            65 <= contact['closest'] <= 98, contact['separate'] >= 146]
        if not all(checks):
            raise ValueError(f'{name} {side} failed')
        result[side] = dict(door_open=True, rode_zipline=True, train_speed_mps=round(stats['speed']/100, 2),
                            post_tick_frames=int(frame['frames']), detached_frames=int(frame['misses']),
                            induced_hitches=int(frame['hitches']), peak_interval_ms=round(frame['interval']*1000, 2),
                            max_capsule_drift_cm=frame['drift'], max_model_drift_xy_cm=frame['shown'],
                            max_capsule_step_cm=frame['step'], max_chest_drift_cm=stats['loot'],
                            closed_contact_frames=int(contact['stopped']), equipped_loot=True,
                            on_chest_frames=int(contact['raised']), stepped_off=True)
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('clear')
    parser.add_argument('medium')
    parser.add_argument('high')
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    rows = [record(name, delay) for name, delay in zip((args.clear, args.medium, args.high), (0,55,135))]
    report = dict(
        level='Lantern Shoals, seed 1324, Unreal Engine 5.9, Mac listen host and Metal guest.',
        route='The host moves both players to each starting point. The guest opens a workshop shutter, takes the cable to the station, rides a coach, walks into its closed chest, opens it, picks up the weapon, then steps onto and off the open case.',
        sample='Guest inputs use normal networked gameplay. Thirty bots are paused. Lag and jitter are configured one-way delays. Loss is a percentage. No Internet relay was used.',
        timing='The standing interval begins after the train exceeds 3.95 m/s. The high-lag guest adds stalls of 144 and 187 ms. Screenshots can induce additional stalls.',
        metric='Drift is measured after actor ticks relative to the nominal standing mark in the coach frame. The vertical capsule accounts for track pitch. Step is movement between adjacent samples during standing. Deliberate walking is assessed separately.',
        runs=rows)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(report, indent=2, allow_nan=False)+'\n')
    for row in rows:
        print(row['lag_ms'], row['guest']['post_tick_frames'], row['guest']['max_capsule_step_cm'])
