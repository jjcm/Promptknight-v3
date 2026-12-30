"""Local generation history, independent of gameplay ownership and CDN storage.

Only a server acknowledgement can enrol an online job. Keep three successes
and three failures across both queues, plus any active work.
All paths are derived locally. Never follow links out of a skin directory.
"""
from contextlib import contextmanager, ExitStack
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import tempfile

KEEP = 3
KEY = re.compile(r"p[0-9a-f]{32}")
SHA = re.compile(r"[0-9a-f]{64}")
TERMINAL = ("ready", "failed", "canceled")
RECEIPT = ".settled.json"
CLEAN = ".trimmed.json"
# Keep playable .pns files, portraits, the final preview, metadata, logs of
# delivery and the minimum request/distribution records for idempotency.
WORK = frozenset("""
Art Binds Cache Camera Concepts Expressions Fal Inspections Plates PortraitRetries
Readers Repair Restoration Samples Stunts assets clips-480 runs retake1
fitting.pnf film.log solve.log work.log reference.jpg
""".split())
SCULPT = re.compile(r"(?:build-[0-9]+|interrupted-[0-9]+-[a-f0-9]{16})\.json")
RECOVERABLE = (OSError, ValueError, TypeError, KeyError, RuntimeError)


def require(condition):
    if not condition:
        raise ValueError("Unexpected generation history")


def folder(p):
    s = p.lstat()
    require(stat.S_ISDIR(s.st_mode) and s.st_uid == os.getuid() and p.resolve() == p)
    return s


def read(p):
    s = p.lstat()
    require(stat.S_ISREG(s.st_mode) and s.st_uid == os.getuid() and s.st_size <= 1 << 20)
    return json.loads(p.read_bytes())


def write(p, data):
    with tempfile.NamedTemporaryFile(dir=p.parent, delete=False) as stream:
        temp = Path(stream.name)
        try:
            stream.write(json.dumps(data, sort_keys=True).encode())
            stream.flush()
            os.fsync(stream.fileno())
            temp.replace(p)
            sync(p.parent)
        finally:
            temp.unlink(missing_ok=True)


def sync(root):
    fd = os.open(root, os.O_DIRECTORY | os.O_RDONLY | os.O_NOFOLLOW)
    try:
        os.fsync(fd)
    finally:
        os.close(fd)


def describe(job):
    require(KEY.fullmatch(job.name) and job.parent.name == "jobs")
    folder(job)
    f = job / "state.json"
    before = f.lstat()
    state = read(f)
    require(state["stage"] in TERMINAL)
    tag = dict(version=1, key=job.name, generated_ns=before.st_mtime_ns, stage=state["stage"])
    if state["stage"] == "ready":
        for role in ("result", "portrait"):
            require(SHA.fullmatch(state[role]))
            tag[role] = state[role]
    after = f.lstat()
    require(os.path.samestat(before, after) and before.st_mtime_ns == after.st_mtime_ns)
    return tag


def acknowledged(job):
    """Call only after the terminal tick or its exact recovery receipt."""
    tag = describe(job)
    if os.path.lexists(job / RECEIPT) and read(job / RECEIPT) == tag:
        return
    write(job / RECEIPT, tag)


def validate_output(p, expected, limit):
    folder(p.parent)
    s = p.lstat()
    require(s.st_uid == os.getuid() and stat.S_ISREG(s.st_mode) and 0 < s.st_size <= limit)
    with p.open("rb") as stream:
        require(hashlib.file_digest(stream, "sha256").hexdigest() == expected)


def outputs(job, tag):
    if tag["stage"] == "ready":
        validate_output(job / "Export" / (job.name + ".pns"), tag["result"], 44 << 20)
        validate_output(job / "Portraits" / (job.name + ".png"), tag["portrait"], 2 << 20)


def claim_keys(settings):
    protected = set()
    for lane in ("free", "rapid"):
        path = settings / (lane + "-claim.json")
        if os.path.lexists(path):
            key = read(path)["id"]
            require(KEY.fullmatch(key))
            protected.add(key)
    return protected


@contextmanager
def exclusive(path, directory=False):
    flags = os.O_RDONLY | os.O_NOFOLLOW | (os.O_DIRECTORY if directory else os.O_CREAT)
    fd = os.open(path, flags, 0o600)
    try:
        s = os.fstat(fd)
        require(s.st_uid == os.getuid() and (stat.S_ISDIR if directory else stat.S_ISREG)(s.st_mode))
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield
    finally:
        os.close(fd)


def sculpts(job, cache):
    """Only exact pairs of the generator's private build receipts own a sculpt."""
    found = {}
    for entry in job.iterdir():
        if not SCULPT.fullmatch(entry.name):
            continue
        record = read(entry)
        ident = record["id"]
        require(re.fullmatch(r"[a-f0-9]{16}", ident) and record["name"] == job.name
                and record["action"] == "prop" and record["host"] in ("sabin", "j@sabin", "dedicated-rapid"))
        path = cache / ident
        # A previous pass can have finished removing the scratch copy.
        if not os.path.lexists(path):
            continue
        folder(cache)
        folder(path)
        require(read(path / "job.json") == record)
        found[path] = record
    return found


def work_items(job):
    for p in job.iterdir():
        if p.name in WORK:
            yield p
    export = job / "Export"
    if os.path.lexists(export):
        folder(export)
        for f in export.iterdir():
            if f.suffix in (".glb", ".gltf", ".bin", ".npz", ".npy", ".fbx"):
                yield f


def check_tree(p, device):
    """Reject other owners, mount points, sockets and external hard links."""
    s = p.lstat()
    require(s.st_dev == device and s.st_uid == os.getuid())
    if stat.S_ISLNK(s.st_mode):
        return
    if stat.S_ISREG(s.st_mode):
        require(s.st_nlink == 1)
        return
    require(stat.S_ISDIR(s.st_mode) and not os.path.ismount(p))
    for item in p.iterdir():
        check_tree(item, device)


def discard(p):
    if stat.S_ISDIR(p.lstat().st_mode):
        require(shutil.rmtree.avoids_symlink_attacks)
        shutil.rmtree(p)
    else:
        p.unlink()


def release_sculpt(p, record):
    # Keep job.json until all other files are gone. An interrupted sweep
    # can validate the pair again regardless of the previous stopping point.
    require(read(p / "job.json") == record)
    for f in p.iterdir():
        if f.name != "job.json":
            discard(f)
    (p / "job.json").unlink()
    p.rmdir()


def plan(jobs):
    folder(jobs)
    receipts = {}
    trimmed = set()
    for job in jobs.iterdir():
        if not KEY.fullmatch(job.name):
            continue
        folder(job)
        receipt = job / RECEIPT
        if not os.path.lexists(receipt):
            continue
        tag = read(receipt)
        require(tag == describe(job))
        receipts[job] = tag
        if os.path.lexists(job / CLEAN) and read(job / CLEAN) == tag:
            trimmed.add(job)
    # A failed fit must survive the poll which reported it. Keep the
    # two histories independent across both lanes. Already retired sources
    # (including pre-upgrade failures) cannot fill a slot on restart.
    kept = set()
    for stage in ("ready", "failed"):
        newest = sorted((p for p,t in receipts.items() if t["stage"] == stage and p not in trimmed),
                        key=lambda p: (receipts[p]["generated_ns"],p.name), reverse=True)
        kept.update(newest[:KEEP])
    return kept, {p:t for p,t in receipts.items() if p not in kept and p not in trimmed}


def clean_one(job, tag, settings, cache):
    with ExitStack() as stack:
        for lock in ("entry.lock", "run.lock"):
            stack.enter_context(exclusive(job / lock))
        require(job.name not in claim_keys(settings))
        require(read(job / RECEIPT) == describe(job) == tag)
        outputs(job, tag)
        targets = list(work_items(job))
        extra = sculpts(job, cache)
        for p in [*targets, *extra]:
            check_tree(p, p.parent.stat().st_dev)
        require(job.name not in claim_keys(settings) and describe(job) == tag)
        for p, record in extra.items():
            release_sculpt(p, record)
        for p in targets:
            discard(p)
        outputs(job, tag)
        require(not list(work_items(job)) and not sculpts(job, cache))
        write(job / CLEAN, tag)
        return len(extra)


def sweep(root, settings):
    """One order per outcome, one writer. Both lanes retry missed work at idle."""
    jobs = root / "jobs"
    cache = root.parent / "sabin-assets"
    folder(jobs)
    with exclusive(jobs, directory=True):
        kept, pending = plan(jobs)
        active = claim_keys(settings)
        totals = dict(retained=len(kept), trimmed=0, sculpts=0, deferred=0)
        for job, tag in pending.items():
            if job.name in active:
                totals["deferred"] += 1
                continue
            try:
                totals["sculpts"] += clean_one(job, tag, settings, cache)
                totals["trimmed"] += 1
            except RECOVERABLE:
                # A changing or busy directory is never a reason to fail
                # another user's delivery or to clear their claim.
                totals["deferred"] += 1
        return totals


def inventory(jobs, *, titles=False):
    """Report only the two retained histories. Never sweep or read user prompts."""
    from datetime import datetime, timezone
    kept, _ = plan(jobs)
    result = {"ready": [], "failed": []}

    def available(p):
        try:
            meta = p.lstat()
            return stat.S_ISREG(meta.st_mode) and meta.st_size > 0 and p.resolve() == p
        except FileNotFoundError:
            return False

    for job in kept:
        tag = read(job / RECEIPT)
        require(tag == describe(job))
        t = tag["generated_ns"]
        row = dict(completed=datetime.fromtimestamp(t / 1e9, timezone.utc).isoformat(),
                   mesh=available(job / "Art" / "Local" / (job.name + ".glb")),
                   bind=available(job / "Binds" / "Local" / job.name / "surface.npz"),
                   films=0)
        for role in (job.name, "eyes_" + job.name):
            films = job / "runs" / role / "films"
            if os.path.lexists(films):
                folder(films)
                row["films"] += sum(available(p) for p in films.glob("*.mp4"))
        if titles:
            title = read(job / "state.json").get("title")
            if not title and available(job / "spec.json"):
                title = read(job / "spec.json").get("name")
            if isinstance(title, str):
                row["title"] = "".join(c for c in title if c.isprintable())[:64]
        result[tag["stage"]].append((t, job.name, row))

    return {stage: [r for _, _, r in sorted(items, reverse=True)] for stage, items in result.items()}


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description="List retained skin sources without changing any files.")
    parser.add_argument("--jobs", type=Path, default=Path.home() / "demoBuild/prompts-night/jobs")
    parser.add_argument("--titles", action="store_true", help="Include skin names for local operator review")
    args = parser.parse_args()
    print(json.dumps(inventory(args.jobs.absolute(), titles=args.titles), indent=2))
