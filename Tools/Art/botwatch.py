"""Summarize offline NightRivals exercises and NightBotStudy match logs.

Use only numeric counters and explicit check labels in the report. Unreal's raw
logs also contain local paths, machine identifiers, account names and tokens.
"""
from __future__ import annotations

import argparse
from collections import Counter, defaultdict, deque
import csv
import json
from pathlib import Path
import re
from statistics import median


FRONTS = ("dynamic", "sun", "gold", "night", "rain", "snow", "dust", "fog")
FIXTURES = {
    "NightBotCrew": "Night bot crew passed:",
    "NightBotShop": "Night bot shop passed:",
    "NightBotMill": "Night bot mill passed:",
    "NightBotParking": "Night bot parking passed:",
    "NightBotDrive": "Night bot drive passed:",
    "NightBotRam": "Night bot ram passed:",
    "NightBotTraverse": "Night bot traverse passed:",
    "NightBotBypass": "Night bot bypass passed:",
    "NightBotParcels": "Night bot parcels passed:",
    "NightBotCargo": "Night bot cargo passed:",
    "NightBotTrain": "Night bot train passed:",
    "NightBotScrim": "Night bot scrim passed:",
    "NightRivals": "Night rivals passed:",
}
FAIL = re.compile(r"Night rivals failed|Fatal error:|Assertion failed:|Ensure condition failed:|Critical error:")
MILESTONE = re.compile(r"Night rival study (-?\d+) ([A-Za-z]+) ([A-Za-z]+) ([.\d]+)")
STEP = re.compile(r"Night exercise \w+ \d+s phase \d+ dt ([.\d]+) roster ")
TICK = re.compile(r"Night exercise skipper (\d+)s phase (\d+) dt [.\d]+ roster \d+ alive (\d+)")
TRIPS = re.compile(r"Night field study\. (\d+) expeditions, (\d+) cases opened by (\d+) rivals,"
                   r" (\d+) items collected near latches, (\d+) tool hits, (\d+) obstacles cleared")
SIGNATURE = {"Hunter": "pursuit", "Sniper": "lookout", "Rat": "ambush", "Collector": "stocked",
             "Daredevil": "drove", "Coward": "avoided", "Opportunist": "opening"}


def stationary(text: str, side_cm: int = 300, sprinting: bool = False) -> dict:
    """Screen for suspects. A long pause can also be waiting for an event."""
    recent, longest = defaultdict(deque), defaultdict(float)
    for line in text.splitlines():
        if "Night census " not in line:
            continue
        fields = line.partition("Night census ")[2].split()
        now = float(fields[0])
        for actor in fields[8:]:
            i, x, y, _, _, _, _, status, target, _ = map(int, actor.split(","))
            if i == 0 or status & 7 or target != -1:
                recent.pop(i, None)
                continue
            window = recent[i]
            if window and not 0 < now-window[-1][0] <= 1.5:
                window.clear()
            window.append((now, x, y, bool(status & 8)))
            while any(abs(x-a) > side_cm or abs(y-b) > side_cm for _, a, b, _ in window):
                window.popleft()
            if sprinting and sum(s for _, _, _, s in window) < .75 * len(window):
                continue
            longest[i] = max(longest[i], now-window[0][0])
    if not longest:
        return {}
    return {"over_20_sec": sum(round(t, 1) > 20 for t in longest.values()), "longest_sec": round(max(longest.values()), 1)}


def profile(path: Path) -> dict:
    # Offscreen engine wall times, not GPU frame times. Compare only like
    # hardware, flags and build type. First second per phase excludes setup.
    table = list((path.parent / "Saved" / "QA" / "Timing").glob("*.csv"))
    if not table:
        return {}
    with table[0].open() as csvfile:
        buckets = defaultdict(list)
        previous = None
        for row in csv.DictReader(csvfile):
            wall = float(row["wall_ms"])
            if previous is not None and row["phase"] == "4" and float(row["elapsed"]) >= 1:
                key = "75+" if int(row["alive"]) >= 75 else "25-74" if int(row["alive"]) >= 25 else "1-24"
                buckets[key].append(wall - previous)
            previous = wall
    return {key: {"frames": len(vals), "p50_ms": round(median(vals), 2),
                  "p95_ms": round(sorted(vals)[int(.95 * len(vals))], 2)}
            for key, vals in buckets.items() if vals}


def verify_rate(text: str, hz: int) -> None:
    """The offscreen engine must actually have honoured the requested time step."""
    dt = set(STEP.findall(text))
    if not dt or not 12 <= hz <= 240:
        raise ValueError("Missing simulation step or unsupported rate")
    # Unreal logs the step in seconds to four decimal places.
    if any(abs(float(step) - 1 / hz) > .000051 for step in dt):
        raise ValueError(f"Observed step differs from requested {hz} Hz")


def summarize(path: Path) -> dict:
    if path.is_dir():
        path /= "run.log"
    text = path.read_text(errors="replace")
    if "-NightSandbox" not in text or FAIL.search(text):
        raise ValueError("Not sandboxed, crash, assert or failed exercise")
    result = {}
    for key, flag in (("seed", "Seed"), ("hz", "Hz")):
        match = re.search(fr"-Night{flag}=(-?\d+)", text)
        if not match:
            raise ValueError(f"Missing -Night{flag}")
        result[key] = int(match[1])
    verify_rate(text, result["hz"])
    if (front := re.search(r"-NightFront=(-?\d+)\b", text)):
        index = int(front[1])
        if not 0 <= index < len(FRONTS):
            raise ValueError("Unknown weather preset")
        result["weather"] = FRONTS[index]
    for case, passed in FIXTURES.items():
        if f"-{case}" in text:
            if passed not in text:
                raise ValueError(f"Missing success marker for {case}")
            result["fixture"] = case
            if case == "NightBotMill" and (heading := re.search(r"-NightMillHeading=(-?\d+)\b", text)):
                result["heading_deg"] = int(heading[1]) % 360
            if (route := re.search(r"Night bot route (\d+) points ([.\d]+) m, maximum centre offset ([.\d]+) cm", text)):
                result["convoy"] = dict(samples=int(route[1]), metres=float(route[2]), max_offset_cm=float(route[3]))
            if (drive := re.search(r"fire, boost, ([.\d]+) km/h, ([.\d]+) m covered, stopped ([.\d]+) m from destination, (\d+) HP", text)):
                result["drive"] = dict(peak_kph=float(drive[1]), travel_m=float(drive[2]),
                                       gap_m=float(drive[3]), remaining_hp=int(drive[4]))
            if (crew := re.search(r"crossed 17.4 m gap in ([.\d]+) s", text)):
                result["rescue_sec"] = float(crew[1])
            if (ram := re.search(r"([.\d]+) km/h peak, (\d+) impact damage", text)):
                result["ram"] = dict(peak_kph=float(ram[1]), damage=int(ram[2]))
            if (sites := re.search(r"Night bot parcels passed: (\d+) deliveries, (\d+) reachable positions", text)):
                result["drops"] = dict(deliveries=int(sites[1]), approaches=int(sites[2]))
            if (cable := re.search(r"Night bot cable clearance (\d+) routes, (\d+) obstructions", text)):
                result["cable_sweeps"] = dict(routes=int(cable[1]), blocked=int(cable[2]))
            if (squads := re.search(r"Night bot scrim (\d+) per squad, (\d+) living, (\d+) downs, (\d+) revives, "
                                    r"(\d+) rescuers, (\d+) reports, (\d+) passengers", text)):
                result["crews"] = dict(zip(("party", "surviving", "downs", "revives", "rescuers", "callouts", "passengers"),
                                          map(int, squads.groups())))
                if "-NightBotStudy" in text:
                    actions = defaultdict(set)
                    for bot, _, action, _ in MILESTONE.findall(text):
                        actions[action].add(bot)
                    if len(actions["active"]) != 99 or not actions["passengerFire"] <= actions["passenger"]:
                        raise ValueError("Incomplete squad observations")
                    result["crew_actions"] = {key: len(actions[key]) for key in (
                        "active", "drove", "passenger", "passengerFire", "mantle", "ramApproach", "revived")}
            if (visit := re.search(fr"{passed} [^\n]*?([.\d]+) s", text)) and case in (
                    "NightBotCargo", "NightBotTrain", "NightBotTraverse", "NightBotBypass", "NightBotParking", "NightBotMill", "NightBotShop"):
                result["elapsed_sec"] = float(visit[1])
            if (retreat := re.search(r"Night rivals: (\d+)/10000 retreat rolls", text)):
                result["retreats_per_10000"] = int(retreat[1])
            if (wander := re.search(r"Night rivals: (\d+) trips, (\d+) closer, (\d+) further", text)):
                result["navigation"] = dict(trips=int(wander[1]), closer=int(wander[2]), farther=int(wander[3]))
            return result

    ticks = [(int(t), int(p), int(n)) for t, p, n in TICK.findall(text)]
    if not ticks or max(n for _, _, n in ticks) != 100:
        raise ValueError("Not a 100-player match")
    roles = {}
    seen = defaultdict(set)
    for identity, role, event, _ in MILESTONE.findall(text):
        if role not in SIGNATURE or roles.setdefault(identity, role) != role:
            raise ValueError("Invalid or changing bot archetype")
        seen[identity].add(event)
    if len(roles) != 99 or not all("active" in actions for actions in seen.values()):
        raise ValueError(f"Expected 99 distinct bots. Found {len(roles)}")
    samples = [tick for tick in ticks if tick[1] in (4, 5)]
    if not samples:
        raise ValueError("No battle ticks")
    result.update(roles=dict(Counter(roles.values())), counts=dict(Counter(a for actions in seen.values() for a in actions)),
                  alive={str(t): n for t, p, n in ticks if p == 4 and t % 60 == 0},
                  last_tick=samples[-1][0], remaining=samples[-1][2], finished=any(p == 5 for t, p, n in ticks))
    if (trips := TRIPS.search(text)):
        result["aggregate"] = dict(zip(("trips", "opened", "openers", "latch_pickups", "hammer_hits", "cleared"),
                                       map(int, trips.groups())))
    result["role_actions"] = {role: {action: sum(action in seen[i] for i in roles if roles[i] == role)}
                              for role, action in SIGNATURE.items()}
    if (times := profile(path)):
        result["headless_wall_by_alive"] = times
    if (quiet := stationary(text)):
        result["stationary_outside_combat"] = quiet
        result["sprint_within_13m_outside_combat"] = stationary(text, 1300, sprinting=True)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("paths", nargs="+", type=Path, help="Private QA directory or run.log")
    parser.add_argument("-o", "--output", type=Path, help="Write anonymous JSON summary")
    parser.add_argument("--live", action="store_true", help="Include in-progress field matches")
    args = parser.parse_args()
    results = []
    for path in args.paths:
        try:
            record = summarize(path)
            if not args.live and "fixture" not in record and (not record["finished"] or record["remaining"] != 1):
                raise ValueError("Expected a completed solo with one survivor. Use --live to inspect a match in progress")
            results.append(record)
        except (ValueError, OSError, TypeError) as error:
            parser.error(f"{path}: {error}")
    report = json.dumps(results, indent=2, sort_keys=True) + "\n"
    if args.output:
        args.output.write_text(report)
    else:
        print(report, end="")


if __name__ == "__main__":
    main()
