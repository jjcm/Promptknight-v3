"""Record a small, private Unreal film from existing, fully exercised synthetic packages."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "Tools" / "SkinQA"))
sys.path.insert(0, str(ROOT / "Tools" / "Art"))
import report
import study
import victory

# Motion Lab rehearsals use FNightDrive, the same pose graph that handles a match.
# name, profile, gun, start seconds, seconds to film, heading, orbit, pitch, zoom
TAKES = {
    "moving": (0, 1, 0, 7.6, -62, 118, 8, .88),
    "recover": (4, 2, 2.45, 3, 32, -64, 6, .98),
    "tool": (13, 0, 0, 3.2, 50, 68, 9, .61),
    "turn": (5, 4, 0, 9.5, 80, 180, 5, .90),
    "wins": (4, 1, 7.15, 4.4, -28, 58, 6, .57),
    "cabin": (25, 0, 0, 6, -73, 135, 10.5, .716),
    "wheel": (25, 0, 0, 6, 79, -146, 16, 1.56),
}


def directory(tag):
    if not re.fullmatch("[a-z][a-z0-9_]{1,20}", tag):
        raise ValueError("Use a short, unique run tag")
    return ROOT / "Saved/QA/Cuts" / tag


def digest(file):
    with file.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def ready(root, role):
    name, _, suffix = role.partition("+")
    item = study.cases()[name]
    run = study.slot(item, suffix)
    result = report.measure(root, item, suffix)
    if (result["status"] != "ready" or
            any(result.get(key, {}).get("failures") != 0 for key in ("unreal", "drive", "hammer"))):
        raise ValueError(f"{run} needs a cleared package and all three native checks")
    actor = study.request(item)["id"]
    folder = root / "cases" / run
    sha = report.read(folder / "state.json")["result"]
    return run, actor, folder / "Export" / (actor + ".pns"), sha


def prepare(args):
    default = ROOT / ("Builds" if args.shipping else "Saved/Tests/Candidates/Development")
    app = (args.app or default / "PromptKnight.app").resolve(strict=True)
    exe = app / "Contents/MacOS" / ("PromptsNight-Mac-Shipping" if args.shipping else "PromptsNight")
    if not exe.is_file() or not os.access(exe, os.X_OK):
        raise ValueError("Expected a packaged Mac application")
    root = study.private(args.study.resolve(strict=True))
    actors = [ready(root, role) for role in args.actors]
    if len({a[1] for a in actors}) != len(actors):
        raise ValueError("Use one cut per actor")
    home = directory(args.tag)
    home.mkdir(parents=True, mode=0o700, exist_ok=False)
    # Shipping builds read the regular downloaded-skin directory of their
    # isolated guest profile. They do not implement the developer cache.
    skins = study.private(home / ("Saved/Skins" if args.shipping else "Saved/QA/stage/Skins"))
    entries = {}
    for run, actor, package, check in actors:
        local = skins / (actor + ".pns")
        shutil.copyfile(package, local)
        if digest(local) != check:
            raise ValueError("Capture copy differs from validated package")
        entries[run] = dict(actor=actor, sha256=check)
    return exe, home, entries


def capture(args, exe, home, entries, name):
    profile, gun, start, duration, yaw, sweep, pitch, zoom = TAKES[name]
    frames = 8 if args.probe else round(duration * args.rate)
    cast = "+".join(item["actor"] for item in entries.values())
    log = home / (name + ".log")
    flags = [
        str(exe), "-LLM", "-RenderOffscreen", "-NoSound", "-NoFocus", "-NoSplash",
        "-NoScreenMessages", "-NoCrashReports", "-unattended", "-windowed", "-NoVSync",
        "-stdout", "-NoSaveConfig", "-NoUserSettings", f"-UserDir={home}/",
        f"-ResX={args.height * 16 // 9}", f"-ResY={args.height}", "-NightReview",
        "-NightSandbox", f"-NightOut={name}", f"-NightCast={cast}",
        "-NightShot=drive", f"-NightGun={gun}", f"-NightScenario={profile}",
        f"-NightFrames={frames}", f"-NightHz={args.rate}", "-NightWarmup=24",
        f"-NightPhase={start}", f"-NightAngle={yaw}", f"-NightSweep={sweep}",
        f"-NightPitch={pitch}", f"-NightZoom={zoom}", f"-abslog={home}/{name}.ue.log",
    ]
    if name in ("cabin", "wheel"):
        flags.append("-NightCockpit")
        if name == "wheel":
            flags.append("-NightSteering")
    if not args.shipping:
        flags.append("-NightCache=stage")
    with log.open("wb") as out:
        subprocess.run(flags, cwd=ROOT, stdin=subprocess.DEVNULL, stdout=out,
                       stderr=subprocess.STDOUT, timeout=480, check=True)
    text = log.read_text(errors="replace")
    if any(t in text for t in ("Fatal error:", "Ensure condition failed", "Cannot dress", "LogTemp: Error:")):
        raise ValueError("Review Unreal diagnostics for " + name)
    folder = home / "Saved/Review" / name
    info = {}
    for alias, item in entries.items():
        actor = item["actor"]
        matches = re.findall(r"Contact," + actor + r",(\d+),([-0-9.]+),", text)
        # No per-frame UE_LOG in a distributed build. A separate recorder
        # compares its rendered output to the instrumented Development run.
        if not args.shipping and [int(k) for k, _ in matches] != list(range(frames)):
            raise ValueError("Incomplete contact series for " + alias)
        values = [float(n) for _, n in matches]
        if not all(map(math.isfinite, values)):
            raise ValueError("Invalid contact series")
        for index in range(frames):
            file = folder / f"{actor}_drive_{index:05d}.png"
            if not file.is_file() or file.stat().st_size < 5000:
                raise ValueError(f"Missing {alias} frame {index}")
        info[alias] = dict(frames=frames)
        if not args.shipping:
            info[alias]["maxGripError"] = max(values)
    print(name, json.dumps(info), flush=True)
    return info


def podium(exe, home, entries, include_stock):
    """Project every deformed vertex with the real results camera, separately from the QA lens."""
    if not __debug__:
        raise ValueError("Enable assertions for the camera checks")
    roster = []
    if include_stock:
        roster = sorted(p.stem for p in (ROOT / "Content/Wardrobe").glob("*.pns"))
        if not roster:
            raise ValueError("Missing roster")
    roster.extend(row["actor"] for row in entries.values())
    if any(not re.fullmatch(r"[a-z0-9_]{1,40}", key) for key in roster):
        raise ValueError("Unexpected packaged character")
    flags = [
        str(exe), "-LLM", "-NoSound", "-NoFocus", "-NoSplash", "-NoScreenMessages",
        "-NoCrashReports", "-unattended", "-stdout", "-nullrhi", "-NoSaveConfig",
        "-NoUserSettings", f"-UserDir={home}/", "-NightSandbox", "-NightCheck",
        "-NightCache=stage", "-NightVictory", "-NightOut=podium", "-NightCast=" + "+".join(roster),
        f"-abslog={home}/podium.ue.log"
    ]
    log = home / "podium.log"
    with log.open("wb") as out:
        subprocess.run(flags, cwd=ROOT, stdin=subprocess.DEVNULL, stdout=out,
                       stderr=subprocess.STDOUT, timeout=480, check=True)
    raw = log.read_text(errors="replace")
    if any(t in raw for t in ("Fatal error:", "Ensure condition failed", "LogTemp: Error:")):
        raise ValueError("Review Unreal diagnostics for the podium")
    label = (home / "Saved/podium").relative_to(ROOT / "Saved")
    result = victory.run(str(label), False)
    if result["flagged"] or set(result["rig"]) != set(roster):
        raise ValueError("The camera failed to clear every expected contestant")
    for name in ("rig", "flagged"):
        result.pop(name)
    return result


def main():
    os.umask(0o077)
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("study", type=Path)
    p.add_argument("tag")
    p.add_argument("actors", nargs="+", help="Synthetic study slots, e.g. bulldog beetle+wide")
    p.add_argument("--app", type=Path)
    p.add_argument("--shipping", action="store_true", help="Capture with the distributed Mac client")
    p.add_argument("--height", type=int, default=900, choices=(720, 900, 1080))
    p.add_argument("--rate", type=int, default=60, choices=(24, 30, 60))
    p.add_argument("--shots", choices=tuple(TAKES), nargs="+", default=["moving","recover","tool","turn","wins"])
    p.add_argument("--probe", action="store_true")
    p.add_argument("--podium", action="store_true", help="Measure the post-match camera as well")
    p.add_argument("--stock", action="store_true", help="Also include all bundled skins in the podium test")
    p.add_argument("--podium-only", action="store_true", help="Skip video and just measure the results camera")
    args = p.parse_args()
    if args.shipping and (args.podium_only or args.podium or args.stock):
        p.error("The podium vertex test requires a Development package.")
    exe, home, entries = prepare(args)
    data = dict(build=digest(exe), shipping=args.shipping, actors=entries, rate=args.rate,
                height=args.height, shots={}, lenses={})
    if args.podium_only or args.podium or args.stock:
        data["podium"] = podium(exe, home, entries, args.stock)
        (home / "cut.json").write_text(json.dumps(data, indent=2) + "\n")
    for name in dict.fromkeys([] if args.podium_only else args.shots):
        data["lenses"][name] = TAKES[name]
        data["shots"][name] = capture(args, exe, home, entries, name)
        (home / "cut.json").write_text(json.dumps(data, indent=2) + "\n")


if __name__ == "__main__":
    main()
