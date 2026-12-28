"""Summarize unscripted match openings. Run with -NightJourney -NightLandingTrace.
Timing uses the first deployment sample as zero. Elimination times are quantized
to the previous journey sample (up to ~0.27s). Ignore events after the driver dies
for timing because the controller no longer supplies samples when spectating.
"""
from pathlib import Path
import argparse, json, re, statistics, hashlib
HERE = Path(__file__).resolve().parents[2]
def summary(tag):
    name = HERE/"Saved"/(tag+".log")
    samples, fights, weapons, drops, plans = [], [], {}, {}, {}
    studied = score = seed = hz = None
    exercise=[]
    with name.open(errors="replace") as file:
        for line in file:
            s = line.partition("Display: ")[-1].strip()
            if seed is None and "-NightSeed=" in line and "-NightHz=" in line:
                seed=int(re.search(r'-NightSeed=(\d+)',line)[1])
                hz=int(re.search(r'-NightHz=(\d+)',line)[1])
            if s.startswith('Night exercise skipper '):
                item=re.search(r'skipper (\d+)s phase 4 .*? alive (\d+) ',s)
                if item: exercise.append((int(item[1]),int(item[2])))
            if s.startswith("Night journey "):
                vals = s.split()[2:]
                samples.append((float(vals[0]), int(vals[6])))
            elif s.startswith("Night finish ") and samples:
                kind = re.search(r"\((-?\d+)\)$",s)
                fights.append((samples[-1][0],int(kind[1]) if kind else -1))
            elif s.startswith("Night field study."):
                studied = list(map(int,re.findall(r"\d+",s)))
            elif s.startswith("Trial settled "):
                score = list(map(int,re.findall(r"(?:rank|score) (\d+)",s)))
            elif s.startswith("Night first weapon "):
                k,t,gun,opens = s.split()[3:]
                weapons.setdefault(k,float(t))
            elif s.startswith("Night touchdown "):
                k,t,*_ = s.split()[2:]
                drops.setdefault(k,float(t))
            elif s.startswith("Night approach "):
                k,chest,home,*_ = s.split()[2:]
                if k not in drops: plans[k]=(int(chest),int(home))
    if not samples:
        raise ValueError(f"{tag}: Need -NightJourney")
    start,field = samples[0]
    def alive(t):
        return next((n for a,n in samples if a>=start+t),next((n for a,n in exercise if a>=start+t),None))
    times = [round(t-drops[k],2) for k,t in weapons.items() if k in drops]
    guns = None if not drops else len(times)
    result = dict(run=tag,seed=seed,hz=hz,field=field,alive30=alive(30),alive60=alive(60),alive120=alive(120),
        firstOut=round(fights[0][0]-start,2) if fights else None,
        hammersFirst10=sum(t==7 for _,t in fights[:10]) if len(fights)>=10 else None,
        gunsFirst10=sum(0<=t<=4 for _,t in fights[:10]) if len(fights)>=10 else None,
        landed=len(drops) or None, guns=guns, guns15=sum(t<=15 for t in times) if times else None,
        guns30=sum(t<=30 for t in times) if times else None,
        medianGear=round(statistics.median(times),2) if times else None,
        openers=studied[2] if studied else None, opened=studied[1] if studied else None,
        rank=score[0] if score else None, kills=score[1] if score else None,
        plans=len(plans) or None, distinctChests=len({p[0] for p in plans.values()}) or None,
        distinctHouses=len({p[1] for p in plans.values() if p[1]!=-1}) or None)
    return result
def table(tags):
    rows = [summary(tag) for tag in tags]
    print(" ".join(rows[0]))
    for row in rows: print(" ".join("-" if v is None else str(v) for v in row.values()))
    return rows
def compare(rows):
    size=len(rows)//2
    a,b=rows[:size],rows[size:]
    assert len(a)==len(b) and len(b)>0
    for x,y in zip(a,b):
        assert (x["seed"],x["hz"],x["field"])==(y["seed"],y["hz"],y["field"])
        assert x["seed"] is not None and x["field"]==32
        assert y["landed"]==31 and y["guns"]<=31
        assert all(u["openers"] and u["rank"] for u in (x,y))
    def stats(group):
        return dict(mean={k:round(statistics.mean(r[k] for r in group),3)
                          for k in ("alive30","alive60","alive120","openers","firstOut")},
                    totals={k:sum(r[k] for r in group) for k in ("gunsFirst10","hammersFirst10")},
                    matches=group)
    return dict(method="Two sets of isolated 32-player Unreal rounds on paired seeds, one test pilot plus 31 bots. The pilot and controls are the same within pairs. Skill, timing and combat outcomes can vary.",
        terms=dict(openers="Distinct bots opening chests over the full match",
                   guns="Bots who collected a gun, including pickups from other rivals",
                   guns15="Bots with first gun no later than 15 seconds after landing",
                   guns30="Bots with first gun no later than 30 seconds after landing",
                   medianGear="Seconds between touchdown and first gun for armed bots",
                   firstOut="Approximate seconds to first elimination from the first deployment sample",
                   alive60="Players remaining at the first sample after 60 seconds of deployment, including any pilot still alive",
                   gunsFirst10="Gun kills in the first ten eliminations",
                   hammersFirst10="Melee kills in the first ten eliminations",
                   distinctHouses="Indoor building choices among the planned landings. Unassigned outdoor caches are excluded.",
                   missing="A null indicates a counter unavailable in the earlier build."),
        nearest=stats(a),spread=stats(b))
if __name__=="__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("runs",nargs="+")
    cli.add_argument("--write",type=Path)
    cli.add_argument("--compare",action="store_true")
    args=cli.parse_args()
    rows=table(args.runs)
    if args.write:
        if not all(r["openers"] and r["rank"] for r in rows): raise ValueError("Unfinished matches")
        for row in rows:
            path=HERE/"Saved"/(row["run"]+".log")
            row["receiptSHA256"]=hashlib.sha256(path.read_bytes()).hexdigest()
        args.write.write_text(json.dumps(compare(rows) if args.compare else rows,indent=2)+"\n")
