"""Record the shipping driver pose through six turns at the wheel in Unreal.

This is a local Development build using measured skin packages. The diagnostics
compare the entire surface with the in-game seat and steering probe. Rim counts
include gloves, cuffs and fur outside the terminal grip chain. They count a
vertex once per frame, not individual collision events.
"""
import argparse
import csv
import json
from pathlib import Path
import math
import statistics
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from actor_reel import prepare, ready, directory, digest
from roster import expected_cast
from actor_rails import WEAPONS


def capture(args):
    exe, home, entries = prepare(args)
    keys = [s["actor"] for s in entries.values()]
    if args.stock:
        keys += sorted(expected_cast())
    flags = [exe, "-LLM", "-RenderOffscreen", "-NoSound", "-NoFocus", "-NoSplash", "-NoScreenMessages",
             "-NoCrashReports", "-unattended", "-windowed", "-NoVSync", "-stdout",
             "-NoSaveConfig", "-NoUserSettings", f"-UserDir={home}/", "-NightSandbox",
             "-NightCache=stage", "-nullrhi", "-NightCheck", "-NightStunts",
             "-NightCabinSurvey", "-NightSeatCircuit", "-NightAllVertices", "-NightRequireTakes",
             f"-NightHz={args.rate}", "-NightCast="+"+".join(keys)]
    profiles = [("seat",args.side)]
    if args.crew:
        flags.append("-NightSkinTrace")
        profiles += [("right",-1),("left",1)]
        if args.weapon:
            profiles += [("front",-1),("back",-1)]
            if args.independent:
                profiles += [("stowedright",-1),("stowedleft",1)]
    for key,side in profiles:
        action = [f"-NightInboard={side}",f"-NightOut={key}",f"-abslog={home}/{key}.ue.log"]
        if key!="seat":
            # A passenger has no steering input, even with a gun drawn.
            action.append("-NightPassenger")
            if args.weapon and not key.startswith("stowed"):
                bench = dict(right=0, front=-1, left=1, back=1)[key]
                action += ["-NightArmedRider", f"-NightHeld={WEAPONS.index(args.weapon)}", f"-NightBench={bench}"]
        log = home/(key+".log")
        with log.open("xb") as out:
            subprocess.run(flags+action, check=True, stdout=out, stderr=subprocess.STDOUT,
                           stdin=subprocess.DEVNULL, timeout=900)
        check(log)
    with (home/"driver.json").open("x") as out:
        json.dump(dict(actors=entries, rate=args.rate, stock=args.stock, side=args.side, weapon=args.weapon, build=digest(exe)), out)
    return home


def group(path, ids):
    result = {name: [] for name in ids.values()}
    with path.open() as stream:
        for row in csv.DictReader(stream):
            result[ids[row["skin"]]].append(row)
    return result


def check(path):
    log = path.read_text(errors="replace")
    if "Night check completed OK" not in log or any(x in log for x in (
            "Ensure condition failed", "Wardrobe rejected", "Cannot dress", "LogTemp: Error:")):
        raise ValueError("Unreal steering survey failed")


def measure(home, ids, rate):
    check(home/"seat.log")
    base = home/"Saved"
    frame = group(base/"seat.csv", ids)
    seats = group(base/"seat-cabin.csv", ids)
    links = group(base/"seat-grippers.csv", ids) if (base/"seat-grippers.csv").exists() else {}
    steps = round(13.6*rate)+1
    out = {}
    for name, cabin in seats.items():
        arms, hooks = frame[name], links.get(name, [])
        if len(cabin) != steps or len(arms) != steps:
            raise ValueError("Missing driver poses")
        points = int(cabin[0]["points"])
        for i,(r, hand) in enumerate(zip(cabin, arms, strict=True)):
            if (int(r["frame"]) != i or int(hand["frame"]) != i or hand["part"] != "steer" or
                    int(hand["hz"]) != rate or int(r["points"]) != points or points < 2000 or
                    int(hand["points"]) != points or hand["rig"] != r["kind"] or
                    not 0 <= int(r["critical_hits"]) <= int(r["rim_hits"]) <= points or
                    not all(math.isfinite(float(x)) for x in (
                        r["rim"], r["dash"], r["turn"], r["back"], r["under"], r["clearance"],
                        hand["step"], hand["zoneR"], hand["zoneL"]))):
                raise ValueError("Unexpected steering measurement for "+name)
        if min(float(x["turn"]) for x in cabin) > -.999 or max(float(x["turn"]) for x in cabin) < .999:
            raise ValueError("Expected full lock on both sides")
        grips = [float(x["zone"+s]) for x in arms for s in "RL"]
        if min(grips) < 0:
            if max(grips) != -1 or len(hooks) != 2*steps:
                raise ValueError("Missing secondary steering hardware")
            if {(int(h["frame"]),int(h["hand"])) for h in hooks} != {(i,j) for i in range(steps) for j in (0,1)}:
                raise ValueError("Incorrect grip coverage")
            grips = [float(h[k]) for h in hooks for k in ("anchor","contact")]
            if not all(math.isfinite(x) and x >= 0 for x in grips):
                raise ValueError("Invalid grip measurement")
        if min(grips) < 0:
            raise ValueError("Invalid steering contact")
        out[name] = dict(kind=cabin[0]["kind"], frames=steps, points=steps*points,
                         max_grip_gap_cm=max(grips), rim_samples=sum(int(r["rim_hits"]) for r in cabin),
                         critical_samples=sum(int(r["critical_hits"]) for r in cabin),
                         cushion_cm=max(float(r["under"]) for r in cabin),
                         backrest_cm=max(float(r["back"]) for r in cabin),
                         dash_cm=max(float(r["dash"]) for r in cabin),
                         floor_samples=sum(int(x["inside"]) for x in arms),
                         cushion_gap_median_cm=round(statistics.median(float(r["clearance"]) for r in cabin),3),
                         motion_peak_cm=max(float(x["step"]) for x in arms[1:]),
                         after_entry_peak_cm=max(float(x["step"]) for x in arms[math.ceil(.5*rate):]))
    return out


def summary(data):
    totals = ("points","frames","rim_samples","critical_samples","floor_samples")
    peaks = ("cushion_cm","backrest_cm","dash_cm","max_grip_gap_cm","motion_peak_cm")
    return {"drivers":len(data), **{k:sum(row[k] for row in data.values()) for k in totals},
            **{k:max(row[k] for row in data.values()) for k in peaks}}


def passenger(home, station, ids, rate, weapon):
    """Validate real gun state and the skinned face during the two revolutions."""
    check(home/(station+".log"))
    table = group(home/"Saved"/(station+"-aim.csv"), ids)
    n = round(13.6*rate)+1
    fields = ("yaw","pitch","reload","shotAge","faceGap","propX","propY","propZ","tipX","tipY","tipZ")
    report = {}
    for actor, rows in table.items():
        if len(rows)!=n:
            raise ValueError("Missing rider poses")
        for i, row in enumerate(rows):
            if (int(row["frame"])!=i or int(row["weapon"])!=weapon or int(row["visual"])!=weapon or
                    not all(math.isfinite(float(row[k])) for k in fields)):
                raise ValueError("Invalid rider pose")
        swaps = sum(abs(float(a["yaw"])-float(b["yaw"]))>180 for a,b in zip(rows,rows[1:]))
        reloads = sum(float(a["reload"])<0<=float(b["reload"]) for a,b in zip(rows,rows[1:]))
        fired = sum(float(a["shotAge"])>float(b["shotAge"]) for a,b in zip(rows,rows[1:]))
        pitches = [float(r["pitch"]) for r in rows]
        if swaps!=2 or reloads!=2 or fired<16 or min(pitches)>-40 or max(pitches)<40:
            raise ValueError("Passenger did not complete the aiming circuit")
        gaps = [float(r["faceGap"]) for r in rows]
        barrel = [[float(r[k]) for k in ("tipX","tipY","tipZ")] for r in rows]
        report[actor] = dict(frames=n,reloads=reloads,turns=swaps,
                             min_face_gap_cm=min(gaps),face_samples=sum(x<0 for x in gaps),
                             peak_tip_step_cm=round(max(math.dist(a,b) for a,b in zip(barrel,barrel[1:])),4))
    return report


def pairs(drive, right, left, ids, rate, out, *, every=False, armed=False):
    from cabin_sweep import selftest, measure as crossing
    import numpy as np
    selftest()
    extra = {"front":right.parent/"front","back":right.parent/"back"} if armed else {}
    for station in (drive,right,left,*extra.values()):
        if {f.stem for f in station.glob("*.nsb")} != set(ids):
            raise ValueError("Mismatched occupant sets")
    last = round(13.6*rate)
    frames = list(range(last+1)) if every else sorted(set(
        round(i*last/48) for i in range(49)))
    # The raw result stays with the local profile. The public summary has
    # seat offsets and counts, without actor identifiers or file paths.
    crossing(str(drive.resolve()),str(right.resolve()),str(left.resolve()),frames,None,out,
             **{k:str(v.resolve()) for k,v in extra.items()})
    record = json.loads(out.read_bytes())
    scores = np.load(out.with_suffix(".npy"), allow_pickle=False)
    expected = (len(frames),7,len(ids),len(ids))
    if (scores.shape != expected or not np.isfinite(scores).all() or record["hz"] != rate or
            record["framePairTests"] != scores.size or set(record["skins"]) != set(ids)):
        raise ValueError("Incomplete rider sweep")
    return {k:record[k] for k in ("unit","tolerance","hz","poses","placements",
                                  "placementsOverTolerance","framePairTests","maxCm",
                                  "maxReconstructionErrorCm")}


def independent(root, ids, rate, armed):
    """Hold one rider at every recorded tick while the other takes every pose."""
    from cabin_offsets import check_all
    if not __debug__:
        raise RuntimeError("Enable assertions for geometry checks")
    root = root.resolve()
    idle = ("stowedright","stowedleft") if armed else ("right","left")
    result = check_all(str(root/"seat"),str(root/idle[0]),str(root/idle[1]),
                       root.parent.parent/"independent.json",armed=root if armed else None)
    n = round(13.6*rate)+1
    expected = (20 if armed else 7)*len(ids)**2
    if (result["hz"] != rate or result["posesPerOccupant"] != n or
            result["placements"] != expected or set(result["skins"]) != set(ids) or
            result["framePairTests"] != expected*n*n or not math.isfinite(result["maxCm"])):
        raise ValueError("Incomplete independent review")
    return {k:result[k] for k in ("posesPerOccupant","placements","sweptCandidates","framePairTests",
                                  "placementsWithCuts","phasePairsWithCuts","maxCm","maxReconstructionErrorCm")}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("study",type=Path)
    p.add_argument("tag")
    p.add_argument("actors",nargs="+")
    p.add_argument("--stock",action="store_true")
    p.add_argument("--rate",type=int,choices=(30,60),default=30)
    p.add_argument("--side",type=int,choices=(-1,0,1),default=1,
                   help="Inner limbs face right for a left-hand driver. Use 0 for the single seater.")
    p.add_argument("--crew",action="store_true",help="Check every pair of riders")
    p.add_argument("--weapon",choices=WEAPONS,help="Two turns under fire per passenger. Requires --crew.")
    timing=p.add_mutually_exclusive_group()
    timing.add_argument("--every",action="store_true",help="Check every synchronized frame")
    timing.add_argument("--independent",action="store_true",
                        help="Compare every frame with every other. Includes armed and stowed combinations.")
    p.add_argument("--app",type=Path)
    p.add_argument("--out",type=Path,required=True)
    p.set_defaults(shipping=False)
    opt=p.parse_args()
    if opt.weapon and not opt.crew:
        p.error("--weapon requires --crew")
    if opt.crew and opt.side != 1:
        p.error("--crew requires a left hand driver.")
    if (opt.every or opt.independent) and not opt.crew:
        p.error("--every or --independent requires --crew.")
    if opt.out.exists():
        raise ValueError("Choose a new destination")
    keys={ready(opt.study,actor)[1]:actor.split("+")[0] for actor in opt.actors}
    if opt.stock:
        keys.update({k:k for k in sorted(expected_cast())})
    if len(set(keys.values())) != len(keys):
        raise ValueError("Choose distinct synthetic characters")
    home=capture(opt)
    data=measure(home,keys,opt.rate)
    totals=summary(data)
    result=dict(hz=opt.rate,inboard=opt.side,summary=totals,drivers=data)
    if opt.crew:
        root=home/"Saved/Surface"
        pair_set=opt.weapon or "unarmed"
        if opt.weapon:
            result["passengers"]={k:passenger(home,k,keys,opt.rate,WEAPONS.index(opt.weapon))
                                  for k in ("right","left","front","back")}
        if opt.independent:
            result["independent"]=independent(root,keys,opt.rate,bool(opt.weapon))
        else:
            result[pair_set]=pairs(root/"seat",root/"right",root/"left",keys,opt.rate,
                                   home/"pairs.json",every=opt.every,armed=bool(opt.weapon))
    print(json.dumps(totals))
    with opt.out.open("x") as out:
        json.dump(result,out,allow_nan=False,indent=2)
        out.write("\n")
    if opt.crew:
        problems=(result["independent"]["placementsWithCuts"] if opt.independent else
                  result[pair_set]["placementsOverTolerance"])
        if problems:
            raise SystemExit("Review adjacent rider intersections before promotion")
        if opt.weapon and any(r["face_samples"] for group in result["passengers"].values()
                               for r in group.values()):
            raise SystemExit("Review contact between the gun and the passenger’s face")
    if (totals["critical_samples"] or totals["floor_samples"] or totals["cushion_cm"]>2 or
            max(totals[k] for k in ("max_grip_gap_cm","dash_cm","backrest_cm"))>.05):
        raise SystemExit("Review the car fit before promotion")


if __name__=="__main__":
    main()
