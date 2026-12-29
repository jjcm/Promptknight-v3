"""Compare private co-op starts, from matchmaking through the drop.

Use the rendered Mac host, a Linux guest and the --timing --insights --wide
--medic --report options. Export Unreal Insights timers.csv, threads.csv and
game.csv (TimingEvents, GameThread, seconds 12 to 35) in client directory 0.
Use --guest to reverse roles, exporting client 1 instead. Its baseline
adds --immediate-sites to the same build. For --guest-travel export the
entire first 35 s to cover matchmaking, add --keep-lobby-bodies to the
control run and use the same frame cap on both. Only fixed labels, numbers
and file digests leave the private QA directory.
"""
import argparse
import csv
from datetime import datetime
from hashlib import sha256
import json
from pathlib import Path
import re

import numpy as np

ROOT = Path(__file__).resolve().parents[2]


def require(test, reason):
    if not test:
        raise ValueError(reason)


def frame_times(directory, cleanup=None):
    def ids(file, label):
        with (directory / file).open(encoding="utf-8-sig", newline="") as f:
            return [int(row["Id"]) for row in csv.DictReader(f) if row["Name"] == label]
    threads = ids("threads.csv", "GameThread")
    timers = ids("timers.csv", "FEngineLoop::Tick")
    require(len(threads) == 1 and timers, "Missing game thread or outer timer")
    t, i, start, end, depth = np.loadtxt(directory / "game.csv", skiprows=1, delimiter=",", unpack=True)
    begin = 12 if cleanup is None else 5
    if cleanup is not None:
        markers = (t == threads[0]) & np.isin(i, ids("timers.csv", "NightGuestCleanup"))
        require(markers.sum() == cleanup.get("steps", 0)
                and (start[markers] >= begin).all() and (end[markers] <= 30).all(),
                "Trace must cover every step of guest cleanup")
    ticks = (t == threads[0]) & np.isin(i, timers) & (depth == 0) & (start >= begin) & (start < 30)
    s, e = start[ticks], end[ticks]
    require(len(s) and s[0] <= begin + .1 and e[-1] >= 29.99, f"Incomplete {begin}–30 s capture")
    require(np.all(np.abs(s[1:] - e[:-1]) < .001) and np.all(e >= s), "Missing or overlapping frames")
    return (e - s) * 1000.


def guest_cleanup(command, text):
    """Verify that we did not rebuild retired groups before travel."""
    control = "-NightKeepLobbyBodies" in command
    moves = re.findall(r"Night travel bodies (\d+) to (\d+) target (\d+) in ([0-9.]+) ms", text)
    retired = re.findall(r"Night travel sent (\d+) mesh sections for disposal", text)
    require(not any(word in command for word in ("-NightImmediateSites", "-NightRetireProof")), "Conflicting guest options")
    matches = re.findall(r't\.MaxFPS (\d+)(?=[\s"\']|$)', command)
    require(matches in (["54"], ["120"]), "Unsupported or ambiguous guest frame cap")
    data = dict(tracker="-LLM" in command.split(), kept=control, cap=int(matches[0]))
    require(not (data["tracker"] and data["cap"] == 120), "Expected untracked 120 FPS measurement")
    visibility = re.findall(r"Night travel hidden meshes (\d+) of (\d+)", text)
    if control:
        require(not moves and not retired and not visibility, "Baseline removed lobby collision")
        return data
    require(moves and len(retired) == 1 and int(retired[0]) > 0, "Missing guest cleanup")
    previous, total = 0, int(moves[0][2])
    costs = []
    for start, end, target, cost in moves:
        require(previous == int(start) < int(end) <= total == int(target), "Nonconsecutive guest cleanup")
        previous = int(end)
        costs.append(float(cost))
    if previous == total:
        require(visibility and int(visibility[-1][0]) == int(visibility[-1][1]) > 0,
                "Incomplete clearing of guest graphics")
        data["hidden_meshes"] = int(visibility[-1][1])
    queued = text.find("Night travel queued teammate")
    seat = text.index("Night reserved slot")
    data["during_queue"] = queued >= 0
    require((queued < 0 or queued < seat) and seat < text.index("Night travel sent")
            and (queued if queued >= 0 else seat) < text.index("Night travel bodies")
            <= text.rindex("Night travel bodies") < text.index("Night travel sent")
            < text.index("Night online test phase 2 net 3"), "Cleanup outside the lobby")
    data.update(groups=total, retired=previous, steps=len(costs), sections=int(retired[0]),
                peak_ms=max(costs), total_ms=round(sum(costs), 3))
    return data


def read(directory, visiting=False, travel=False):
    record = (directory / "verified.json").read_bytes()
    run = json.loads(record)
    host, guest = run["clients"]
    require((run["fighters"], run["humans"], run["groupSize"]) == (32, 2, 2), "Expected one duo")
    player, peer = (guest, host) if visiting else (host, guest)
    require(host["slot"] == 0 and guest["slot"] == 1 and player["traced"]
            and player["platform"] == "Mac arm64" and peer["platform"] == "Linux x86_64",
            "Wrong peers")
    require(host["rescue"] and guest["rescue"] and host["rank"] == guest["rank"] == 1
            and host["team"] == guest["team"] and host["team"]["revives"] == host["team"]["returns"] == 1
            and 7 <= guest["dropSeconds"] <= 8.01, "Incomplete rescue rehearsal")
    here = directory / str(player["slot"])
    log = (here / "game.log").read_bytes()
    require(sha256(log).hexdigest() == player["signature"], "Changed guest log" if visiting else "Changed host log")
    if visiting:
        host_log = (directory / "0/game.log").read_bytes()
        require(sha256(host_log).hexdigest() == host["signature"], "Changed host log")
    else:
        host_log = log
    text = log.decode(errors="replace")
    command = next(line for line in text.splitlines() if "LogCsvProfiler:" in line and "commandline=" in line)
    width = 1600 if visiting else 2100
    if not travel:
        require("t.MaxFPS 54" in command, "Unexpected timing configuration")
    require(all(x in command for x in (f"-ResX={width} ", "-ResY=900 ", "-NightNoFrames", "-RenderOffscreen",
                                      "-NoSound", "-NightSeed=" + str(run["seed"]) + " ")),
            "Unexpected timing configuration")
    require(b"Night rescue verified glider above blocked doors" in host_log, "Incomplete ambulance test")

    def when(message):
        rows = [line for line in text.splitlines() if message in line]
        require(len(rows) == 1, "Missing or repeated game event")
        return datetime.strptime(rows[0][1:24], "%Y.%m.%d-%H.%M.%S:%f")

    start = when("Night reserved slot " + str(player["slot"]) + ", humans 2, party 2")
    launch = when("Night online test phase 2 net 3" if visiting else "Night launch 2 humans on seed " + str(run["seed"]))
    ready = when("Night cast ready 32 in ")
    drop = when("Night online test phase 3 net 3" if visiting else "Night online test phase 3 net 2")
    require(start < launch < ready < drop, "Out-of-order events")
    cleanup = guest_cleanup(command, text) if travel else None
    frames = frame_times(here, cleanup)
    result = dict(seed=int(run["seed"]), receipt=sha256(record).hexdigest(),
                  prepared_host="Night hosting prepared lobby in " in text,
                  frames=len(frames), peak_ms=round(float(frames.max()), 3),
                  p95_ms=round(float(np.percentile(frames, 95)), 3),
                  over_50_ms=int((frames > 50).sum()),
                  reserve_to_ready_s=(ready-start).total_seconds(),
                  reserve_to_drop_s=(drop-start).total_seconds())
    for phase in ["countdown", "drop", "battle"]:
        report = player["timing"][phase]
        result[phase] = {name: int(report[name]) for name in ("frames", "over25", "over50", "over100")}
        counts = result[phase]
        require(counts["frames"] > 0 and counts["frames"] >= counts["over25"] >= counts["over50"] >= counts["over100"] >= 0,
                "Bad phase counts")
        counts["peak_ms"] = float(report["peak"])
        require(0 < counts["peak_ms"] < 1.e10, "Bad phase time")
    if visiting:
        require(player["sharedArt"] and not result["prepared_host"], "Missing guest art handoff")
        staged = re.findall(r"Night staged (\d+) incoming sites", text)
        result["sites"] = sum(map(int, staged))
        require((not staged) if "-NightImmediateSites" in command else result["sites"] > 0,
                "Site staging does not match command")
        result["clock_s"] = float(guest["dropSeconds"])
        if travel:
            result["cleanup"] = cleanup
            # A lower peak is not enough if the guest now hitches for many
            # frames in a row. Keep the count and total time past 25 ms too.
            result["over_25_ms"] = int((frames > 25).sum())
            result["excess_25_ms"] = round(float(np.maximum(frames - 25., 0.).sum()), 3)
    return result


def compare(base, pairs, visiting=False, travel=False):
    visiting = visiting or travel
    group, used = [], set()
    for before, after in pairs:
        require(all(re.fullmatch(r"[a-z0-9_]{1,22}", key) for key in (before, after)), "Invalid capture tag")
        x, y = read(base / before, visiting, travel), read(base / after, visiting, travel)
        if travel:
            require(x["sites"] == y["sites"] > 0 and x["cleanup"]["kept"] and not y["cleanup"]["kept"],
                    "Guest travel needs a baseline with intact collision and identical site staging")
            require(x["cleanup"]["tracker"] == y["cleanup"]["tracker"], "Different memory trackers")
            require(x["cleanup"]["cap"] == y["cleanup"]["cap"], "Different guest frame caps")
            if group:
                previous = group[0]["before"]["cleanup"]
                require(all(previous[k] == x["cleanup"][k] for k in ("tracker","cap")), "Mixed travel settings")
        elif visiting:
            require(x["sites"] == 0 < y["sites"], "Guest comparison requires an immediate baseline")
        require(x["seed"] == y["seed"], "Mismatched seeds")
        for row in (x, y):
            require(row["receipt"] not in used, "Duplicate capture")
            used.add(row["receipt"])
        group.append(dict(before=x, after=y))
    return group


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("pair", nargs="+", help="earlier:revised match tags")
    mode = cli.add_mutually_exclusive_group()
    mode.add_argument("--guest", action="store_true", help="Compare site staging on the Mac guest")
    mode.add_argument("--guest-travel", action="store_true", help="Compare lobby cleanup on the Mac guest")
    cli.add_argument("--base", type=Path, default=ROOT / "Saved/QA/LiveGame")
    cli.add_argument("--out", type=Path, required=True)
    opts = cli.parse_args()
    rows = compare(opts.base, [p.split(":") for p in opts.pair], opts.guest, opts.guest_travel)
    opts.out.write_text(json.dumps(rows, allow_nan=False, indent=2) + "\n")
    for pair in rows:
        for stage, run in pair.items():
            print(stage, run["peak_ms"], run["reserve_to_drop_s"], run["countdown"]["peak_ms"])
