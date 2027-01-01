"""Export a public summary from private playtest.py squad runs.

Run from the same checkout as the packaged clients. The output contains an
allowlist of verified counters. It deliberately omits account and skin data.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[2]
PLATFORMS = ("Mac arm64", "Linux x86_64", "Windows x86_64")
TOTALS = ("players", "eliminations", "knockdowns", "dealt", "taken", "revives", "returns")


def require(valid, message):
    if not valid:
        raise ValueError(message)


def player(row, size, players, data, field=100):
    require(hashlib.sha256(data).hexdigest() == row["signature"], "Client log changed")
    log = data.decode(errors="replace")
    slot = row["slot"]
    platform = row.get("platform", PLATFORMS[0])
    require(platform in PLATFORMS, "Unknown client platform")
    require(f"Night relay authorized slot {slot} of {players}" in log and
            "Night online rehearsal completed" in log, "Incomplete match")
    require(all(type(row[k]) is int and 0 < row[k] < 10**7 for k in ("sent", "received", "rank")),
            "Invalid transfer or placement")
    require(row["rank"] <= field and min(row["sent"], row["received"]) > 35, "No relay exchange")
    rank = re.search(r"Night (?:online verified )?result #(\d+)\b", log)
    require(rank and int(rank[1]) == row["rank"], "Placement differs")
    require(f"Night online verified result #{row['rank']}, field {field}" in log or
            f"Night result #{row['rank']} of {field}," in log, "Field size differs")
    require(f"Night closed relay slot {slot}, datagrams out {row['sent']} in {row['received']}" in log,
            "Transfer did not match the client log")
    require(row["partyPins"] == 1 and row["gamePins"] == size and
            "Night online verified 1 private drop pins" in log and
            f"Night online verified {size} field markers" in log, "Wrong squad markers")
    result = dict(platform=platform, rank=row["rank"], sent=row["sent"], received=row["received"])
    if slot:
        duration = row["dropSeconds"]
        clock = re.search(r"Night drop clock ([0-9.]+) ready", log)
        require(clock and 7 <= duration <= 8.01 and round(float(clock[1]), 3) == duration, "Invalid clock")
        result["dropSeconds"] = duration
    if row.get("screens"):
        result["screensChecked"] = True
    if "team" in row:
        m = re.search(r"Night report verified (\d+) players, (\d+) elims, (\d+) downs, "
                      r"(\d+) dealt, (\d+) taken, (\d+) revives, (\d+) returns", log)
        require(m and dict(zip(TOTALS, map(int, m.groups()))) == row["team"] and
                row["team"]["players"] == size, "Client totals differ")
    return result, log


def road_impact(host, guest):
    contacts = re.findall(r"Night road contact (\d+\.\d+) -> (\d+\.\d+), lost (\d+)", host)
    require(len(contacts) == 1, "Expected one vehicle contact")
    speed, exit_speed, loss = contacts[0]
    require(float(speed)*.65 < float(exit_speed) < float(speed) and int(loss) > 0, "No follow-through")
    distances = []
    for side, log in (("host", host), ("guest", guest)):
        outcome = re.findall(rf"Night road verified {side} (\d+) cm, damage (\d+)", log)
        require(f"Night transfer verified {side}" in log and len(outcome)==1
                and outcome[0][1]==loss and int(outcome[0][0])>0, "Transfer, damage or launch mismatch")
        distances.append(int(outcome[0][0]))
    return dict(damage=int(loss), entryKmH=round(float(speed)*.036,2), exitKmH=round(float(exit_speed)*.036,2),
                hostLaunchCm=distances[0], guestObservedAtLeastCm=distances[1], weaponAndAmmoTransferred=True)


def match(folder):
    raw = (folder / "verified.json").read_bytes()
    data = json.loads(raw)
    rows = data["clients"]
    n = data["humans"]
    size = data["groupSize"]
    seed = data["seed"]
    require(type(seed) is int and type(n) is int and type(size) is int and
            data["fighters"] == 100 and 1 <= size <= 4 and 2 <= n <= 100 and n % size == 0,
            "Expected full squads in a 100-fighter relay match")
    require(sorted(c["slot"] for c in rows) == list(range(n)), "Incomplete seats")
    by_slot = {row["slot"]: player(row, size, n, (folder / str(i) / "game.log").read_bytes(), data["fighters"])
               for i, row in enumerate(rows)}
    host = next(c for c in rows if not c["slot"])
    info, log = by_slot[0]
    require(f"Night launch {n} humans on seed {seed}" in log, "Unexpected match seed")
    out = dict(seed=seed, host=info, guests=[by_slot[i][0] for i in range(1, n)],
               pinsPerSquad=size, receiptSHA256=hashlib.sha256(raw).hexdigest(),
               preparedHost="Night hosting prepared lobby in " in log)
    if host.get("road"):
        require(n==2 and size==1 and all(row.get("road") for row in rows) and data.get("loopback"),
                "Road checks require two local opponents")
        out.update(mode="road", impact=road_impact(log, by_slot[1][1]))
    elif "leftFirst" in host:
        require(n == 2 and sum(c["leftFirst"] for c in rows) == 1 and
                f"Night verified live teammate after retirement, first {int(not host['leftFirst'])}" in log and
                all("completed with early departure" in item[1] for item in by_slot.values()),
                "Surviving player did not continue")
        out.update(mode="retire", first="host" if host["leftFirst"] else "guest", survivorContinued=True)
    elif data.get("fastReturn"):
        require(all("completed with instant return" in item[1] for item in by_slot.values()) and
                len({c["rank"] for c in rows}) == 1, "Return or placement mismatch")
        out.update(mode="return")
    else:
        # Input order is party order even if matchmaking assigned different slots.
        for start in range(0, n, size):
            party = rows[start:start + size]
            require(all(c["team"] == party[0]["team"] and c["rank"] == party[0]["rank"] for c in party),
                    "Partymates disagree on stats")
        out["teamReportAgreed"] = True
        if host.get("rescue"):
            m = re.search(r"Night rescue verified 100 HP, revive, interruption, hold, possession and "
                          r"([\d.]+)s recovery", log)
            require(all(c.get("rescue") for c in rows) and host["team"]["revives"] == host["team"]["returns"] == 1
                    and "Night rescue verified glider above blocked doors" in log
                    and m and 59 < float(m[1]) < 61, "Incomplete ambulance drill")
            out.update(mode="rescue", blockedDoors=True, glider=True, rechargeSeconds=float(m[1]))
        elif host.get("closingCue"):
            cue = "LanternB" if seed % 2 else "LanternA"
            require(host["closingCue"] == cue and "Night closing heard LastFerry" in log
                    and f"Night closing heard {cue} " in log and 8 <= host["recordedSeconds"] < 1000
                    and sum(row["rank"] == 1 for row in rows) == 2, "Missing closing music or winning duo")
            out.update(mode="closing", music=cue, recordedSeconds=host["recordedSeconds"])
        else:
            out.update(mode="squad")
    return out


def report(tags):
    version, = re.findall(r"^VersionInfo=(\d+\.\d+\.\d+)$", (ROOT / "Config/DefaultEngine.ini").read_text(), re.M)
    wire, = re.findall(r"constexpr int32 Wire = (\d+);", (ROOT / "Source/PromptsNight/NightOnline.cpp").read_text())
    require(tags and all(re.fullmatch("[a-z0-9_]+", tag) for tag in tags), "Invalid run name")
    runs = [match(ROOT / "Saved/QA/LiveGame" / tag) for tag in tags]
    require(len({r["receiptSHA256"] for r in runs}) == len(runs), "Duplicate result")
    locations = set()
    for tag in tags:
        data = json.loads((ROOT / "Saved/QA/LiveGame" / tag / "verified.json").read_bytes())
        locations.add((bool(data.get("loopback")), bool(data.get("editor"))))
    require(len(locations)==1, "Keep deployment and editor receipts separate")
    local, editor = locations.pop()
    if local:
        return dict(release=version, protocol=int(wire), build="Unreal Editor" if editor else "Packaged Development",
                    scope="Private Mac clients on a disposable loopback server with synthetic accounts.", runs=runs)
    return dict(release=version, protocol=int(wire), build="Packaged Development",
                scope="Private scripted parties on the public service. Mac clients also render the HUD. "
                      "Linux and Windows clients are headless. Windows runs under Wine.",
                runs=runs)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tags", nargs="+")
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    text = json.dumps(report(args.tags), indent=2) + "\n"
    if args.out:
        args.out.write_text(text)
    else:
        print(text, end="")
