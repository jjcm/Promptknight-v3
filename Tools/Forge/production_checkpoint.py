"""Crash-safe, per-request checkpoints. Stored with the private render, never in a skin."""
from contextlib import contextmanager
import hashlib
import json
import os
from pathlib import Path
import tempfile


@contextmanager
def pending(path):
    """Leave the last complete file in place if a write or fsync fails."""
    path=Path(path)
    with tempfile.NamedTemporaryFile(dir=path.parent,prefix="."+path.name+".",suffix=".part",delete=False) as f:
        temp=Path(f.name)
        try:
            yield f
            f.flush()
            os.fsync(f.fileno())
        except BaseException:
            temp.unlink(missing_ok=True)
            raise
    try:
        temp.replace(path)
        handle=os.open(path.parent,os.O_RDONLY)
        try:os.fsync(handle)
        finally:os.close(handle)
    finally:
        temp.unlink(missing_ok=True)


def write(path,value):
    with pending(path) as f:
        f.write(json.dumps(value,indent=2,ensure_ascii=False).encode("utf8"))


def signature(job):
    # Bind the completed camera pass to the same request, worker, primary
    # mesh, skeleton and footage list. The final solver can change weights
    # and cut points, so neither of those mutable results is a resume key.
    h=hashlib.sha256()
    h.update(json.dumps(job.request,sort_keys=True,ensure_ascii=False).encode("utf8"))
    for item in (Path("spec.json"),Path("binding.json"),job.bind/"rig.json",Path("session.list")):
        h.update(hashlib.sha256(item.read_bytes()).digest())
    for optional in (Path("tracking.json"),Path("reference.jpg")):
        if optional.is_file():h.update(hashlib.sha256(optional.read_bytes()).digest())
    return dict(revision=job.summary["revision"],id=job.key,rig=job.kind,evidence=h.hexdigest())


def remember(job):
    write(Path("motion-complete.json"),signature(job))


def complete(job):
    marker=Path("motion-complete.json")
    if not marker.exists():return False
    # A receipt is written after all camera, tracking and facial passes.
    # Presence alone must not authorize a mismatched model for export.
    try:return json.loads(marker.read_bytes())==signature(job)
    except (ValueError,FileNotFoundError):return False
