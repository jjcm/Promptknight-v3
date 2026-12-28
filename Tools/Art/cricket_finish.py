"""Use only already purchased video in this study. Reads no provider credentials."""
from pathlib import Path
import sys,os,json,fcntl,time
from contextlib import ExitStack
import produce,rapid,footage,fal_import,courier
os.umask(0o077)
assert not os.environ.get("NIGHT_FAL_OPERATOR")
root=Path.cwd()
key=root.name
assert root==courier.WORK/key
with ExitStack() as stack:
    for path in [root/"run.lock",courier.WORK/"production.lock"]:
        guard=stack.enter_context(path.open("a"))
        fcntl.flock(guard,fcntl.LOCK_EX)
    job=rapid.Rapid(courier.spec(courier.read(Path("request.json"))))
    job.design()
    job.summary.update(walking_legs=6)
    plan=courier.read(Path("plan.json"))
    eyes=[Path("runs")/("eyes_"+key)/'cues'/(name+'.json') for name in plan["portraits"]]
    job.shot_count=len(plan["planned"])
    for name in sys.argv[1:]:
        source=Path(name)
        wave=courier.read(source/"plan.json")
        paths=[Path('runs')/(('eyes_' if n in wave["portraits"] else '')+key)/'cues'/(n+'.json') for n in wave['planned']]
        todo=job.pending(paths)
        if todo:fal_import.receive(todo,source)
    job.film(eyes)
    job.finish()
    print("Export verified",job.summary["result"])
