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

def digest(path):
    with path.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()


def reader_ready(job,model,generator):
    """Recover the atomic rename after a crash, but never trust a bare .pt."""
    receipt=Path('tracking.json')
    if not receipt.exists():return False
    row=json.loads(receipt.read_bytes())
    if (row.get('generator')!=generator or row.get('actor')!=job.key or row.get('family')!=job.family
            or ('binding' in row and row['binding']!=digest(Path('binding.json')))):
        raise ValueError('Reader belongs to another binding')
    for file in (model,model.with_suffix('.training')):
        if (file.is_file() and file.stat().st_size>4 and digest(file)==row.get('model')):
            if file!=model:file.replace(model)
            return True
    raise ValueError('Missing or changed model for the tracking receipt')


def publish_reader(job,model,generator,initial):
    # The training program already renames a complete output to .training.
    # Commit its hash first so a restart can finish without training again.
    staged=model.with_suffix('.training')
    with staged.open('rb') as f:
        if os.fstat(f.fileno()).st_size<=4:raise ValueError('Incomplete reader')
        os.fsync(f.fileno())
        sha=hashlib.file_digest(f,'sha256').hexdigest()
    write(Path('tracking.json'),dict(generator=generator,model=sha,family=job.family,
          initial=initial,actor=job.key,binding=digest(Path('binding.json'))))
    staged.replace(model)


def signature(job):
    # Bind the completed camera pass to the same request, worker, primary
    # mesh, skeleton and footage list. The final solver can change weights
    # and cut points, so neither of those mutable results is a resume key.
    h=hashlib.sha256()
    h.update(json.dumps(job.request,sort_keys=True,ensure_ascii=False).encode("utf8"))
    for item in (Path("spec.json"),Path("binding.json"),job.bind/"rig.json",Path("session.list")):
        h.update(hashlib.sha256(item.read_bytes()).digest())
    for optional in (Path("tracking.json"),Path("reference.jpg"),Path("Repair/guide.png"),Path("Repair/guide.json")):
        if optional.is_file():h.update(hashlib.sha256(optional.read_bytes()).digest())
    # Recut reads these immutable observations. An interrupted fit must
    # re-enter the per-take solver, even when the camera list is unchanged.
    root=Path('runs')/job.key
    slate=[Path(line) for line in Path('session.list').read_text().splitlines() if line]
    if not slate or len(set(slate))!=len(slate):raise ValueError('Invalid motion checkpoint')
    for cue in slate:
        if cue.parent!=root/'cues' or cue.suffix!='.json':raise ValueError('Unexpected slate entry')
        slot=root/'clips'/cue.stem
        for item in (cue,root/'films'/cue.name,slot/'det.npz',slot/'fit.json',slot/'fit.npz'):
            h.update(bytes.fromhex(digest(item)))
    return dict(revision=job.summary["revision"],id=job.key,rig=job.kind,evidence=h.hexdigest())


def remember(job):
    # A freshly recorded slate needs a fresh surface pass even if its
    # tracking identity matches a previous attempt.
    Path("surface-complete.json").unlink(missing_ok=True)
    write(Path("motion-complete.json"),signature(job))


def surface_signature(job):
    # The first stretch sees original clips. Recut intentionally changes
    # them. Never feed a mix of original and recut poses back into stretch.
    # A receipt belongs to a validated motion slate and these exact weights.
    return dict(actor=job.key,revision=job.summary['revision'],
                motion=digest(Path("motion-complete.json")),
                bind=digest(job.bind/"rig.json"),
                anchors=digest(job.bind/"anchors.npz"),
                surface=digest(job.bind/"surface.npz"))


def surface_ready(job):
    marker=Path("surface-complete.json")
    if not marker.exists():return False
    # An interrupted atomic write leaves no receipt. An existing but
    # mismatched receipt indicates changed inputs or a damaged surface.
    if json.loads(marker.read_bytes())!=surface_signature(job):
        raise ValueError("Surface does not match the completed fit")
    return True


def remember_surface(job,approved):
    if surface_signature(job)!=approved:
        raise ValueError("Surface does not match the approved swing and bind")
    write(Path("surface-complete.json"),approved)


def complete(job):
    marker=Path("motion-complete.json")
    if not marker.exists():return False
    # A receipt is written after all camera, tracking and facial passes.
    # Presence alone must not authorize a mismatched model for export.
    try:return json.loads(marker.read_bytes())==signature(job)
    except (ValueError,FileNotFoundError):return False


def reuse_motion(job,previous,*,generator):
    """Reissue two matching receipts inside a private, disposable staging copy.

    Operator only. This must never turn a normal resume with mismatched
    evidence into a hit. No previous verdict, planner history or export is
    accepted by the new worker.
    """
    import footage
    revision=job.summary['revision']
    if (type(previous) is not int or not 0<previous<revision or
        any(Path(name).exists() for name in ('state.json','motion-reuse.json',
            'interventions.json','Export','Portraits','.settled.json','declined.json'))):
        raise ValueError('Need an unstarted staging copy and a newer worker')
    old=dict(job.summary,revision=previous)
    from copy import copy
    source=copy(job)
    source.summary=old
    if not complete(source) or not surface_ready(source):
        raise ValueError('Missing or invalid motion or surface receipt')
    bind=json.loads(Path('binding.json').read_bytes())
    track=json.loads(Path('tracking.json').read_bytes())
    if (bind['id']!=job.key or bind['generator']!=generator or bind['verified'] is not True
        or bind['mesh_sha256']!=digest(Path('Art/Local')/(job.key+'.glb'))
        or track['binding']!=digest(Path('binding.json')) or track['generator']!=generator
        or track['actor']!=job.key or track['family']!=job.family
        or track['model']!=digest(Path('Readers')/(job.family+'.pt'))):
        raise ValueError('Mesh or reader changed after recording')
    slate=footage.unique([Path(line) for line in Path('session.list').read_text().splitlines() if line])
    for cue in slate:
        fit=json.loads((job.runfolder/'clips'/cue.stem/'fit.json').read_bytes())
        if (not footage.delivered(cue) or fit['take']!=cue.stem or fit['role']!=job.key
            or fit['reader']!=track['model']
            or fit['film']!=digest(job.runfolder/'films'/cue.with_suffix('.mp4').name)):
            raise ValueError('Incomplete or changed recording')
    # Evidence and the approved post-stretch weights are immutable. Re-link
    # only the release and the hash of the motion receipt that carries it.
    motion=json.loads(Path('motion-complete.json').read_bytes())
    weights=json.loads(Path('surface-complete.json').read_bytes())
    write(Path('motion-complete.json'),dict(motion,revision=revision))
    write(Path('surface-complete.json'),dict(weights,revision=revision,
          motion=digest(Path('motion-complete.json'))))
    if not complete(job) or not surface_ready(job):
        raise ValueError('Cannot transfer completed motion')
    write(Path('motion-reuse.json'),dict(previous=previous,revision=revision,
        evidence=motion['evidence'],surface=weights['surface'],takes=len(slate)))
    return len(slate)
