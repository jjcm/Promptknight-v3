"""Summarize paired NightTiming runs. Each row is a wall-clock sample from the editor."""
from argparse import ArgumentParser
from pathlib import Path
import json

import numpy as np

base = Path(__file__).resolve().parents[2]
p = ArgumentParser()
p.add_argument("trials", nargs="+", help="in order, 'shared=tag' or 'dedicated=tag'")
p.add_argument("--out", type=Path, required=True)
args = p.parse_args()


def stats(times):
    cuts = [10, 50, 90, 95, 99, 100]
    return {
        "frames": int(times.size),
        "ms": {f"p{n}": round(float(np.percentile(times, n)), 3) for n in cuts},
        "over_60hz_budget": int(np.count_nonzero(times > 1000 / 60)),
        "over_30hz_budget": int(np.count_nonzero(times > 1000 / 30)),
    }


groups = {"shared": [], "dedicated": []}
rows = []
for trial in args.trials:
    mode, name = trial.split("=")
    data = np.genfromtxt(base / "Saved/QA/Timing" / (name + ".csv"), delimiter=",", names=True)
    battle = (data["phase"] == 4) & (data["active"] == 100)
    opening = battle & (data["alive"] >= 91)
    times = np.diff(data["wall_ms"], prepend=np.nan)
    first = times[opening]
    assert len(first) > 360 and np.all(first > 0)
    assert data["alive"][opening].max() == 100 and data["alive"][opening].min() == 91
    assert np.median(data["gpu"][opening]) > 0
    groups[mode].append(first)
    rows.append(dict(run=name, mode=mode, opening=stats(first),
                     first_20_seconds=stats(times[battle & (data["elapsed"] <= 20)])))
total = {k: stats(np.concatenate(v)) for k, v in groups.items()}
result = dict(
    scene="Solo, seed 8179, 99 bots and one scripted player, 60 simulated steps per second",
    host="Mac, M2 Ultra, Unreal Editor 5.9, 1600x900 offscreen, VSync disabled",
    sample="Consecutive wall-clock intervals at the start of combat with 91–100 alive. Includes stalls. Does not measure desktop presentation latency.",
    change="Same game logic and seed. Shared uses UE workers. Dedicated uses the game's pose workers.",
    trials=rows, pooled_opening=total,
)
args.out.parent.mkdir(parents=True, exist_ok=True)
args.out.write_text(json.dumps(result, indent=2, ensure_ascii=False) + "\n")
print(total)
