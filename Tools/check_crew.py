"""End-to-end LAN rehearsal with separate Unreal processes and real Sabin packages.
Use an unused tag. Logs, profiles and replays are retained under Saved/.
"""
from pathlib import Path
import argparse
from datetime import datetime
import hashlib
import json
import os
import re
import shutil
import subprocess
import time
from PIL import Image, ImageChops, ImageStat

BASE = Path(__file__).resolve().parents[1]
os.chdir(BASE)
CAST = "bulk fox tide ice mochi bolt scarab pea".split()
ALIASES = "Reef Lagoon Tsunami Fjord Catfish Spark Jewel Clover".split()
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("tag")
parser.add_argument("-n", "--size", type=int, choices=range(2, 9), default=3)
parser.add_argument("--run", action="store_true")
parser.add_argument("--travel-cast", type=Path, metavar="SKINS",
                    help="Directory of rebuilt Sabin .pns and .json pairs with embedded slide, climb and drive takes")
parser.add_argument("--app", type=Path, help="Path to a Development app bundle from Tools/archive.sh Development")
parser.add_argument("--render-host", action="store_true", help="exercise the host renderer instead of using NullRHI")
parser.add_argument("--render-guests", action="store_true", help="exercise all guest renderers in the background")
parser.add_argument("--publish", action="store_true")
parser.add_argument("--receipt",type=Path,help="Save a separate versioned report after all checks pass")
parser.add_argument("--departure",choices=["board","active"],help="leave before or after committing the entry")
parser.add_argument("--rubble",action="store_true",help="add two bursts of mass damage to the room walk and check the replicated world")
parser.add_argument("--scheduling",action="store_true",help="measure macOS scheduling while multiple test processes share one Mac")
parser.add_argument("--drive-trace",action="store_true",help="record local wheel inputs and rendered transforms in a relay")
parser.add_argument("--relay-trace",action="store_true",help="record mantle trajectory per frame on both sides of the connection")
parser.add_argument("--motion-gap",type=int,default=0,help="compare the host's forced movement interval in ms during a relay")
parser.add_argument("--relay-delay",type=int,default=0,help="inject 1 to 450 ms per client frame for four frames before the ledge")
parser.add_argument("--ride-film",action="store_true",help="record the four offscreen Mac clients crossing the wall")
parser.add_argument("--ride-wall",action="store_true",help="take four clients through Beacon Hill in a loaded Rover")
parser.add_argument("--ride-views",action="store_true",help="measure and photograph every client's camera during the shared car relay")
parser.add_argument("--ride-cameras",type=int,nargs='+',metavar="CLIENT",
                    help="Photograph selected clients only. Others still play the full relay with NullRHI.")
parser.add_argument("--carpool",action="store_true",help="share cars after the relay and exercise driver exit and ejection")
parser.add_argument("--relay-hills",action="store_true",help="test sustained downhill slides and climb an uphill road in each lane")
parser.add_argument("--repeat-use",action="store_true",help="require duplicate interaction and stale ride tests")
parser.add_argument("--relay",action="store_true",help="test sprint, slide, climb and two vehicle trips on each network seat")
parser.add_argument("--rooms",action="store_true",help="verify replicated upper room damage and chest drops")
parser.add_argument("--encore", action="store_true", help="play a second round with other players' lost trials in the same session")
parser.add_argument("--seed", type=int, default=36)
parser.add_argument("--second-seed",type=int,help="use another chest draw on the rematch")
parser.add_argument("--swap", action="store_true", help="change out of and back into the last guest trial in flight")
parser.add_argument("--skipper", action="store_true", help="let the host use the more active script")
parser.add_argument("--port", type=int, default=7777)
parser.add_argument("--deadline", type=int, default=360)
parser.add_argument("--fps", type=int, default=60)
# Delays are per outgoing direction. On loopback the nominal additional
# round-trip time is twice the value of PktLag, before tick scheduling.
conditions = {
    'clear': {},
    'wifi': dict(PktLag=24, PktLagVariance=6, PktLoss=1),
    'remote': dict(PktLag=55, PktLagVariance=15, PktLoss=2),
    'long': dict(PktLag=145, PktLagVariance=25, PktLoss=2)
}
parser.add_argument("--link",choices=conditions,default='clear',help="Unreal outbound packet emulation on all seats")
opts = parser.parse_args()
emulation = conditions[opts.link]
if not re.fullmatch("[a-z][a-z0-9_]{0,15}", opts.tag):
    raise ValueError("Use a short lowercase tag")
if not 1024 <= opts.port <= 65535:
    raise ValueError("Invalid test port")

if opts.motion_gap and (not opts.relay or not 125<=opts.motion_gap<=500):
    parser.error("Use --motion-gap between 125 and 500 with --relay")
if not 0<=opts.relay_delay<=450:
    parser.error("Relay delay must be 0 to 450 ms")
if (opts.repeat_use or opts.relay_hills or opts.relay_trace or opts.relay_delay) and not opts.relay:
    parser.error("--repeat-use and --relay-hills need --relay")
if opts.ride_film and (not opts.ride_wall or opts.app or (opts.encore and opts.second_seed is None)):
    parser.error("--ride-film requires --ride-wall and separate seeds for an encore in the editor build")
if opts.ride_wall and (not opts.ride_views or opts.size!=4 or opts.rubble):
    parser.error("--ride-wall requires --ride-views and a four-person crew with the wall still intact")
if opts.ride_cameras:
    if opts.render_host or opts.render_guests or opts.ride_wall or not opts.ride_views:
        parser.error("--ride-cameras needs --ride-views without --ride-wall, --render-host or --render-guests")
    cameras=set(opts.ride_cameras)
    if len(cameras)!=len(opts.ride_cameras) or not cameras.issubset(range(opts.size)):
        parser.error("Each camera must be a distinct zero-based client index")
    opts.render_host=0 in cameras
    opts.render_guests=cameras.issuperset(range(1,opts.size))
else:
    cameras={i for i in range(opts.size) if (opts.render_guests if i else opts.render_host)}
if opts.ride_views and (not opts.carpool or (not opts.ride_cameras and len(cameras)!=opts.size)):
    parser.error("--ride-views requires --carpool and either --ride-cameras or both render flags")
if opts.carpool and (not opts.relay or opts.size not in (4, 6, 8)):
    parser.error("Use --carpool with --relay and four, six, or eight players")
if opts.relay and (opts.departure or opts.skipper):
    parser.error("Relay needs every human seat to stay for both trips")
if opts.rubble and not opts.rooms:
    parser.error("Use --rooms with --rubble")
if opts.departure and (opts.size<3 or opts.encore or opts.swap):
    parser.error('Use 3 or more for the departure test alone')
if opts.second_seed is not None and (not opts.rooms or not opts.encore or opts.second_seed==opts.seed):
    parser.error("Use --rooms and --encore and a different first seed for a second draw")
if opts.encore and opts.size<3:
    parser.error("Use 3 or more for the second-round draw test")
if opts.travel_cast:
    # Match the identity and portrait to the archived trial, and the byte
    # digest to the new independently produced motion package manifest.
    catalog = {json.loads(p.read_text())["source"]:p.parent.name
               for p in Path("Proof/Validation/Live").glob("*/catalog.json")}
    cast_ids = sorted(p.stem for p in opts.travel_cast.glob("p*.pns") if p.stem in catalog)
    if len(cast_ids)<opts.size:
        parser.error("Need one individually generated travel trial per seat")
    CAST = [catalog[k] for k in cast_ids]
people = range(opts.size)
tags = [f"{opts.tag}{i}" for i in people]
probes = [Path("Proof/Validation/Live", CAST[i]) for i in people]
records = [json.loads((p / "catalog.json").read_text()) for p in probes]
keys = [r["source"] for r in records]
titles = [json.loads((p / 'bundle.json').read_text())['title'].replace(' ', '_') for p in probes]
for key in keys:
    assert re.fullmatch(r"p[0-9a-f]{32}", key)
files = [(opts.travel_cast or Path("Art/Live")) / (k + ".pns") for k in keys]
if opts.travel_cast:
    for k, name, source, entry in zip(keys,titles,files,records):
        rebuilt = json.loads(source.with_suffix(".json").read_text())
        if (rebuilt["id"]!=k or rebuilt["title"].replace(" ","_")!=name or
            set(rebuilt["travel"]["takes"])!={"clamber","skid","steer"}):
            raise RuntimeError(f"Missing or mismatched travel takes for {k}")
        entry["bundle"] = rebuilt["sha256"]
homes = [BASE / "Saved/Tests/Rooms" / t for t in tags]
saved = [home/"Saved" if opts.app else BASE/"Saved" for home in homes]
lockers = [saved[i]/"Locker"/(tags[i]+".json") for i in people]
skins = [saved[i]/"QA"/tags[i]/"Skins" for i in people]
logs = [Path("Saved", t + ".log") for t in tags]


def start():
    for i in people:
        if any(p.exists() for p in [lockers[i], skins[i].parent, logs[i]]):
            raise RuntimeError(f"Choose a new tag. Slot {tags[i]} is already used")
        if hashlib.sha256(files[i].read_bytes()).hexdigest() != records[i]["bundle"]:
            raise RuntimeError(f"Stale trial package for {CAST[i]}")
    for i in people:
        skins[i].mkdir(parents=True)
        shutil.copyfile(files[i], skins[i] / files[i].name)
        shutil.copyfile(probes[i] / "portrait.png", skins[i] / (keys[i] + ".png"))
    tasks = []
    pulse=None
    starts=[]
    if opts.scheduling:
        import ctypes
        import csv
        import tempfile
        with tempfile.TemporaryDirectory(dir=BASE/"Saved") as temp:
            lib=Path(temp)/"CrewPulse.dylib"
            subprocess.run(["clang++","-O2","-std=c++17","-dynamiclib","-o",lib,
                            BASE/"Tools"/"Network"/"pulse.cpp"],check=True)
            pulse=ctypes.CDLL(str(lib)).CrewPulse
        pulse.argtypes=(ctypes.c_int,ctypes.POINTER(ctypes.c_uint64),ctypes.POINTER(ctypes.c_int),ctypes.POINTER(ctypes.c_int))
        pulse.restype=ctypes.c_int
        rss=ctypes.c_uint64()
        priority,nice_level=ctypes.c_int(),ctypes.c_int()
        trace=Path("Saved",opts.tag+"-ticks.csv").open("x")
        monitor=csv.writer(trace)
        monitor.writerow(["seat","seconds","suppressed","resident_MiB","priority","nice"])
    limit = time.monotonic() + opts.deadline + 30
    try:
        for i in people:
            role = "guest" if i else "host"
            tag = tags[i]
            level = f"127.0.0.1:{opts.port}" if i else "/Engine/Maps/Entry?listen"
            env = dict(os.environ, NIGHT_LEVEL=level)
            flags = ["bash", "Tools/ue.sh", "exercise", "-nullrhi", "-MULTIHOME=127.0.0.1",
                     f"-port={opts.port}", f"-NightLimit={opts.deadline}", "-NightTempo=7",
                     f"-NightCrew={opts.size}", f"-NightSeed={opts.seed}", f"-NightProfile={tag}",
                     f"-NightExercise={role}", f"-NightCache={tag}", f"-NightAlias={ALIASES[i]}",
                     f"-NightShare={keys[i]}", f"-NightShareTitle={titles[i]}", f"-NightOut={tag}", f"-ExecCmds=t.MaxFPS {opts.fps}",
                     f"-abslog={BASE}/Saved/{tag}-ue.log"]
            if not i and opts.render_host:
                flags.append("-NightCrewProof")
            if i in cameras:
                flags.remove("-nullrhi")
            if opts.app:
                command = opts.app.resolve() / "Contents/MacOS/PromptsNight"
                flags = [str(command), level, "-RenderOffscreen", "-DefaultViewportMouseCaptureMode=NoCapture",
                         "-NoFocus", "-NoSound", "-NoSplash", "-NoCrashReports", "-unattended",
                         "-unattendedscript", "-windowed", f"-ResX={int(env.get('NIGHT_WIDTH',1600))}",
                         f"-ResY={int(env.get('NIGHT_HEIGHT',900))}", "-NoScreenMessages",
                         "-stdout", f"-UserDir={homes[i]}/", *flags[3:]]
            flags.extend(f"-{name}={value}" for name,value in emulation.items())
            if opts.departure:
                flags.append("-NightBreak="+opts.departure)
                if i==opts.size-1:
                    flags.append("-NightDepart")
            if opts.relay:flags.append("-NightRelay")
            if opts.carpool:flags.append("-NightCarpool")
            if opts.ride_views and i in cameras:flags.append("-NightRideViews")
            if opts.ride_film:flags.append("-NightRideFilm")
            if opts.ride_wall:flags.extend(("-NightRideWall","-NightImpactTrace"))
            if not i and opts.motion_gap:
                flags.append(f"-ini:Game:[/Script/Engine.GameNetworkManager]:MAXCLIENTUPDATEINTERVAL={opts.motion_gap/1000:g}")
            if opts.drive_trace:flags.append("-NightDriveTrace")
            if opts.relay_trace:flags.append("-NightRelayTrace")
            if i and opts.relay_delay:flags.append(f"-NightRelayDelay={opts.relay_delay}")
            if opts.relay_hills:flags.append("-NightRelayHills")
            if opts.rooms:
                flags.append("-NightCrewSite")
                if opts.rubble:flags.append("-NightRubble")
                if opts.second_seed is not None:flags.append(f"-NightSecondSeed={opts.second_seed}")
            if opts.encore:
                flags.append("-NightEncore")
            if i == opts.size-1 and opts.swap:
                flags.append("-NightSwapTest")
            if not i and opts.skipper:
                flags.append("-NightSkipper")
            with logs[i].open("wb") as out:
                tasks.append(subprocess.Popen(flags, env=env, stdout=out, stderr=subprocess.STDOUT))
            starts.append(time.monotonic())
            print(role, tag, files[i].name, tasks[-1].pid)
            if i == 0:
                while "Night exercise host" not in logs[i].read_text(errors="replace"):
                    if tasks[0].poll() is not None or time.monotonic() > limit:
                        raise RuntimeError("Host did not start")
                    time.sleep(.3)
            else:
                time.sleep(1.4)
        while time.monotonic()<limit and any(t.poll() is None for t in tasks):
            for i,t in enumerate(tasks):
                if t.poll() is not None and "Night exercise settled" not in logs[i].read_text(errors="replace"):
                    raise RuntimeError(f"{tags[i]} exited without settling. See {logs[i]} and Saved/{tags[i]}-ue.log")
                if pulse is not None and t.poll() is None:
                    quiet=pulse(t.pid,ctypes.byref(rss),ctypes.byref(priority),ctypes.byref(nice_level))
                    if quiet>=0:
                        monitor.writerow([i,round(time.monotonic()-starts[i],2),quiet,round(rss.value/1048576),priority.value,nice_level.value])
            if pulse is not None:trace.flush()
            time.sleep(.6)
        for i, task in enumerate(tasks):
            code = task.wait(timeout=max(1, limit-time.monotonic()))
            print(tags[i], "exit", code)
            if code != 0:
                raise RuntimeError(f"{tags[i]} failed. See {logs[i]}")
    finally:
        if pulse is not None:trace.close()
        for task in tasks:
            if task.poll() is None:
                task.terminate()
        for task in tasks:
            try:
                task.wait(timeout=8)
            except subprocess.TimeoutExpired:
                task.kill()
                task.wait()


def film_folder(tag,seed):
    return BASE/'Saved/Plates'/tag/str(seed)


def film_run():
    """Drain the developer-only viewport streams without blocking a game process."""
    sinks=[]
    try:
        for tag in tags:
            for seed in ([opts.seed,opts.second_seed] if opts.encore else [opts.seed]):
                folder=film_folder(tag,seed)
                folder.mkdir(parents=True)
                src=folder/'pixels.fifo'
                os.mkfifo(src,0o600)
                with (folder/'raw.bgra').open('xb') as data:
                    sinks.append((src,subprocess.Popen(['/bin/cat',src],stdout=data)))
        start()
        for _,sink in sinks:
            if sink.wait(timeout=10)!=0:raise RuntimeError('Viewport stream interrupted')
    finally:
        for src,sink in sinks:
            if sink.poll() is None:
                sink.terminate()
                sink.wait(timeout=5)
            src.unlink(missing_ok=True)


def extract_film(tag,log,seed):
    folder=film_folder(tag,seed)
    stills=folder/'raw.bgra'
    pairs=re.findall(r'Night film 1 frames, (\d+) x (\d+)',log)
    if not pairs or len(set(pairs))!=1:raise ValueError('Missing or variable viewport size')
    w,h=map(int,pairs[0])
    rows=re.findall(rf"Night drive still {seed} (\d+) ([\d.]+) (\d+) (\d+) ([\d.-]+) ([\d.-]+) (\w+)",log)
    if not 100<=len(rows)<=720 or stills.stat().st_size!=len(rows)*w*h*4:
        raise RuntimeError(f'{tag} {seed} incomplete viewport stream ({len(rows)} samples)')
    data=[]
    with stills.open('rb') as frames:
        for i,(k,t,alive,riders,speed,advance,mark) in enumerate(rows):
            assert int(k)==i and (i==0 or float(t)>data[-1]['time'])
            data.append(dict(frame=i,time=float(t),standing=bool(int(alive)),riders=int(riders),
                             cmPerSec=float(speed),advanceCm=float(advance),mark=mark))
            if mark!='None':
                assert mark in ('Board','Approach','Breach','Inside')
                frames.seek(i*4*w*h)
                image=Image.frombytes('RGBA',(w,h),frames.read(4*w*h),'raw','BGRA')
                image.convert('RGB').save(BASE/'Saved/Shots'/tag/f'Ride{seed}{mark}.png')
    assert [row['mark'] for row in data if row['mark']!='None']==['Board','Approach','Breach','Inside']
    assert data[0]['standing'] and not data[-1]['standing']
    assert all(row['riders']==4 for row in data if 1.8<row['time']<7.4)
    assert sum(a['standing']!=b['standing'] for a,b in zip(data,data[1:]))==1
    summary=dict(width=w,height=h,frames=len(rows),first=data[0]['time'],last=data[-1]['time'],
        longestStepMs=round(max(b['time']-a['time'] for a,b in zip(data,data[1:]))*1000,3))
    (folder/'frames.json').write_text(json.dumps(dict(**summary,samples=data),indent=2)+'\n')
    return summary


if opts.run:
    if opts.ride_film:film_run()
    else:start()

reports = [p.read_text(errors="replace") for p in logs]
profiles = [json.loads(p.read_text()) for p in lockers]
out = dict(topology="Independent Unreal Engine processes with isolated lockers and caches on IPv4 loopback.",
           method="Each process starts with its own original Sabin delivery. All commands use scripted input.",
           executable='Mac Development' if opts.app else 'Unreal Editor -game',
           renders_host=opts.render_host,renders_guests=opts.render_guests,
           processes=opts.size, opponents=100-opts.size+int(opts.departure=="board"), seats=[], checks=[])
expected = set(keys)


def check(label, flag):
    if not flag:
        raise AssertionError(label)
    out["checks"].append(label)


def extract(expr, log):
    hit = re.search(expr, log)
    if not hit:
        raise ValueError("No " + expr)
    return hit.groups()


def stamp(log, text):
    line = next(line for line in log.splitlines() if text in line)
    return datetime.strptime(line[1:line.index("]")],"%Y.%m.%d-%H.%M.%S:%f")


def crew_changes():
    """Follow the same roster that feeds the crew count through a join or boarding abort."""
    host=reports[0]
    people=opts.size
    before_drop=host.split("Night drop.")[0]
    changes=[tuple(map(int,m)) for m in re.findall(
        r"Night crew size (\d+) to (\d+)\. (\d+) bots expected\.",before_drop)]
    if not changes:
        return  # Earlier Development builds have no change marker.
    actual=people-int(opts.departure=='board')
    check("crew begins empty and reaches its expected size",changes[0][0]==0 and max(n for _,n,_ in changes)==people)
    check("crew transitions are continuous",all(a[1]==b[0] for a,b in zip(changes,changes[1:])))
    check("all seat counts add up",all(0<n<=people and n+bots==100 for _,n,bots in changes))
    check("crew at deployment",changes[-1][1]==actual)
    if actual<people:
        check("departed player replaced before drop",(people,actual,100-actual) in changes)
    drops=re.findall(r"Night drop\. (\d+) contestants, (\d+) sealed chests, (\d+) loose pickups\.",host)
    check("full field with sealed chests only",len(drops)==1+int(opts.encore) and
          all(int(n)==100 and int(chests)>=259 and loose=='0' for n,chests,loose in drops))
    fields=[tuple(map(int,m)) for m in re.findall(r"Night field has (\d+) players and (\d+) bots",host)]
    if fields:
        check("spawned people and bots match the last displayed counts",
              fields==[(actual,100-actual)]*len(drops))
        out["spawned"]=[dict(players=n,bots=b) for n,b in fields]
    out["roster"]=[dict(prior=prior,humans=n,bots=bots) for prior,n,bots in changes]
    out["drops"]=[dict(humans=actual,bots=int(n)-actual,sealed=int(chests),loose=int(loose))
                  for n,chests,loose in drops]


if opts.render_host:
    crew_changes()
if emulation:
    out['outbound_emulation']=dict(name=opts.link,**emulation)
    for idx,tag in enumerate(tags):
        # The engine sends LogNet at Log severity to the full -abslog
        # file. Process stdout only includes Display and above.
        log=Path(f"Saved/{tag}-ue.log").read_text(errors="replace")
        for name,value in emulation.items():
            check(f"seat {idx} {name} applied", f"{name} set to {value}" in log)
if opts.departure:
    early=opts.departure=="board"
    count=opts.size
    matches=set()
    completed=count-1 if early else count
    host=reports[0]
    departed=profiles[-1]
    person=ALIASES[count-1]
    check("room full", f"Night launch {count} humans on seed" in host)
    check("room relaunch" if early else "room continued",
          host.count("Night launch ")==1+early and f"Night launch {completed} humans on seed" in host)
    check("one full field", host.count("Night drop.")==1 and host.count("Night finish #")==31 and
          host.count("Night champion ")==1)
    check("returned to own lobby", "Night exercise settled guest, left "+opts.departure in reports[-1])
    check("reservation", f"Night leaving {opts.departure} with reservation {int(not early)}" in reports[-1])
    check("settle once", departed["games"]==int(not early) and len(departed["results"])==int(not early)
          and not departed['ticket'] and not departed['atStake'])
    if early:
        check("no early charge", "Night deployed with" not in reports[-1] and all(
            "Night boarding restored, retrying" in log for log in reports[:-1]))
        check("no contest", "Night finish #100 "+person+" " not in host)
    else:
        check("departure loss", "Night finish #100 "+person+" by Departure (9)" in host
              and departed["results"][0]["left"] and not departed["results"][0]["kept"])
    check("left trial state", next(x["state"] for x in departed["skins"] if x["skin"]==keys[-1])==(0 if early else 2))
    for i in people:
        tag=ALIASES[i]+" "
        log=reports[i]
        check(tag+"error free", all(s not in log for s in ["Error:", "Fatal error", "Ensure condition failed",
              "GetSimulationTimeStep() - Max iterations", "FNetGUIDCache::SupportsObject", "Night refused"]))
        if i==count-1:continue
        profile=profiles[i]
        check(tag+"deployed once", log.count("Night deployed with ")==1 and profile['games']==1
              and len(profile["results"])==1 and not profile['ticket'] and not profile['atStake'])
        match=profile['results'][0]
        check(tag+"other players unaffected", not match["left"] and match["skin"]==keys[i] and match["players"]==100)
        returned = 3 if profile["assigned"] == keys[-1] else 2
        check(tag+"departure circulation", [s["state"] for s in profile["skins"] if s["skin"]==keys[-1]]
              == ([] if early else [returned]))
        matches.add(match['id'])
        out["seats"].append(dict(alias=ALIASES[i],placement=match["place"],kept=match["kept"]))
    check("common ticket", len(matches)==1 and (early or departed["results"][0]["id"] in matches))
    out.update(departure=opts.departure,departed=person,exit_holder="trial" if early else "blender",
               champion=extract("Night champion (.*?) with",host)[0])
    print(len(out["checks"]),"checks passed.", person,"left during",opts.departure, out["champion"],"won.")
    if opts.receipt:
        with opts.receipt.open('x') as receipt:json.dump(out,receipt,indent=2);receipt.write('\n')
    if opts.publish:
        Path(f"Proof/Validation/Leave{opts.departure.title()}.json").write_text(json.dumps(out,indent=2)+"\n")
    raise SystemExit

host = reports[0]
rounds = 2 if opts.encore else 1
out["rounds"]=rounds
matches=[set() for _ in range(rounds)]
ranks=[set() for _ in range(rounds)]
fields=host.split(f"Night launch {opts.size} humans on seed")[1:]
check("launch count", len(fields)==rounds)
check("finished fields", all(l.count("Night champion ") == 1 and l.count("Night finish #") == 31 for l in fields))
out["host_to_countdown_seconds"] = round((stamp(host,"Night launch ")-stamp(host,"Night exercise host")).total_seconds(),3)
if opts.encore:
    rematch=host[host.index("Night encore "):]
    out["encore_to_countdown_seconds"]=round((stamp(rematch,"Night launch ")-stamp(host,"Night encore ")).total_seconds(),3)
    previous=host[host.index("Night launch "):]
    out["transfers_after_encore_choice"]=sum(len(re.findall(r"Night synced \d+ bytes",log[log.index("Night encore "):])) for log in reports)
    out["host_transfers_after_first_countdown"]=previous.count("Night synced ")
    check("encore reused the downloaded skins", not out["transfers_after_encore_choice"] and not out["host_transfers_after_first_countdown"])
champions=[extract("Night champion (.*?) with", field)[0] for field in fields]
out["champion"]=champions[0]
if opts.encore:out["second_champion"]=champions[1]
stock={p.stem for p in (BASE/"Content/Wardrobe").glob("*.pns") if not p.stem.endswith("_meshy")}
lost=set(key for i,key in enumerate(keys) if profiles[i]["results"][-1]["place"]!=1)
check("at most one win",len(lost)>=opts.size-1)
for i in people:
    proxy = ALIASES[i] + " "
    log = reports[i]
    summary = profiles[i]
    own = keys[i]
    role = "guest" if i else "host"
    check(proxy + "no faults", not any(i in log for i in [
        "Error:", "Fatal error", "Ensure condition failed", "FNetGUIDCache::SupportsObject", "Night refused"]))
    if i == opts.size-1 and opts.swap:
        check(proxy + "changed during upload", "Night change mid-upload" in log and "Night resumed original selection" in log)
    check(proxy + "correct endpoint", "Role 3" in log if i else "Night launch " in log)
    check(proxy + "no packet history overflows", "Warning: FNetPacketNotify" not in log)
    check(proxy + "no movement overruns", "GetSimulationTimeStep() - Max iterations" not in log)
    check(proxy + "ready before deployment", 0 < log.index("Night cast ready 100") < log.index("Night deployed with "))
    check(proxy + "no late model load", "Dressed " not in log.split("Night deployed with ")[1].split("phase 5")[0])
    profile = re.findall(r"Shot profile (p[a-f0-9]{32}) body ([0-9.]+) critical ([0-9.]+) cm2. x([0-9.]+) x([0-9.]+)", log)
    if not i:
        reference = {p[0]:p[1:] for p in profile}
        out["profiles"] = {CAST[j]:list(map(float, reference[keys[j]])) for j in people}
        out["profile_columns"] = ["body_cm2","critical_cm2","body_multiplier","critical_multiplier"]
    if opts.travel_cast:
        seen_travel=set(re.findall(r"Night travel restored (p[0-9a-f]{32}) 61 61 61\b",log.split("Night deployed with ")[0]))
        check(proxy + "all three travel takes for every player before deployment",seen_travel==expected)
    check(proxy + "independent hit profiles", {p[0]:p[1:] for p in profile} == reference and set(reference)==expected)
    check(proxy+"correct number of deployments", log.count("Night deployed with ") == rounds
          and log.count("Night cast ready 100") == rounds)
    check(proxy + "no early deployment", log.count("Night received verified skin") == opts.size-1 and
          log.rindex("Night received verified skin") < log.index("Night deployed with " if i else "Night launch "))
    check(proxy + "closed", "phase 5" in log and "alive 1 " in log and f"Night exercise settled {role}" in log)
    check(proxy + "clear ticket", summary["games"] == rounds and len(summary["results"]) == rounds
          and not summary["ticket"] and not summary["atStake"])
    inventory = {s["skin"]:s for s in summary["skins"]}
    items = {k:v for k,v in inventory.items() if k in expected}
    check(proxy+"all public titles", all(items[k]["name"]==titles[keys.index(k)].replace("_"," ") for k in items))
    check(proxy+"prompts private", all(s["prompt"]=="From the Blender" for k,s in items.items() if k!=own))
    history = list(reversed(summary["results"]))
    deployed = re.findall(r"Night deployed with (\w+) \(100 in match\)",log)
    results = re.findall(r"Night result #(\d+) of 100, (\d+) tags",log)
    check(proxy+"one result per deployment", len(deployed)==len(results)==rounds)
    rights = set()
    replay = []
    for j, game in enumerate(history):
        slot = proxy + "match " + str(j+1) + " "
        matches[j].add(game["id"])
        place = game["place"]
        ranks[j].add(place)
        current = game["skin"]
        check(slot+"deployed requested skin", current==deployed[j] and current in (expected if not j else expected|stock))
        check(slot+"rank", 1 <= place <= 100 and not game["left"] and game["players"] == 100
              and results[j]==(str(place), str(game["tags"])))
        if place==1:
            check(slot+"announced champion", ALIASES[i]==champions[j])
            rights.add(current)
        else:
            check(slot+"same place on authority", f"Night finish #{place} {ALIASES[i]} by " in fields[j])
        check(slot+"loss does not revoke ownership", game["kept"] == (current in rights))
        if j==0:
            check(slot+"original skin", current==own)
            continue
        drew = history[0]["place"]!=1
        check(slot+"draw or retain", (current!=own and current in lost|stock) if drew else current==own)
        # A house skin starts as a trial. A player-generated draw comes
        # from the Blender. Both are assigned automatically until played.
        mode = (0 if current in stock else 3) if drew else 1
        check(slot+"Blender allocation", f"Night encore {current} {inventory[current]['name']} {mode}" in log)
        check(slot+"reused cached packages", "Night synced " not in log.split("Night encore ")[1])
        replay.append(dict(model=CAST[keys.index(current)] if current in keys else current, draw=drew, place=place,
                           kept=game["kept"], eliminations=game["tags"]))
    check(proxy+"saved wins", summary["wins"] == sum(g["place"]==1 for g in history))
    check(proxy+"earned exactly won outfits", {k for k,v in inventory.items() if v["state"]==1}==rights)
    assigned = summary["assigned"]
    draw = {k for k,v in inventory.items() if v["state"]==3}
    check(proxy+"one pinned draw", assigned in (stock | lost)-rights and assigned in inventory
          and draw==({assigned} if inventory[assigned]["state"]==3 else set())
          and inventory[assigned]["state"] in ((0,3) if assigned in stock else (3,)))
    check(proxy+"can equip only the assigned draw or a win", summary["selected"] in rights|{assigned})
    check(proxy+"circulated exactly the lost skins", {k for k,v in items.items() if v["state"] in (2,3)}==lost-rights)
    match=history[0]
    rank=match["place"]
    for j in people:
        path = skins[i] / files[j].name
        check(proxy + "verified " + CAST[j], hashlib.sha256(path.read_bytes()).hexdigest() == records[j]["bundle"])
        # Peers get a fixed thumbnail only. Read it back from each cache.
        photo = path.with_suffix('.png')
        with Image.open(photo) as im, Image.open(probes[j] / "portrait.png") as ref:
            size = (384,384) if j==i else (128,128)
            with ref.convert('RGBA').resize(size, Image.Resampling.BILINEAR) as expected_photo:
                error = ImageStat.Stat(ImageChops.difference(expected_photo, im.convert("RGBA"))).mean
            check(proxy + "portrait " + CAST[j], im.size == size and max(error)<8)
    check(proxy + "no unfinished downloads", not list(skins[i].glob("*.recv.*")))
    sent = re.findall(r"Night synced (\d+) bytes in ([.0-9]+) s", log)
    out["seats"].append(dict(alias=ALIASES[i], role=role, model=CAST[i], placement=rank,
                        eliminations=match["tags"], kept=match["kept"], sha256=records[i]["bundle"],
                        seen=len(keys),
                        warmup_seconds=float(extract(r"Night cast ready 100 in ([0-9.-]+) s",log)[0]),
                        game_thread_attach_max_ms=max([float(t) for t in re.findall(r"Night prepared skin .*? in ([.0-9]+) ms", log)],default=0),
                        bytes_sent=sum(int(b) for b, _ in sent),
                        upload_seconds=[float(t) for _, t in sent]))
    protocol = [(int(n),int(r)) for n,r in re.findall(r"Night synced \d+ bytes in [0-9.]+ s \((\d+) parts, (\d+) repeats\)",log)]
    if protocol:
        check(proxy+"single-bunch block count",len(protocol)==len(sent) and all(
            int(n)==(int(size)+879)//880 for (n,_),(size,_) in zip(protocol,sent)))
        out["seats"][-1].update(blocks_sent=sum(n for n,_ in protocol),blocks_repeated=sum(r for _,r in protocol))
    if opts.encore:out["seats"][-1]["rematch"]=replay[0]
if opts.rooms:
    events=[]
    for i,log in enumerate(reports):
        floor=re.findall(r"Night site check stamp=(\d+) phase=(\d+) socket=(\d+) wall=(\d+) floor=(\d+) closed=(\d) solid=(\d) drop=([0-9.-]+)",log)
        events.append([tuple(map(int,x[:-1]))+(float(x[-1]),) for x in floor])
        check(f"{ALIASES[i]} all building checkpoints",len(floor)==4*rounds)
        for j in range(rounds):
            block=events[i][j*4:j*4+4]
            check(f"{ALIASES[i]} game {j+1} active round",len({r[0] for r in block})==1 and len({r[2] for r in block})==1)
            check(f"{ALIASES[i]} game {j+1} wall HP",[r[3] for r in block]==[160,70,70,0])
            check(f"{ALIASES[i]} game {j+1} floor HP",block[0][4]>block[1][4]==block[2][4]>block[3][4]==0)
            check(f"{ALIASES[i]} game {j+1} collision",[r[6] for r in block]==[1,1,1,0])
            check(f"{ALIASES[i]} game {j+1} chest opening and fall",[r[5] for r in block]==[1,1,0,0] and block[3][7]>64.)
        check(f"{ALIASES[i]} same room and damage as host",all(a[:-1]==b[:-1] and abs(a[-1]-b[-1])<2 for a,b in zip(events[0],events[i])))
        check(f"{ALIASES[i]} different match stamps",len({r[0] for r in events[i]})==rounds)
    check("a second simultaneous open never produces loot",len(re.findall(r"Night site loot stamp=\d+ first=1 second=0 drops=2",host))==rounds)
    stocks=[tuple(map(int,k)) for k in re.findall(r"Night stocked (\d+) of (\d+) rooms",host)]
    check("chests appear in a subset of all rooms",len(stocks)==rounds and all(0<a<b for a,b in stocks))
    seeds=list(map(int,re.findall(r'Night launch \d+ humans on seed (\d+)',host)))
    if opts.second_seed is not None:
        check("two different seeds replicated",seeds==[opts.seed,opts.second_seed])
    out["rooms"]=dict(stocks=stocks,seeds=seeds,fields="match step socket wallHP floorHP closed solid fellCm".split(),replicas=events)
if opts.rubble:
    replicas=[]
    def audits(log,record):
        lines=re.findall(r'Night rubble '+record+r' ([^\r\n]+)',log)
        return [dict((k,int(v) if v.isnumeric() and k not in ('level','digest') else v)
            for k,v in re.findall(r'(\w+)=([\w.-]+)',line)) for line in lines]
    deliveries=audits(host,'blows')
    check('all mass damage delivered',len(deliveries)==2*rounds and all(r['refused']==0 for r in deliveries))
    check('opening burst of 6144 hits in one tick',all(b['stage']=='burst' and b['count']==6144 for b in deliveries[::2]))
    for i,log in enumerate(reports):
        prefix=ALIASES[i]+' '
        results=audits(log,'PASS')
        clean=audits(log,'clean')
        check(prefix+'all rubble phases passed',len(clean)==len(results)==rounds and 'Night rubble FAIL' not in log)
        previous=0
        for j,(start,finish) in enumerate(zip(clean,results)):
            suffix=f' round {j+1}'
            check(prefix+'active round'+suffix,start['stamp']==finish['stamp']==events[i][4*j][0] and start['seed']==finish['seed']==seeds[j])
            check(prefix+'fully restored'+suffix,start['after']==previous and start['panels']==finish['panels'])
            check(prefix+'large replicated changes'+suffix,finish['changed']>=6144 and finish['partial']>2000 and finish['broken']>=2048)
            check(prefix+'all collision bodies checked'+suffix,min(start['bodies'],finish['bodies'])>=finish['panels'])
            check(prefix+'buildings and cover damaged'+suffix,finish['structures']>0 and finish['wild']>0)
            if i==0:
                check(prefix+'intermediate chip state'+suffix,finish['burst']==1)
            else:
                check(prefix+'matches host panels'+suffix,all(finish[k]==replicas[0]['results'][j][k] for k in ('panels','partial','broken','level','digest')))
            previous=finish['changed']
        replicas.append(dict(name=ALIASES[i],before=clean,results=results))
    out['rubble']=dict(deliveries=deliveries,replicas=replicas)
if opts.relay:
    marker = re.compile(
        r"Relay (owner|authority) (PASS|FAIL) lane (-?\d+) slide ([.\d]+) climb ([.\d]+) deck (\d+) "
        r"stamina (\d+) sprint (\d+) drive (\d+) reverse (-?\d+) entries (\d+) exits (\d+)")
    def relay(rows,role):
        tests=[]
        for who,ok,*values in rows:
            if who!=role:continue
            tests.append(dict(zip(("lane","slide","climb","deck","stamina","sprint","drive","reverse","entries","exits"),
                                  [float(v) if "." in v else int(v) for v in values]),passed=ok=="PASS"))
        return tests
    authority=relay(marker.findall(reports[0]),"authority")
    check("server scored every lane",len(authority)==opts.size*rounds)
    out["relay"]={"units":"seconds, percent and centimetres per second","authority":authority}
    for index,report in enumerate(reports):
        owners=relay(marker.findall(report),"owner")
        check(f"{ALIASES[index]} finished both trips",len(owners)==rounds and all(r["passed"] for r in owners))
        out["seats"][index]["relay"]=owners
        taps=[tuple(map(int,row)) for row in re.findall(r"Relay repeat lane (\d+) stage (\d+) exit (\d+) ticket (\d+)",report)]
        stale=[tuple(map(int,row)) for row in re.findall(r"Relay stale lane (\d+) ticket (\d+) on (\d+)",report)]
        if opts.repeat_use or taps or stale:
            # Lag can cause more than one double press in a single stage.
            # Inspect the last observation in each stage after replication.
            stages=[]
            for row in taps:
                if stages and stages[-1][:2]==row[:2]:
                    stages[-1]=row
                else:
                    stages.append(row)
            label=ALIASES[index]
            check(f"{label} repeated every interaction", [r[:3] for r in stages]==[
                (s["lane"],stage,leave) for s in owners for stage,leave in ((1,0),(3,1),(4,0),(6,1))])
            expected_tickets=[(s["lane"],stages[4*j+1][-1],stages[4*j+3][-1]) for j,s in enumerate(owners)]
            check(f"{label} ignored each old exit",stale==expected_tickets and all(a and b and a!=b for _,a,b in stale))
            out["seats"][index]["repeated_use"]={"pairs":len(taps),"stale_exits":len(stale)}
    if opts.carpool:
        pattern=re.compile(r"Carpool owner lane (\d+) seats (\d+) full (\d+) first (-?\d+) after (-?\d+) "
                           r"peers (\d+) speeds (\d+) (\d+) stale (\d+) stepped (\d+) free (\d+)")
        for i,report in enumerate(reports):
            rows=[dict(zip(("lane","capacity","full","first","after","peers","speed","handoff","stale","exit","free"),map(int,r)))
                  for r in pattern.findall(report)]
            check(f"seat {i} tested ride sharing",len(rows)==rounds)
            for r in rows:
                first=r["first"]
                capacity=4 if r["lane"]<4 else 2
                check(f"seat {i} saw full car",r["full"]==r["capacity"]==capacity and 0<=first<capacity)
                check(f"seat {i} travelled then released",r["speed"]>495 and r["free"]==1)
                if first==0:
                    check(f"seat {i} original driver stepped out",r["exit"]==1)
                else:
                    check(f"seat {i} passenger kept seat",r["after"]==first
                          and r["peers"]==capacity-1 and abs(r["handoff"])<45 and r["stale"]==int(first==1))
            firing=re.findall(r"Carpool guns lane (\d+) seat (\d+) loaded (\d+) reloaded (\d+) after (\d+) shown (\d+)",report)
            check(f"seat {i} recorded weapons",len(firing)==rounds)
            for row,event in zip(rows,firing):
                lane,seat,initial,reload,final,shown=map(int,event)
                check(f"seat {i} correct shooter",lane==row["lane"] and seat==row["first"])
                if seat==0:check(f"seat {i} driver kept hands free",initial==6 and not shown)
                else:
                    check(f"seat {i} shot from moving seat then reloaded",initial==5 and reload==14)
                    check(f"seat {i} shot after driver exit",final==13)
                    if opts.ride_views and i in cameras:check(f"seat {i} passenger actually held pistol",shown==1)
                row["magazines"]=[initial,reload,final]
            out["seats"][i]["carpool"]=rows
        for n in range(rounds):
            members=sorted((s["carpool"][n] for s in out["seats"]),key=lambda r:r["lane"])
            for i in (0,*range(4,opts.size,2)):
                cap=4 if i==0 else 2
                check(f"round {n+1} unique riders at {i}",sorted(r["first"] for r in members[i:i+cap])==list(range(cap)))
    if opts.ride_views:
        scene=re.compile(r"Night rider view (\d+) lane (\d+) frames (\d+) samples (\d+) occupancy (\d+) "
                         r"seats (\d+) rigs (\d+) hidden (\d+) outside (\d+) slip ([0-9.]+)")
        photo=re.compile(r"Night rider photo (Ride\d+\w+) t ([0-9.]+) lane (\d+) seat (-?\d+) riders (\d+) speed ([0-9.-]+)")
        names=('Full','Rolling','Change','Away','Burst','Exit')
        outputs=[]
        for i,(tag,log) in enumerate(zip(tags,reports)):
            if i not in cameras:continue
            captures=photo.findall(log)
            views=scene.findall(log)
            check(f'view {i} captured each round',len(views)==rounds and len(captures)==len(names)*rounds)
            for n,event in enumerate(views):
                label=f'view {i} in round {n+1}'
                seed,lane,frames,samples,wrong,seats,rigs,hidden,outside=map(int,event[:-1])
                slip=float(event[-1])
                crew=out['seats'][i]['carpool'][n]
                check(label+' on correct client',crew['lane']==lane and frames>=30 and samples>=60)
                check(label+' confirmed riders',not (wrong or seats or rigs))
                check(label+' centers in view and camera clear',not (hidden or outside))
                check(label+' root anchored to car within 1 cm',slip<1.)
                stills=[]
                for j,name in enumerate(names):
                    key,t,chair,seat,aboard,speed=captures[len(names)*n+j]
                    what=label+' '+name
                    check(what+' in order',key==f'Ride{seed}{name}' and int(chair)==lane)
                    slot=crew['first'] if j<2 else crew['after'] if j<4 else -1
                    count=0 if slot<0 else crew['capacity']-int(j>=2)
                    check(what+' seat and passenger count',int(seat)==slot and int(aboard)==count)
                    path=saved[i]/'Shots'/tag/(key+'.png')
                    with Image.open(path) as image:
                        rgb=image.convert('RGB')
                        check(what+' rendered',rgb.width>=960 and rgb.height>=540 and
                              min(ImageStat.Stat(rgb.resize((144,81))).stddev)>8)
                    stills.append(dict(file=path.name,seconds=float(t),seat=slot,riders=count,speedCmPerSec=float(speed)))
                outputs.append(dict(seed=seed,client=i,lane=lane,frames=frames,riderSamples=samples,
                                    wrongCount=wrong,seatMismatch=seats,rigUnavailable=rigs,hidden=hidden,
                                    centerOffScreen=outside,maxRootOffsetCm=slip,photos=stills))
        out['rideViews']=dict(clients=sorted(cameras),method="Sampled after movement during the stable intervals of driving and waiting without a driver. The view test checks projected centers, local visibility and the passenger's animated mesh against three rays through the sights. Photographs include the driver leaving and the passengers being ejected.",views=outputs)
        if opts.ride_wall:
            event=re.compile(r"Night ride wall (\d+) lane (\d+) seat (-?\d+) observed (\d+) open (\d+) "
                             r"first ([0-9.-]+) peak ([0-9.-]+) advance ([0-9.-]+) frames (\d+) dropped (\d+) hidden (\d+)")
            hits=re.findall(r'Impact contact 111 pos [\d. -]+ face [\d. -]+ distance [\d.-]+ speed ([\d.-]+) shared [\d.-]+ damage (\d+) on (\d+) material 0',host)
            # Rivals can chip the panel during this live match. Every collision
            # must carry enough energy to destroy it even at its full 160 HP.
            check('loaded Rover broke the standing timber panel',len(hits)==rounds and all(int(d)>=160>=int(h)>0 for _,d,h in hits))
            wall=[]
            for i,(tag,log) in enumerate(zip(tags,reports)):
                rows=event.findall(log)
                check(f'client {i} recorded wall',len(rows)==rounds)
                for n,row in enumerate(rows):
                    seed,lane,seat,saw,cleared=map(int,row[:5])
                    at,peak,advance=map(float,row[5:8])
                    frames,dropped,hidden=map(int,row[8:])
                    label=f'wall run {n+1} on client {i}'
                    check(label+' replicates loss of collision',saw==cleared==1 and 3.<at<7.)
                    check(label+' carries all four',frames>30 and 0<=seat<4 and dropped==0)
                    check(label+' passes the wall',advance>4060 and peak>1700)
                    check(label+' camera stays clear',hidden==0)
                    capture=extract_film(tag,log,seed) if opts.ride_film else None
                    stills=[f'Ride{seed}{what}.png' for what in ('Board','Approach','Breach','Inside')]
                    for image in stills:
                        with Image.open(saved[i]/'Shots'/tag/image) as view:
                            check(label+' '+image,view.width>=960 and view.height>=540)
                    speed,damage,hp=hits[n]
                    wall.append(dict(round=n+1,seed=seed,lane=lane,client=i,seat=seat,sawIntact=saw,cleared=cleared,
                                     breakAtSeconds=at,peakCmPerSec=peak,advanceCm=advance,frames=frames,dropped=dropped,hidden=hidden,
                                     authoritativeKmh=round(float(speed)*.036,2),damage=int(damage),wallHP=int(hp),photos=stills,film=capture))
            for n in range(rounds):
                check(f'unique seats at wall {n+1}',sorted(r['seat'] for r in wall if r['round']==n+1)==[0,1,2,3])
            out['rideViews']['beacon']=wall
    if opts.relay_hills:
        rows=re.compile(r"Relay grade (owner|authority) lane (\d+) downhill (\d+) interrupted (\d+) uphill (\d+) samples (\d+) speed (-?\d+) hp (\d+)")
        def grades(log,role):
            return [dict(zip(("lane","downhill","interrupted","uphill","samples","speed","health"),map(int,row)))
                    for who,*row in rows.findall(log) if who==role]
        ramps=[tuple(map(int,row)) for row in re.findall(r"Relay ramps (\d+) down (\d+) up (\d+) rise",host)]
        check("downhill and uphill ramps present",len(ramps)==rounds and all(a==22 and b>=16 and c>260 for a,b,c in ramps))
        hills=dict(terrain=ramps,units="Left to right, descent angle, ascent angle in degrees and road rise in cm. Downhill is uninterrupted distance under observation in cm, uphill is highest hub position above approach in cm, speed is the minimum uphill speed in cm/s. Excludes initial crouch and runout.",authority=grades(host,'authority'))
        out['relay']['hills']=hills
        for i,log in enumerate(reports):
            client=grades(log,'owner')
            check(f"seat {i} identical course",re.findall(r"Relay ramps (\d+) down (\d+) up (\d+) rise",log)==[tuple(map(str,r)) for r in ramps])
            check(f"seat {i} completed all hills",len(client)==rounds)
            out['seats'][i]['hills']=client
        check("authority watched all hills",len(hills['authority'])==rounds*opts.size)
        for j,(_,_,rise) in enumerate(ramps):
            for lane in range(opts.size):
                server=hills['authority'][j*opts.size+lane]
                rider,=[s['hills'][j] for s in out['seats'] if s['hills'][j]['lane']==lane]
                prefix=f"round {j+1} lane {lane} "
                check(prefix+"single slide through downhill section",server['lane']==lane and all(
                    r['downhill']>=2800 and r['interrupted']==0 for r in (server,rider)))
                check(prefix+"full speed over crest without damage",all(
                    r['uphill']>=rise-5 and r['samples']>=2 and r['speed']>410 and r['health']==460 for r in (server,rider)))
    for turn in range(rounds):
        group=authority[opts.size*turn:opts.size*(turn+1)]
        check(f"round {turn+1} server saw every trip",all(r["passed"] for r in group))
        check(f"round {turn+1} distinct local drivers",sorted(s["relay"][turn]["lane"] for s in out["seats"])==list(range(opts.size)))
        for lane,host in enumerate(group):
            driver=next(s["relay"][turn] for s in out["seats"] if s["relay"][turn]["lane"]==lane)
            # Network play legitimately loses a small amount of timing
            # precision when a delayed move crosses the end of the slide.
            check(f"round {turn+1} lane {lane} movement prediction",all(abs(driver[k]-host[k])<=.22 for k in ("slide","climb"))
                  and abs(driver["stamina"]-host["stamina"])<=10)
check("independent rounds", all(len(ids)==1 for ids in matches) and len(set().union(*matches))==rounds)
check("all placements unique", all(len(places)==opts.size for places in ranks))
out["package_bytes"] = (opts.size-1)*sum(p.stat().st_size for p in files)
out["portrait_bytes"] = opts.size*(opts.size-1)*(128*128*4+4)
out["transferred_bytes"] = out["package_bytes"]+out["portrait_bytes"]
if all("blocks_sent" in seat for seat in out["seats"]):
    count=sum(seat["blocks_sent"] for seat in out["seats"])
    repeats=sum(seat["blocks_repeated"] for seat in out["seats"])
    out["delivery"]=dict(protocol="selective repeat",bytes_per_block=880,original_blocks=count,repeats=repeats,
                         extra_percent=round(100*repeats/max(1,count),3))
out["verified_packages"] = opts.size**2
out["public_skins"] = len(lost)
out["transfers"] = opts.size*(opts.size-1)
check("all uploads acknowledged", out["transferred_bytes"] == sum(s["bytes_sent"] for s in out["seats"]))
print(len(out["checks"]), "checks passed.", out["champion"], "won.", out["transferred_bytes"], "bytes.")
if opts.receipt:
    with opts.receipt.open('x') as receipt:json.dump(out,receipt,indent=2);receipt.write('\n')
if opts.publish:
    label = 'Blender' if opts.encore else 'Crew'
    if opts.rooms:label='Rubble' if opts.rubble else 'Rooms'
    if opts.relay:label='Relay'+label
    if opts.relay_hills:label='Hills'+label
    if opts.travel_cast:label='Travel'+label
    if emulation:label+=opts.link.capitalize()
    Path(f"Proof/Validation/{label}{opts.size}.json").write_text(json.dumps(out, indent=2)+"\n")
