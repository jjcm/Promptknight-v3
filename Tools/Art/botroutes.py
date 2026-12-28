"""Reproduce the offline navigation checks on a packaged Development client."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess

from botwatch import FRONTS, summarize


PROJECT = Path(__file__).resolve().parents[2]
ISLANDS = [(444, "sol"), (1324, "guest_biscuit"), (19227, "sumi"), (12167, "guest_shellseek"),
           (712, "kite"), (8179, "guest_fox"), (93767, "guest_atlas"), (12806, "dash")]


def checks():
    for seed, _ in ISLANDS:
        yield "Parcels", seed, 30, []
    yield "Cargo", 8179, 30, []
    yield "Cargo", 1324, 60, []
    for hz in (24, 30, 60):
        yield "Parking", 1324, hz, []
        yield "Shop", 8179, hz, []
    for angle in range(0, 360, 45):
        yield "Mill", 1324, 30, [f"-NightMillHeading={angle}"]
    for hz in (30, 60):
        yield "Drive", 1324, hz, []
        yield "Ram", 1324, hz, []
    for case in ("Train", "Traverse", "Bypass", "Crew"):
        yield case, 1324, 30, []
    yield "Scrim", 1324, 30, ["-NightBotParty=4"]


def fields():
    for code, (seed, skin) in enumerate(ISLANDS):
        yield "Field", seed, 30, [f"-NightFront={code}", f"-NightSkin={skin}"]


def report(path, spec):
    name, seed, hz, flags = spec
    data = summarize(path)
    if data["seed"] != seed or data["hz"] != hz:
        raise ValueError("Different seed or simulation rate")
    if name == "Field":
        if (data.get("weather") != FRONTS[int(flags[0].split("=")[1])] or not data["finished"] or
                data["remaining"] != 1 or data["counts"]["active"] != 99):
            raise ValueError("Incomplete field or incorrect weather")
        # Store only anonymous gameplay outcomes, excluding host wall time.
        return {k: data[k] for k in ("seed", "hz", "weather", "remaining", "counts",
                                      "stationary_outside_combat", "sprint_within_13m_outside_combat")}
    if data["fixture"] != "NightBot" + name:
        raise ValueError("Unexpected fixture")
    if name == "Parcels" and data["drops"]["deliveries"] != 7:
        raise ValueError("Incomplete delivery check")
    if name == "Mill" and data["heading_deg"] != int(flags[0].split("=")[1]):
        raise ValueError("Wrong heading")
    data.pop("convoy", None)
    return data


def run(app, directory, port, spec):
    name, seed, hz, flags = spec
    directory.mkdir(mode=0o700)
    args = [app, "-LLM", "-RenderOffscreen", "-NoFocus", "-NoSplash", "-NoScreenMessages",
            "-unattended", "-nullrhi", "-nosound", "-NoCrashReports", "-NoSaveConfig", "-NoUserSettings",
            "-NightSandbox", "-NightBotBlock", "-NightBotStudy", "-NightFly", "-NoVSync",
            f"-NightSeed={seed}", f"-NightHz={hz}", f"-NightOut={directory.name}",
            f"-NightCache={directory.name}", f"-port={port}", f"-UserDir={directory}/", "-stdout",
            f"-abslog={directory}/unreal.log", *flags]
    if name == "Field":
        args += ["-NightExercise=skipper", "-NightJourney", "-NightTiming", "-NightLandingTrace",
                 "-NightFieldTrace", "-NightLimit=1280"]
    else:
        args += ["-NightExercise=sights", "-NightRivals", "-NightBot" + name, "-NightLimit=520"]
    with (directory / "run.log").open("xb") as log:
        subprocess.run(args, cwd=PROJECT, timeout=900, check=True, stdout=log, stderr=subprocess.STDOUT)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("tag", help="New private run label")
    p.add_argument("suite", choices=["checks", "fields"])
    p.add_argument("--game", type=Path,
                   default=PROJECT / "Saved/Tests/Candidates/Development/PromptKnight.app/Contents/MacOS/PromptsNight")
    p.add_argument("--read", action="store_true", help="Validate an existing run without starting any clients")
    args = p.parse_args()
    if not re.fullmatch("[a-z][a-z0-9]{0,17}", args.tag):
        p.error("Use a short lower-case alphanumeric label")
    os.umask(0o077)
    root = PROJECT / "Saved/QA/RivalLab" / args.tag
    if not args.read:
        if not args.game.is_file() or not os.access(args.game, os.X_OK):
            p.error("Expected a packaged Development game executable")
        root.mkdir(mode=0o700, parents=True)
    results = []
    for i, spec in enumerate(fields() if args.suite == "fields" else checks()):
        directory = root / f"{args.tag}{i}"
        print(directory.name, *spec, flush=True)
        if not args.read:
            run(args.game.resolve(), directory, (22620 if args.suite == "fields" else 24100) + i, spec)
        row = report(directory, spec)
        results.append(row)
        if not args.read:
            (directory / "measure.json").write_text(json.dumps([row], indent=2, sort_keys=True) + "\n")
        print("OK", row.get("stationary_outside_combat", ""), row.get("sprint_within_13m_outside_combat", ""), flush=True)
    (root / "results.json").write_text(json.dumps(results, indent=2, sort_keys=True) + "\n")
    print("Passed", len(results), args.suite)


if __name__ == "__main__":
    main()
