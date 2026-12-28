"""Build replay plans and audit a shoulder-camera sweep from actual Unreal captures.

First export lowedges.csv and bigedges.csv with -NightGarage -NightVaultScan,
using -NightHighVault for the second course. Copy them to Saved/Views. See
Tools/Art/rail_checks.sh for the complete command sequence and proof export.
"""
from pathlib import Path
import argparse
import csv
import hashlib
import json
import numpy as np

ROOT = Path(__file__).resolve().parents[2]
VIEWS = ROOT / "Saved/Views"
CAST = "sol+sumi+dash+kiko+kite+sol_meshy+sumi_meshy+dash_meshy+kiko_meshy+kite_meshy+guest_fox+guest_bulk+guest_pea+guest_bolt+guest_tide+guest_scarab+guest_velvet+guest_ice+guest_mochi+guest_cabinet+guest_viper+guest_moss+guest_boba+guest_plum+guest_swift+guest_pluto+guest_tango+guest_iris+guest_nova+guest_juno+guest_marin+guest_atlas+guest_delta+guest_cider+guest_saffron+guest_mango+guest_lagoon+guest_biscuit+guest_shellseek".split("+")
LOW = (1, 2, 18, 41, 60, 66, 73, 87, 89, 102, 144, 190)
HIGH = (0, 2, 4, 6, 8, 15, 20, 30, 42, 59, 64, 78, 82, 91, 95, 110, 119, 124, 129, 132)


# Include a narrow landing between two rails and five starts by a solid wall.
AIM = """a66c38 a60c38 a60c23 a144c22 a60c36 a144c36 a144c9 a144c11
a41c34 a41c5 a41c23 a41c26 a87c33 a87c35 a87c5 a87c20 a41c20 a18c3
a190c8 a73c27 v8086_123 v8086_124 v8100_125 v8101_126 v8101_127""".split()
WEAPONS = ('pistol','smg','rifle','shell')


def make_plan():
    assert len(set(CAST)) == 39
    rows = (VIEWS/"lowedges.csv").read_text().splitlines()
    high = (VIEWS/"bigedges.csv").read_text().splitlines()
    assert len(rows) == 192 and len(high) == 133, "Resurvey and inspect the new layout"
    for title, lines, cases, prefix in (
        ("lowfocus", rows, LOW, "a"), ("bigfocus", high, HIGH, "h"),
        ("everylow", rows, range(len(rows)), "h"), ("bigset", high, range(len(high)), "h")
    ):
        order = [(i,n,actor) for n,actor in enumerate(CAST) for i in cases]
        if title == "lowfocus":
            order.sort()
        output = [f"{prefix}{i}c{n},"+lines[i].split(",",1)[-1]+","+actor for i,n,actor in order]
        (VIEWS/(title+".csv")).write_text("\n".join(output)+"\n")

    by_id = {r.split(",",1)[0]:r for r in rows + (VIEWS/"lowfocus.csv").read_text().splitlines()}
    (VIEWS/"tightest.csv").write_text("".join(by_id[k]+"\n" for k in AIM))


def measure(folder, plan):
    aim = plan.removeprefix("aim_") if plan.startswith("aim_") else None
    spec = VIEWS/(("tightest" if aim else plan)+".csv")
    if aim:
        log = (folder.parent.parent/(folder.name+".log")).read_text(errors="replace")
        cmd = next(line for line in log.splitlines() if "commandline=" in line.lower() and "NightVaultGun=" in line)
        assert f"-NightVaultGun={WEAPONS.index(aim)}" in cmd and "-NightAimOver" in cmd
    with spec.open() as f:
        test = {r[0]:(float(r[4]),r[5] if len(r)>5 else 'kiko') for r in csv.reader(f)}
    assert {p.stem for p in folder.glob('*.csv')} == set(test), folder
    assert {p.stem for p in (folder/'Sight').glob('*.csv')} == set(test), folder
    def audit(name):
        distance,actor = test[name]
        file=folder/(name+'.csv')
        p=np.loadtxt(file,skiprows=1,delimiter=',')
        v=np.loadtxt(folder/'Sight'/file.name,skiprows=1,delimiter=',')
        assert len(p)==len(v)>1 and p.shape[1]==28 and v.shape[1]==11
        assert np.isfinite(p).all() and np.isfinite(v).all()
        assert (p[:,0] == np.arange(len(p))).all() and (v[:,0] == p[:,0]).all()
        assert np.allclose(np.diff(p[:,1]),1/60,atol=.000002)
        assert np.array_equal(v[:,2],p[:,9]) and (v[:,5]==1024).all()
        hidden=p[:,9]>0
        ratio=v[:,4]/v[:,5]
        on=p[:,25] < 40.
        assert on.sum()>0
        jump=np.linalg.norm(np.diff(p[:,10:13],axis=0),axis=1)
        return dict(route=name,skin=actor,frames=len(p),finished=int(p[-1,5]>=distance),
                    vaulted=int((p[:,26]>=0.).any()),hidden=int(hidden.sum()),
                    shield=int(on.sum()),hiddenOnShield=int((hidden & on).sum()),
                    outside=int((ratio==0).sum()),under8=int((ratio<.08).sum()),
                    minPercent=round(float(100*ratio.min()),2),
                    jump60=int((jump>=60.).sum()),jump100=int((jump>=100.).sum()),
                    peakCm=round(float(jump.max()),3),worstFrame=int(jump.argmax()+1))
    cases=[audit(k) for k in test]
    sums={n:sum(c[n] for c in cases) for n in ('frames','finished','vaulted','hidden','shield',
        'hiddenOnShield','outside','under8','jump60','jump100')}
    return dict(plan=plan,sha256=hashlib.sha256(spec.read_bytes()).hexdigest(),
                runs=len(cases),skins=len(set(c['skin'] for c in cases)),**sums,
                peak=max(cases,key=lambda c:c['peakCm']),
                tightest=min(cases,key=lambda c:c['minPercent']))


def main():
    arg=argparse.ArgumentParser(description=__doc__)
    arg.add_argument('--prepare', action='store_true')
    arg.add_argument('--run', action='append',nargs=3,default=[],metavar=('BUILD','PLAN','FOLDER'))
    arg.add_argument('--out',type=Path)
    arg.add_argument('--require-clear',action='store_true',help='Require every current course to finish without hiding or losing the entire player. 0.3.16 is the historical control.')
    args=arg.parse_args()
    if args.prepare:
        make_plan()
    report=dict(hz=60,aspect='16:9',surfaceSamples=1024,
        scope='Shield at 3.62 m, pitch down and up, then approach a rail while holding jump. The revised replay holds jump to the finish, including a second rail. The old replay released jump after 10.4 m.',
        definitions=dict(aim='Additional tests that raise a gun after 1.2 m, until 11.3 m. Excludes the scoped sniper.',
            hidden='Frames when the view guard requests hiding. Excludes any extra hold time.',
            outside='Frames with no surface sample in projection. Does not measure terrain or prop occlusion.',
            under8='Frames with less than 8 percent in projection, including zero.',
            vaulted='Runs using the pull-up state. A low rail can also be cleared in a normal jump.',
            jump60='Camera shifts of at least 60 cm between frames, including player and stick motion.',
            jump100='Camera shifts of at least a metre between frames.'),
        builds={})
    for build,plan,path in args.run:
        receipt=measure(Path(path),plan)
        dest=report['builds'].setdefault(build,{})
        assert plan not in dest
        dest[plan]=receipt
        print(build,plan,receipt['finished'],receipt['frames'],receipt['hidden'],receipt['outside'],
              receipt['under8'],receipt['jump100'],receipt['peak']['peakCm'],flush=True)
        if args.require_clear and build!='0.3.16':
            assert receipt['finished']==receipt['runs'] and not (receipt['hidden'] or receipt['outside']), receipt
    if args.out:
        assert report['builds']
        args.out.parent.mkdir(exist_ok=True,parents=True)
        args.out.write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':
    main()
