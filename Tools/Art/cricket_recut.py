"""Repeat only the final cut and export from one of two private motion solves."""
import os,sys,fcntl,shutil,time
from pathlib import Path
import courier,rapid
from courier import read,save

ARTIST="ped90af7be603d4c8a2ed2bbbb12f6411"
BASE=courier.WORK.parent
OUT=Path.cwd()
assert not os.environ.get("NIGHT_FAL_OPERATOR") and not os.environ.get("FAL_KEY")
assert OUT.parent==BASE/'studies' and OUT.name.startswith("recut")
os.umask(0o077)
source={"original":courier.WORK/ARTIST,"repeat":BASE/"studies/rehearsal45"}[sys.argv[1]]
assert read(source/"state.json")['stage']=='ready'
request=courier.spec(read(source/"request.json"))
assert request["id"]==ARTIST

with (courier.WORK/'production.lock').open('a') as gate:
    fcntl.flock(gate,fcntl.LOCK_EX)
    for name in ('Art','Binds','Expressions','Plates','Readers','Stunts','assets','runs'):
        assert not (source/name).is_symlink()
        if (source/name).exists() and not Path(name).exists():
            shutil.copytree(source/name,name)
    for name in ('request.json','spec.json','choices.json','tracking.json','binding.json','session.list','imported.json'):
        shutil.copy2(source/name,name)
    job=rapid.Rapid(request)
    job.design()
    job.shot_count=42
    job.summary.update(walking_legs=6,films=42)
    started=time.monotonic()
    job.finish()
    def summary(folder):
        shot=read(folder/'runs'/ARTIST/'cut/sprint.json')
        return dict(start=shot['clock']['start'],center=shot['period']['center'],
            contact=shot['contact'],stride=shot['stride'],seam=read(folder/'runs'/ARTIST/'cut_audit.json')['sprint']['seam_degrees'])
    record=dict(source=summary(source),final=summary(OUT),time=time.monotonic()-started)
    save(Path('Export')/'recut.json',record)
    print('Recut',sys.argv[1],record['source']['center'],record['final']['center'],round(record['time'],3))
