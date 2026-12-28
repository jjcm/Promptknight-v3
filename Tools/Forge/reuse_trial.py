"""Exercise the finite H3 stage against two known Sabin takes on a private copy."""
import fcntl
import os
from pathlib import Path
import re
import shutil
import sys
import time
from produce import Production, sha, PY, HERE, run, process
from courier import WORK, read, save


def verify(key, version, names):
    assert re.fullmatch("p[0-9a-f]{32}", key)
    assert re.fullmatch("session[0-9]{2,4}", version)
    assert len(set(names)) == 2
    assert all(re.fullmatch("[a-z_]+", name) for name in names)
    os.umask(0o077)
    folder = WORK.parent / "studies" / version / key
    source = WORK / key
    assert read(source / "state.json")["stage"] == "ready"
    if not folder.exists():
        assert not any(f.is_symlink() for f in source.rglob("*"))
        folder.parent.mkdir(exist_ok=True,parents=True)
        tmp = folder.with_name(key + ".copy")
        shutil.copytree(source, tmp, ignore=shutil.ignore_patterns("*.log", "*.lock", "Samples", "Export"))
        tmp.rename(folder)
    os.chdir(folder)
    job = Production(read(Path("request.json")))
    assert WORK/key != folder and job.key == key
    shots = Path("runs") / key
    for name in names:
        cue = shots / "cues" / (name+".json")
        original = source / shots / "films" / (name+".json")
        movie = original.with_suffix(".mp4")
        assert original.is_file() and movie.is_file()
        assert read(cue)["name"] == read(original)["name"] == name
        assert all(read(original).get(k)==v for k,v in read(cue).items())
        for f in [shots/"films"/movie.name, shots/"films"/original.name, shots/"cut"/original.name]:
            f.unlink(missing_ok=True)
        old = shots / "clips" / name
        if old.exists():
            shutil.rmtree(old)
    print("Waiting for camera", flush=True)
    report=[]
    with (WORK/"production.lock").open("a") as held:
        fcntl.flock(held,fcntl.LOCK_EX)
        with job.camera_stage():
            for name in names:
                todo=Path(name+".list")
                cue=shots/"cues"/(name+".json")
                todo.write_text(str(cue)+"\n")
                job.camera_ready()
                t=time.monotonic()
                job.expose(todo)
                seconds=round(time.monotonic()-t,3)
                assert process.ready(cue)
                pid=job.camera.worker.pid
                free=process.free_vram()
                job.gpu(18000)
                run(PY,"-u",HERE/"process.py",todo,"--batch",36,"--steps",470,"--overlay",log="solve.log")
                assert process.done(cue)
                results=shots/"clips"/name/"fit.json"
                original=read(source/results)
                fresh=read(results)
                movie=shots/"films"/(name+".mp4")
                assert sha(movie)==fresh["film"] and sha(source/movie)==original["film"]
                assert fresh["reader"]==original["reader"] and original["frames"]==fresh["frames"]
                report.append(dict(shot=name,seconds=seconds,idle_free_mib=free,pid=pid,frames=fresh["frames"],
                                   source=original["film"],repeat=fresh["film"],reader=fresh["reader"],
                                   match=original["film"]==fresh["film"]))
                print(report[-1],flush=True)
    same_process=len({x["pid"] for x in report})==1
    save(Path("reuse.json"),dict(actor=key,batches=report,reused=same_process,stage_released=job.camera is None))
    assert same_process and job.camera is None


if __name__=="__main__":
    verify(sys.argv[1], sys.argv[2], sys.argv[3:])
