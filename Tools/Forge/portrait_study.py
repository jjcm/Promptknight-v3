"""Run the second eye camera and any necessary new shots on a private copy.

Only completed, fully local test actors with no existing eye performance
are eligible. The original delivery, request and source cameras are immutable.
"""
import argparse
import fcntl
import os
from pathlib import Path
import re
import shutil
import time

from courier import read, save, ROOT, WORK
from produce import Production


def study(key,version):
    if not re.fullmatch("p[0-9a-f]{32}",key) or not re.fullmatch("portrait[0-9]{2,4}",version):
        raise ValueError("Specify a Sabin test key and a fresh portrait sequence")
    source=WORK/key
    initial=read(source/"state.json")
    assert initial["stage"]=="ready"
    assert not read(source/"Expressions"/key/"socket.json")["enabled"]
    assert not (source/"runs"/("eyes_"+key)).exists()
    folder=ROOT.parent/"studies"/version/key
    os.umask(0o077)
    if not folder.exists():
        if any(f.is_symlink() for f in source.rglob("*")):
            raise ValueError("Use self-contained local test runs only")
        folder.parent.mkdir(exist_ok=True,parents=True)
        tmp=folder.with_name(key+".copy")
        shutil.copytree(source,tmp,ignore=shutil.ignore_patterns("*.lock","*.log"))
        (tmp/"Expressions"/key/"socket.json").unlink()
        tmp.rename(folder)
    os.chdir(folder)
    job=Production(read(Path("request.json")))
    assert job.key==key and WORK/job.key!=folder
    model=read(Path("spec.json"))
    job.name,job.kind=model["name"],model["rig"]
    job.summary.update(films=initial["films"],title=job.name,rig=job.kind)
    shots=job.face()
    if not shots:
        raise ValueError("Independent cameras did not confirm a pair")
    old=read(source/job.runfolder/"selected.json")
    receipt=job.runfolder/"portrait_study.json"
    if not receipt.is_file():
        print("Waiting for a portrait session",time.asctime(),flush=True)
        with (WORK/"production.lock").open("a") as guard:
            fcntl.flock(guard,fcntl.LOCK_EX)
            print("On set",time.asctime(),flush=True)
            if any(x["suspect"] for x in old):
                job.remaining_angles()
                job.commit_cameras()
            body=[job.runfolder/"cues"/(x["action"]+".json") for x in old]
            job.acquire(body,shots)
            job.align_face(shots)
            save(receipt,dict(version=version,actor=key,films=job.summary["films"]))
    job.summary.update(films=read(receipt)["films"])
    for a,b in zip(old,read(job.runfolder/"selected.json"),strict=True):
        assert a["action"]==b["action"]
        if a["film"]!=b["film"]:
            assert a["suspect"] and b["reader"]==a["reader"] and b["score"]<a["score"]
    job.finish()


if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("key")
    p.add_argument("version")
    study(**vars(p.parse_args()))
