"""Compile matched Unreal sprint clips and measure contact reproducibility."""
from pathlib import Path
import shutil,json,os,sys,subprocess
import numpy as np
from cricket_repeat import ROOT,DEST,QA,assess,read,unpack,quantiles
from step_preview import digest

SOURCES=['Cricket40','rehearsal45','recut48a','recut48b']
COUNT=180
FPS=60
def render(q):
    d=QA/q
    source,=(d/'Export').glob('*.pns')
    cache='sprint'+q.lower()
    bank=QA/cache
    (bank/'Skins').mkdir(parents=True,exist_ok=True)
    shutil.copy2(source,bank/'Skins'/source.name)
    assert digest(source)==digest(bank/'Skins'/source.name)
    frames=[dict(actor=source.stem,clip='sprint',angle=a,pitch=p,arc=b-a,view="clean",count=COUNT,gun=0,zoom=[1.,.91,.84][i],
             at=0.,speed=.2,warmup=62 if i==0 else 10) for i,(a,b,p) in enumerate([(-45,27,9),(85,114,14),(-28,-76,48)])]
    plan=bank/"plan.json"
    plan.write_text(json.dumps(frames))
    subprocess.run([sys.executable,"-u","Tools/plates.py",cache,"--cache",cache,"--plan",plan,"--rate",str(FPS),
        "--pipe","--out",bank/"sprint.mp4"],cwd=ROOT,env=dict(os.environ,NIGHT_WIDTH="1600",NIGHT_HEIGHT="900",NIGHT_CRF="14"),check=True)
    (bank/"source.sha").write_text(digest(source))

def timing_for(name):
    # Historical comparisons store both sets of contact times with the
    # recut. Later trials carry their own independent solver receipts.
    if name in SOURCES[:2]:
        return read(QA/SOURCES[SOURCES.index(name)+2]/"Export/recut.json")["source"]
    if name in SOURCES[2:]:
        return read(QA/name/"Export/recut.json")["final"]
    folder=QA/name
    tracking=read(folder/"tracking.json")
    shot=read(folder/"runs"/tracking["actor"]/"cut/sprint.json")
    assert shot['reader']==tracking['model']
    return dict(center=shot['period']['center'],contact=shot['contact'])

def compare(left,right):
    b,t,m=assess(QA/left)
    c,u,n=assess(QA/right)
    assert b==c and t.keys()==u.keys()
    rows=[]
    series=[]
    for name,take in t.items():
        f=len(take[3])
        assert f==len(u[name][3])
        a,_r,_hz=unpack(b,take);z,_r,_hz=unpack(c,u[name])
        d=np.linalg.norm((a-z)[:f],axis=-1)
        index,j=np.unravel_index(d.argmax(),d.shape)
        series.append(d)
        rows.append(dict(clip=name,cm=quantiles(d),peakFrame=int(index),joint=b[j][0]))
    total=np.concatenate(series)
    times=[timing_for(q) for q in (left,right)]
    contacts=[[row['contact'][f"pad{i}{s}"] for i in range(3) for s in 'RL'] for row in times]
    shift=np.abs((np.diff(np.array(contacts),axis=0)+.5)%1.-.5)
    return dict(samples=total.size,allCm=quantiles(total),sprint=next(r for r in rows if r["clip"]=="sprint"),
        peak=max(rows,key=lambda r:r["cm"]["peak"]),stanceFrames=[round(d["center"],4) for d in times],
        maxContactShiftCycle=round(float(shift.max()),6),
        maxMeasuredSlipCm=max(max(row["observedSlideCm"].values()) for row in [m,n]),
        hammerClearanceCm=[m["minimumSwingGapCm"],n["minimumSwingGapCm"]],
        sha256=[m["sha256"],n["sha256"]],byClip=rows)

def report():
    before=compare(*SOURCES[:2])
    after=compare(*SOURCES[2:])
    assert after['sprint']['cm']['p95']<before['sprint']['cm']['p95']*.25
    assert after['sprint']['cm']['peak']<5. and after['maxMeasuredSlipCm']==0.
    assert after['maxContactShiftCycle']<.04
    rig=dict(subject="Flicker Fiddle",take="sprint",readerFits=2,sourceTakes=42,
        method="Both columns use the same six-legged mesh and the same 42 camera clips. Each column uses a separately trained tracker. Rows compare two ways of cutting these same performances into loops. Distances are between independently solved joint poses at the same animation frame. Foot slide is measured separately during ground contact. Neither is a measurement of absolute pose accuracy.",
        before=before,after=after)
    (DEST/"Stride.json").write_text(json.dumps(rig,indent=2,allow_nan=False)+'\n')
    print("Sprint p95",before['sprint']['cm']['p95'],'to',after['sprint']['cm']['p95'])
    print("Greatest difference in foot contact time",before['maxContactShiftCycle'],'to',after['maxContactShiftCycle'],"cycles")

if __name__=="__main__":
    report()
    if "--render" in sys.argv:
        for name in SOURCES:render(name)
