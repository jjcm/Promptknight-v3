"""Prepare an offline frame-pacing report from offscreen Development captures.

Run hitches.py first for the paired tests. Add one --live TAG[:METER] per
real-time run. A METER is optional. If present, it names a sidecar in the
capture root. Each row has Unix time in seconds, interval ms, cost ms, total
CPU ms and zero or more name/ms pairs. Only a boolean indicating concurrent
compiler activity is retained. Never copy raw process labels or paths.
"""
import argparse
from datetime import datetime, timezone
import json
from pathlib import Path
import re

import numpy as np

import hitches
import boarding
import party_pacing
from compare_drifts import embed, ROOT
from pacing import distribution


def sidecar(path):
    stamp, compiling = [], []
    with path.open() as f:
        for line in f:
            fields = line.split()
            if len(fields) < 4:
                raise ValueError("Malformed CPU record")
            stamp.append(float(fields[0]))
            compiling.append(any(item.partition("/")[0] in {"go", "compile", "link"}
                                 for item in fields[4:]))
    if len(stamp) < 2 or not np.isfinite(stamp).all() or np.any(np.diff(stamp) <= 0):
        raise ValueError("Expected increasing CPU timestamps")
    return np.array(stamp), np.array(compiling)


def sync(rows, log):
    """Unwrap Unreal's three-digit frame counter with one-second bookmarks."""
    starts, samples, previous = [], [], -1
    pattern = (r"^\[([0-9.:-]+)\]\[\s*(\d+)\].*?Night exercise skipper (\d+)s phase (\d+) "
               r".*? hp (\d+) gliding \d+")
    for m in re.finditer(pattern, log, re.M):
        index = (previous // 1000) * 1000 + int(m[2])
        if index <= previous:
            index += 1000
        previous = index
        if not 0 <= index < len(rows):
            continue
        t = datetime.strptime(m[1], "%Y.%m.%d-%H.%M.%S:%f").replace(tzinfo=timezone.utc).timestamp()
        starts.append(t - rows["wall_ms"][index] / 1000.)
        samples.append((index, int(m[4]), int(m[5])))
    if len(starts) < 5:
        raise ValueError("Too few clock bookmarks")
    t0 = np.median(starts)
    error = float(np.percentile(np.abs(np.asarray(starts) - t0), 95)) * 1000
    return t0, error, samples


def mark(times, dt, stamps, busy):
    # The meter reports the preceding interval. Allow a small margin around
    # the entire frame for clock alignment and the sampling period.
    if times[0] - dt[0] * .001 < stamps[0] or times[-1] > stamps[-1]:
        raise ValueError("Meter ends mid-capture")
    left = np.searchsorted(stamps, times - dt * .001 - .035)
    right = np.searchsorted(stamps, times + .095, side="right")
    prefix = np.cumsum(np.r_[0, busy])
    return prefix[right] > prefix[left]


def values(rows, index):
    dt = rows["wall_ms"][index] - rows["wall_ms"][index - 1]
    if not len(dt) or index[0] < 1 or (dt <= 0).any() or not np.isfinite(dt).all():
        raise ValueError("Incomplete timing window")
    keys = ("game", "render", "rhi", "gpu", "wait")
    return np.rec.fromarrays([dt] + [rows[k][index] for k in keys], names="ms," + ",".join(keys))


def journey(text):
    """Estimate horizontal distance on foot using four samples per second."""
    points = np.asarray([list(map(float, row.split())) for row in
                         re.findall(r"Night journey ([^\r\n]+)", text)])
    if not len(points):
        return {}
    if points.shape[1] < 9 or not np.isfinite(points).all() or np.any(np.diff(points[:, 0]) <= 0):
        raise ValueError("Invalid movement samples")
    valid = (points[:, 4] > 0) & (points[:, 8] == 0)
    adjacent = valid[1:] & valid[:-1]
    if not adjacent.any():
        return {}
    seconds = np.diff(points[:, 0])[adjacent]
    cm = np.linalg.norm(np.diff(points[:, 1:3], axis=0)[adjacent], axis=1)
    return dict(metres=round(float(cm.sum() / 100)),
                sampled_seconds=round(float(seconds.sum()), 1),
                still_seconds=round(float(seconds[cm < 2].sum()), 1))


def captures(base, spec):
    label, _, extra = spec.partition(":")
    if not all(re.fullmatch(r"[a-z0-9_]+", key) for key in spec.split(":")):
        raise ValueError("Expected capture names only")
    root = base / label
    log = (root / "measured.log").read_text(errors="replace")
    if "Night times recorded " + label not in log or any((root / "Saved/Shots").rglob("*.png")):
        raise ValueError("Interrupted capture or screenshots during test")
    setup = hitches.settings(log, True)
    setup.update(hitches.hardware(log))
    engine = root / "Saved/Logs/PromptsNight.log"
    setup["limit_fps"] = hitches.launch_rate(engine.read_text(errors="replace") if engine.is_file() else log)
    if setup["exercise"] != "skipper":
        raise ValueError("Expected solo test")
    seed, = re.findall(r"Night launch 1 humans on seed (\d+)", log)
    path = root / "Saved/QA/Timing" / (label + ".csv")
    rows = np.genfromtxt(path, names=True, delimiter=",")
    if any(not np.isfinite(rows[k]).all() for k in rows.dtype.names) or np.any(np.diff(rows["wall_ms"]) <= 0):
        raise ValueError("Broken frame clock or counters")
    phase = rows["phase"]
    index = np.flatnonzero(np.isin(phase, [3, 4]))
    if (not len(index) or (np.diff(index) != 1).any() or not (rows["active"][index] == 100).all()
            or phase[index[0]] != 3 or phase[index[-1]] != 4 or np.any(np.diff(phase[index]) < 0)):
        raise ValueError("Expected uninterrupted 100-fighter flight and battle")
    data = values(rows, index)
    info = dict(run=label, seed=int(seed), setup=setup, timing_sha256=hitches.sha(path),
                finished=bool((phase == 5).any()), total=distribution(data))
    wall = rows["wall_ms"][index]
    sec = (wall - rows["wall_ms"][index[0] - 1]) / 1000
    info["journey"] = journey(log)
    info["land"] = round(float(sec[np.argmax(phase[index] == 4)]), 3)
    t0, error, status = sync(rows, log)
    death = next((i for i, stage, hp in status if stage == 4 and not hp), None)
    if death is not None:
        n = int(np.searchsorted(index, death))
        if 0 < n < len(index):
            info.update(spectate=round(float(sec[n]), 3), player=distribution(data[:n]),
                        spectator=distribution(data[n:]))
    busy = np.zeros(len(index), dtype=bool)
    if extra:
        if error > 15:
            raise ValueError("Clocks differ by more than 15 ms")
        t, hot = sidecar(base / (extra + ".top"))
        busy = mark(t0 + wall / 1000, data.ms, t, hot)
        info.update(error_p95_ms=round(error, 2), overlapping=distribution(data[busy]),
                    remainder=distribution(data[~busy]))
    # Report one-second envelopes. Preserve each spike even for dense plots.
    ends = np.searchsorted(sec, np.arange(1, np.ceil(sec[-1]) + 1), side="right")
    series = []
    start = 0
    for end in ends:
        if start == end:
            series.append(None)
            continue
        part = data.ms[start:end]
        i = start + int(np.argmax(part))
        series.append([round(float(x), 2) for x in np.percentile(part, [50, 95, 100])]
                      + [int(busy[i]), int(rows["alive"][index[i]])])
        start = end
    return info, series


def paired(base, report):
    """Verify archived numbers against source timings before plotting."""
    event = report["window"]
    phase, start, end, _ = hitches.WINDOWS[event]
    tags = [report[side]["run"] for side in ("before", "after")]
    data = hitches.compare(base, ":".join([event, *tags]))
    if data != report:
        raise ValueError("Source data differs from paired report")
    series = {}
    for side, label in zip(("before", "after"), tags):
        folder = base / label
        trace = np.genfromtxt(folder / "Saved/QA/Timing" / (label + ".csv"), names=True, delimiter=",")
        elapsed = trace["elapsed"]
        ids = np.flatnonzero((trace["phase"] == phase) & (elapsed >= start) & (elapsed < end))
        ms = values(trace, ids).ms
        series[side] = [round(float(x), 3) for x in ms]
        if event in {"flight", "drop"}:
            series[side + "Summary"] = {key: data[side][key] for key in ("fps", "p99_ms", "over_25_ms")}
    if event == "drop":
        series["renderer"] = data["before"]["setup"]["renderer"]
    if "launcher" in data["before"]:
        event = "cache"
    return dict(key=event, seed=data["before"]["seed"], width=data["before"]["setup"]["width"],
                height=data["before"]["setup"]["height"], tick=int(np.ceil(start * 60)),
                **series)


def overlap_tests(source):
    """Validate rates and keep only the displayed metrics, never the logs."""
    if not source:
        return []
    data = json.loads(source.read_text())
    if (data['platform'] != 'Linux Shipping' or data['foreground'] != '0.7.9'
            or data['resolution'] != [1600, 900] or data['cap'] != 120 or len(data['groups']) != 3):
        raise ValueError('Unexpected concurrent player trials')

    def summary(rows, lobby=None):
        if [r['phase'] for r in rows] != ['countdown', 'drop', 'drop', 'battle', 'battle']:
            raise ValueError('Incomplete concurrent player test')
        for r in rows:
            if (type(r['n']) is not int or type(r['late']) is not int or not 0 <= r['late'] <= r['n']
                    or not 0 < r['peak'] <= r['total'] or r['n'] <= 0):
                raise ValueError('Invalid frames')
        play = rows[1:]
        frames = sum(r['n'] for r in play)
        ms = sum(r['total'] for r in play)
        out = dict(fps=frames * 1000 / ms, peak=max(r['peak'] for r in play),
                   frames=frames, late=sum(r['late'] for r in play))
        if lobby:
            samples = lobby['samples']
            elapsed = sum(r['seconds'] for r in samples)
            if elapsed * 1000 < ms + rows[0]['total']:
                raise ValueError('Short lobby measurement')
            out['idle'] = sum(r['frames'] for r in samples) / elapsed
            if not 0 < out['idle'] <= 122 or abs(lobby['lobbyFPS'] - out['idle']) > .0051:
                raise ValueError('Inconsistent lobby rate')
        return out

    groups = []
    for group in data['groups']:
        pair = sorted(group['together'], key=lambda r: r['version'])
        if [r['version'] for r in pair] != ['0.7.8', '0.7.9']:
            raise ValueError('Expected one background lobby from each release')
        groups.append([summary(group['alone'])] + [summary(r['foreground'], r) for r in pair])
    return groups


def focus_tests(source):
    if not source:
        return []
    report = json.loads(source.read_text())
    if (report["platform"] != "Linux Shipping" or report["version"] != "0.7.9"
            or report["window"] != [1600, 900]):
        raise ValueError("Expected the Linux player at 1600 × 900")
    tests = []
    for pair in report["pairs"]:
        cap = pair["cap"]
        if cap not in (120, 90, 75, 60, 45, 30):
            raise ValueError("Invalid frame cap")
        test = dict(cap=cap)
        for side in ("before", "after"):
            summary = {k: pair[side][k]["fps"] for k in
                       ("lobby", "background", "refocus", "clicked", "gliderBackground")}
            if any(type(n) not in (float, int) or not 0 < n <= cap + 2 for n in summary.values()):
                raise ValueError("Invalid frame rate")
            test[side] = summary
        tests.append(test)
    return tests


def shipping_pairs(source):
    """Embed just the frame summaries from shipping.mjs."""
    if not source:
        return []
    report = json.loads(source.read_text())
    if (report["version"] != "0.7.9" or report["platform"] != "Linux Shipping"
            or report["resolution"] != [1600, 900] or report["roster"] != 100
            or report["mapClick"] != [659, 467] or not report["pairs"]):
        raise ValueError("Expected the 0.7.9 Tea Terraces drop test")
    columns = ("n", "p99", "peak", "late", "at", "b", "total")
    pairs = []
    for pair in report["pairs"]:
        result = {}
        for side in ("cold", "warm"):
            rows = pair[side]
            if ([r["phase"] for r in rows] != ["countdown", "drop", "drop", "battle", "battle"]
                    or any(type(r[k]) not in (float, int) or r[k] < 0 for r in rows for k in columns)):
                raise ValueError("Invalid Shipping launch data")
            result[side] = [{k: row[k] for k in columns} for row in rows]
        pairs.append(result)
    return pairs


def build(base, reports, drives, lighting, lobbies, runs, destination, summary, setup, starts, party=None, guests=None, travel=None, shipping=None, focus=None, overlap=None):
    checks = [paired(base, row) for source in reports for row in json.loads(source.read_text())]
    coast = json.loads(drives.read_text())
    views = json.loads(lighting.read_text())
    tests, live = [], []
    for spec in runs:
        info, series = captures(base, spec)
        tests.append(info)
        live.append(dict(**info, seconds=series))
    if not checks or not coast or not live:
        raise ValueError("Incomplete study")
    # Pack only numeric time series and selected aggregate metrics.
    totals = dict(tests=tests)
    construction = json.loads(setup.read_text())
    original, candidate = construction["original"], construction["candidate"]
    if (not original or len(original) != len(candidate)
            or any(r["geometry"] != original[0]["geometry"] for r in original + candidate)
            or len({r["timing_sha256"] for r in original + candidate}) != 2 * len(original)):
        raise ValueError("Setup comparison needs independent, matching runs")
    board = json.loads(starts.read_text())
    if (not any(r["before"]["fighters"] == 100 for r in board)
            or boarding.compare(base, [(r["before"]["run"], r["after"]["run"]) for r in board]) != board):
        raise ValueError("Expected verified boarding comparisons")
    # Unlike the solo captures, co-op logs contain private account and match
    # data. Rebuild the numeric subset rather than serializing raw reports.
    duos = party_pacing.compare(base.parent / "LiveGame", [p.split(":") for p in party or []])
    visitors = party_pacing.compare(base.parent / "LiveGame", [p.split(":") for p in guests or []], visiting=True)
    changes = party_pacing.compare(base.parent / "LiveGame", [p.split(":") for p in travel or []], travel=True)
    tables = dict(pairs=checks, live=live, boarding=board, duos=duos, guests=visitors, travel=changes,
                  shipping=shipping_pairs(shipping), focusTests=focus_tests(focus), overlap=overlap_tests(overlap),
                  setup=dict(original=original, candidate=candidate),
                  drives=[{side: row[side] for side in ("before", "after")} for row in coast],
                  optics=views["views"]["rgb_mae_255"], views=views["views"]["count"],
                  passes=views["traces"], lobbies=json.loads(lobbies.read_text()))
    content = json.dumps(tables, separators=(",", ":"), allow_nan=False).replace("<", r"\u003c")
    template = Path(__file__).with_suffix(".html").read_text()
    html = (template.replace("BARLOW_FILE", embed(ROOT / "Content/Type/BarlowCondensed-ExtraBold.ttf", "font/ttf"))
            .replace("REEF_FILE", embed(ROOT / "Content/Type/Reef-Medium.ttf", "font/ttf"))
            .replace("REEF_BOLD_FILE", embed(ROOT / "Content/Type/Reef-Bold.ttf", "font/ttf"))
            .replace("BADGE_FILE", embed(ROOT / "Server/site/assets/Brand.png", "image/png"))
            .replace("PLAY_LOG_SOURCE", Path(__file__).with_name("read_pacing.js").read_text()
                     + Path(__file__).with_name("read_joins.js").read_text()
                     + Path(__file__).with_name("play_log.js").read_text())
            .replace("TIMING_DATA", content))
    destination.write_text(html)
    if summary:
        summary.write_text(json.dumps(totals, indent=2, allow_nan=False) + "\n")
    print(destination, len(checks), "comparisons,", len(live), "match captures")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--base", type=Path, default=hitches.BASE)
    cli.add_argument("--pairs", type=Path, nargs="+", required=True)
    cli.add_argument("--drives", type=Path, required=True)
    cli.add_argument("--lighting", type=Path, required=True)
    cli.add_argument("--setup", type=Path, required=True)
    cli.add_argument("--overlap", type=Path, help="Solo matches with and without a second player in the lobby")
    cli.add_argument("--focus", type=Path, help="Paired Linux keyboard focus measurements")
    cli.add_argument("--shipping", type=Path, help="Paired Linux player runs from shipping.mjs")
    cli.add_argument("--boarding", type=Path, required=True)
    cli.add_argument("--duo", action="append", help="Earlier:revised private relay capture tags for a Mac host")
    cli.add_argument("--guest-travel", action="append", help="Deferred:incremental cleanup tags for a Mac guest")
    cli.add_argument("--guest", action="append", help="Immediate:staged private relay capture tags for a Mac guest")
    cli.add_argument("--lobbies", type=Path, required=True)
    cli.add_argument("--live", action="append", required=True)
    cli.add_argument("--out", type=Path, default=ROOT / "Proof/FramePacing.html")
    cli.add_argument("--summary", type=Path)
    opts = cli.parse_args()
    build(opts.base, opts.pairs, opts.drives, opts.lighting, opts.lobbies, opts.live, opts.out, opts.summary, opts.setup, opts.boarding, opts.duo, opts.guest, opts.guest_travel, opts.shipping, opts.focus, opts.overlap)
