"""One-shot recovery for rejected geometry after an improvement to casting.

Run inside the desired studio release on Sabin. Never changes a running,
safety-declined, fitted or published job. The original request, identity and
design persist. The rejected drawings and failed geometry remain inspectable.
"""
import argparse, fcntl, os, re, shutil
from pathlib import Path
import courier, produce

def cached_inputs(folder,key):
    """Verify the individual design, worker and reconstruction receipts.

    For an operator-run fit upgrade only. Geometry stays under the original
    asset job. The production worker rechecks it on every subsequent read.
    """
    choices=courier.read(folder/"choices.json")
    order=choices["order"]
    if sorted(order)!=[1,2,3]:raise ValueError("Expected three concept plates")
    files=[folder/"choices.json",folder/"Concepts",*sorted(folder.glob("build-*.json"))]
    if len(files)<3 or any(f.is_symlink() for f in files) or any(
            not f.is_file() or f.is_symlink() for f in (folder/"Concepts").iterdir()):
        raise ValueError("Incomplete or indirect input cache")
    for i,item in enumerate(files[2:]):
        job=courier.read(item)
        idx=order[i%len(order)]
        seed=choices["plates"][str(idx)]["seed"]+7963*(i//len(order))
        if (item.name!=f"build-{i}.json" or i>=4 or not re.fullmatch("[0-9a-f]{16}",job["id"]) or
                job["name"]!=key or job["action"]!="prop" or job["seed"]!=seed or job["concept"]["choice"]!=idx):
            raise ValueError("Reconstruction does not belong to this design")
        build=produce.HOME/"demoBuild/sabin-assets"/job["id"]
        if (build.is_symlink() or courier.read(build/"job.json")!=job or
                job["inputs"]["source.png"]!=produce.sha(folder/f"Concepts/{idx}.png") or
                job["inputs"]["prompt.txt"]!=produce.sha(folder/f"Concepts/{idx}.txt") or
                job["installed_worker"]!=produce.sha(produce.ROOT/"Skill/worker.py") or
                job["sculpt_source"]!=produce.sha(produce.process.CAP/"understory/sculpt.py") or
                job["worker_sha256"]!=produce.sha(build/"worker.py")):
            raise ValueError("Input or producer changed since reconstruction")
        produce.validate_sculpt(build,key)
    return files


def restage(key,reuse_sculpts=False):
    folder = courier.WORK / courier.validate(dict(id=key))
    os.umask(0o077)
    with (folder/"entry.lock").open("a") as entry, (folder/"run.lock").open("a") as job:
        for guard in (entry,job):
            fcntl.flock(guard,fcntl.LOCK_EX|fcntl.LOCK_NB)
        source=courier.read(folder/"request.json")
        assert source==courier.spec(source) and source["id"]==key
        state=courier.read(folder/"state.json")
        if (state.get("stage")!="failed" or state.get("films") or state.get("revision",0)>=produce.REVISION or
            not state.get("message","").startswith("This shape did not fit the rig")):
            raise ValueError("Only a rejected, unfilmed rig from an earlier revision can be restaged")
        retain={"entry.lock","run.lock","request.json","state.json","spec.json"}
        assert (folder/"spec.json").is_file()
        assert not any((folder/k).exists() for k in ("Export","binding.json","fitting.pnf","runs","declined.json"))
        keep=cached_inputs(folder,key) if reuse_sculpts else []
        archive=courier.ROOT.parent/"studies"/("early"+str(state["revision"]))/key
        archive.mkdir(parents=True,exist_ok=False)
        for k in ("request.json","state.json","spec.json"):
            courier.save(archive/k,courier.read(folder/k))
        entries=[f for f in folder.iterdir() if f.name not in retain]
        assert all(not f.is_symlink() for f in entries)
        try:
            for f in keep:
                if f.is_dir():shutil.copytree(f,archive/f.name)
                else:shutil.copy2(f,archive/f.name)
            for f in entries:
                if f not in keep:f.rename(archive/f.name)
            courier.save(folder/"state.json",dict(revision=produce.REVISION,stage="queue",films=0,
                         generator=produce.GENERATOR,fraction=0.,message="Waiting for a new fitting"))
        except Exception:
            for f in entries:
                if not f.exists() and (archive/f.name).exists():(archive/f.name).rename(f)
            raise
        fcntl.flock(job,fcntl.LOCK_UN)
        courier.start(folder)
        print("Retained rejected shapes in",archive)

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("key")
    parser.add_argument("--reuse-sculpts",action="store_true",
                        help="Refit verified geometry from the same design and worker")
    restage(**vars(parser.parse_args()))
