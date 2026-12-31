"""Run eight 60 Hz sniper replays per installed wardrobe model and lens."""
import argparse
import csv
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]
SAVED = ROOT / "Saved"
# Sample both short and unobstructed camera arms on the island.
MOVING = {
    "l124": "80195.9957,5701.1618,-102.127748",
    "l146": "90640.0000,39720.0000,-90.000000",
    "l193": "-91024.4918,147077.5421,-13.688761",
    "h11": "63607.3008,-106218.7652,-42.614814",
    "l63": "-139162.4312,25887.8369,123.758770",
    "l0": "-113046.2406,29634.7628,165.612613",
}
STOPPED = {
    "near": "-96721.416958,123093.543447,1.574418",
    "steady": "-79304.9739,110373.8786,66.814426",
}


def plan(models, routes):
    return {f"{key}r{i}": (xyz, model) for key, xyz in routes.items()
            for i, model in enumerate(models)}


def measure(path, cycles):
    with path.open() as stream:
        rows = list(csv.DictReader(stream))
    hidden = [row["guard"] == "1" for row in rows]
    starts = [j for j in range(1, len(rows)) if hidden[j] and not hidden[j-1]]
    ends = [j for j in range(1, len(rows)) if not hidden[j] and hidden[j-1]]
    if len(starts) != cycles or len(ends) != cycles or hidden[0] or hidden[-1]:
        raise ValueError(f"{path} expected {cycles} complete scope cycles")
    # At 60 Hz the 140 ms transition has seven unguarded samples per side.
    windows = [range(i-7, i) for i in starts] + [range(i, i+7) for i in ends]
    values = []
    for window in windows:
        for j in window:
            if j < 0 or j >= len(rows) or hidden[j] or int(rows[j]["total"]) <= 0:
                raise ValueError(f"{path} incomplete transition at {j}")
            values.append(int(rows[j]["inside"]))
    return values.count(0), min(values)


def run(tag, models, routes, stopped, lens):
    lanes = plan(models, routes)
    file = SAVED / "Views" / (tag + ".csv")
    file.parent.mkdir(parents=True, exist_ok=True)
    if (SAVED / "Shots" / tag).exists():
        raise FileExistsError(tag)
    with file.open("x") as out:
        for key, (xyz, model) in lanes.items():
            print(f"{key},{xyz},1270,{model}", file=out)
    log = SAVED / (tag + ".log")
    with log.open("x") as out:
        subprocess.run([
            "bash", "Tools/ue.sh", "exercise", "-NightSandbox", "-NightExercise=survey",
            f"-NightSkin={models[0]}", "-NightSeed=1324", "-NightFly", "-NoLoadingScreen",
            f"-NightOut={tag}", f"-NightCache={tag}", f"-NightTravelPlan={tag}", "-NightTravel=all",
            "-NightAimOver", "-NightVault", "-NightVaultGun=4", f"-NightRailModel={lens}",
            "-NightFrameAudit", "-NightHz=60", "-NightNoFrames", "-nullrhi", "-NoVSync",
            "-NightLimit=56000", *(["-NightRailHold"] if stopped else []),
        ], cwd=ROOT, stdout=out, stderr=subprocess.STDOUT, check=True)
    text = log.read_text()
    finished = dict(re.findall(r"Night crossing (\w+) ran .*? actor (\w+)", text))
    if finished != {k: v[1] for k, v in lanes.items()} or "Error:" in text:
        raise ValueError(f"Check incomplete or failed survey in {log}")
    for key, (_, model) in lanes.items():
        path = SAVED / "Shots" / tag / "Sight" / (key + ".csv")
        yield (*measure(path, 2 if stopped else 1), model, lens, key)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tag")
    args = parser.parse_args()
    if not re.fullmatch("[a-z0-9_]{1,45}", args.tag):
        parser.error("Use a fresh lowercase tag of at most 45 characters")
    models = sorted(p.stem for p in (ROOT / "Content/Wardrobe").glob("*.pns"))
    if not models:
        parser.error("No wardrobe models found")
    results = []
    for lens in range(3):
        for stopped, routes in enumerate((MOVING, STOPPED)):
            results.extend(run(f"{args.tag}_{lens}_{stopped}", models, routes, stopped, lens))
    with (SAVED / (args.tag + ".csv")).open("x") as out:
        writer = csv.writer(out)
        writer.writerow(["empty", "minimum", "model", "lens", "lane"])
        writer.writerows(sorted(results, reverse=True))
    print(f"{len(models)} models, {len(results)} replays, {sum(r[0] for r in results)} empty frames")
    if any(r[0] for r in results):
        raise SystemExit(1)


if __name__ == "__main__":
    main()
