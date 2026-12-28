"""Acquire the portrait cameras for a corrected skin in a private edition."""
import fcntl,sys,shutil
from pathlib import Path
import faceview,pinna,produce
from courier import WORK,read

def shoot(key):
    folder=Path("Expressions")/key
    assert Path('working.json').is_file() and Path.cwd().parent.parent.name=='Editions'
    assert not (Path("runs")/("eyes_"+key)).is_symlink()
    job=produce.Production(read(Path('request.json')))
    job.name=job.request.get('title','Portrait')
    actor=faceview.actor(key)
    assert actor.kind in ('quadruped','biped')
    job.kind=actor.kind
    job.spec=actor.spec
    job.family=produce.family(actor.spec)
    mark=folder/'portrait_session'
    fallback=folder/'prior'
    if not mark.exists():
        fallback.mkdir(exist_ok=True)
        for x in ('socket.json','boxes.json','portrait.json','portrait.png'):
            if (folder/x).exists():shutil.copy2(folder/x,fallback/x)
        if actor.kind=='quadruped':pinna.refine(key)
        faceview.look(faceview.actor(key),folder)
        for x in ('socket.json','boxes.json'):(folder/x).unlink(missing_ok=True)
        mark.touch()
    print('Waiting for portrait stage',flush=True)
    with (WORK/'production.lock').open('a') as lock:
        fcntl.flock(lock,fcntl.LOCK_EX)
        shots=job.face()
        if not shots and actor.kind=='quadruped':
            # The alternate view was captured on the original bind. Positions
            # are identical. Only the ownership of the ear and cheek changed.
            for x in ('boxes.json','portrait.json','portrait.png'):shutil.copy2(fallback/x,folder/x)
            (folder/'socket.json').unlink(missing_ok=True)
            shots=job.face()
        if not shots:raise RuntimeError('Portrait not resolved')
        job.acquire([],shots)
        job.align_face(shots)
    print('Portrait finished',flush=True)

if __name__=='__main__':shoot(sys.argv[1])
