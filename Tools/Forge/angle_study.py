"""Review additional camera takes in a private copy of a test run on Sabin."""
import argparse
import fcntl
import os
from pathlib import Path
import re
import shutil
import time
from courier import read, save, ROOT, WORK
from produce import Production,run,PY,HERE


def study(key, version):
    if not re.fullmatch('p[0-9a-f]{32}',key) or not re.fullmatch('angle[0-9]{2,4}',version):
        raise ValueError("Specify a Sabin test key and a fresh angle sequence")
    source = WORK / key
    assert read(source/"state.json")["stage"] == "ready"
    folder = ROOT.parent / "studies" / version / key
    os.umask(0o077)
    if not folder.exists():
        folder.parent.mkdir(exist_ok=True, parents=True)
        # Work with ordinary copies, since exporting rebuilds the original
        # assembly paths and updates per-action receipts.
        if any(f.is_symlink() for f in source.rglob("*")):
            raise ValueError("A private study requires self-contained sources")
        shutil.copytree(source, folder, ignore=shutil.ignore_patterns("*.lock", "*.log"))
    os.chdir(folder)
    job = Production(read(Path("request.json")))
    assert job.key == key and WORK / job.key != folder
    model = read(Path("spec.json"))
    job.name, job.kind = model["name"], model["rig"]
    job.summary.update(films=read(source/"state.json")["films"],title=job.name,rig=job.kind)
    old = read(source / job.runfolder / "selected.json")
    assert any(x["suspect"] for x in old)
    if not (job.runfolder/"refined.json").exists():
        print("Waiting for cameras", time.asctime(), flush=True)
        with (WORK/"production.lock").open("a") as guard:
            fcntl.flock(guard, fcntl.LOCK_EX)
            print("On set",time.asctime(),flush=True)
            if all((job.runfolder/"cues"/(x['action']+"_v22.json")).is_file() for x in old if x['suspect']):
                # Existing attempts were all affected. Shoot two different
                # timings with the latest anatomy-specific direction.
                import camera_check
                names = []
                start = 23
                while any((job.runfolder/"cues"/(x['action']+f"_v{start}.json")).is_file() or
                          (job.runfolder/"cues"/(x['action']+f"_v{start+1}.json")).is_file()
                          for x in old if x['suspect']):
                    start += 2
                for v in (start,start+1):
                    names.extend(camera_check.prepare(key,old,v))
                retakes = Path("alternates.list")
                retakes.write_text("".join(s+"\n" for s in names))
                with job.camera_stage():
                    job.corrections(retakes,3)
                run(PY,HERE/"camera_check.py",key,"--versions",*range(21,start+2),"--apply")
            else:
                job.remaining_angles()
                job.commit_cameras()
            folder_eye = Path("Expressions") / key
            if (folder_eye/"evidence").is_dir():
                job.align_face(list((Path("runs")/("eyes_"+key)/"cues").glob("*.json")))
            save(job.runfolder/"refined.json",{"version":version,"source":key})
    current = read(job.runfolder/"selected.json")
    changes = {}
    for x,y in zip(old,current,strict=True):
        assert x['action']==y['action']
        if x['film']!=y['film']:
            assert x['suspect'] and x['reader']==y['reader'] and y['score']<x['score']
            changes[x['action']] = [x['score'],y['score']]
    save(Path("additional.json"),changes)
    print("Replacements",changes,flush=True)
    job.finish()


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("key")
    parser.add_argument("version")
    study(**vars(parser.parse_args()))
