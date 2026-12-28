"""Expand a TRELLIS.2 tracking library with a reviewed, cold-trained test skin.

Run manually on the studio machine with the explicit IDs of our test rigs.
Private player jobs are never enrolled by the worker.
"""

import argparse, json, re, shutil, tempfile
from pathlib import Path

from learn import digest, read, save
from readers import family, FAMILIES


def require(test, message):
    if not test:
        raise ValueError(message)


def collect(root, key):
    require(re.fullmatch(r"p[0-9a-f]{32}", key), "Unknown studio asset")
    job = root / "jobs" / key
    state = read(job / "state.json")
    model = read(job / "tracking.json")
    bind = read(job / "binding.json")
    kind = family(read(job / "Binds/Local" / key / "rig.json")["spec"])
    require(
        state["stage"] == "ready" and state["films"] >= 36 and state["revision"] >= 10,
        "Incomplete performance",
    )
    require(
        model["actor"] == bind["id"] == key and model["initial"] is None,
        "Require original cold training",
    )
    require(
        state["generator"] == model["generator"] == bind["generator"] == "TRELLIS.2"
        and bind["verified"],
        "Generator mismatch",
    )
    require(kind in FAMILIES.values() and model["family"] == kind, "Layout mismatch")
    reader = job / "Readers" / (kind + ".pt")
    mesh = job / "Art/Local" / (key + ".glb")
    rig = job / "Binds/Local" / key / "rig.json"
    require(
        bind["mesh_sha256"] == digest(mesh) and read(rig)["spec"]["id"] == key,
        "Mismatched actor",
    )
    require(model["model"] == digest(reader), "Unexpected checkpoint")
    samples = job / "Samples" / kind
    n = len(list(samples.glob("*_meta.json")))
    require(n >= 1728, "Missing paired examples")
    log = (job / "work.log").read_text(errors="replace")
    scores = re.findall(
        r"epoch (\d+) val mean px error \(layout pixels\) front ([0-9.]+) side ([0-9.]+)",
        log,
    )
    require(
        scores and len(scores) >= 17 and ("saved Readers/" + kind + ".partial") in log,
        "Incomplete validation",
    )
    epochs = int(scores[-1][0]) + 1
    err = [float(q) for q in scores[-1][1:]]
    require(epochs >= 17 and max(err) < 5.0, "Layout outside tolerance")
    # The conform and arm pass can change vertex weights after calibration.
    # Bind records the digest before training. Do not substitute final weights.
    source = dict(
        actor=key,
        source=bind["mesh_sha256"],
        geometry=bind["bind_sha256"],
        skeleton=digest(rig),
        layout=digest(samples / "labels.json"),
    )
    entry = dict(
        generator="TRELLIS.2",
        actors=[source],
        poses=n,
        epochs=epochs,
        held_out_pixel_error=err,
        sha256=model["model"],
    )
    return kind, reader, entry


def build(previous, revision, keys):
    for label in (previous, revision):
        require(re.fullmatch("trellis[0-9]+", label), "Unknown edition")
    require(previous != revision, "Choose a fresh edition")
    root = Path(__file__).resolve().parents[3]
    src = root / "practice" / previous / "Readers"
    out = src.parent.parent / revision
    old = read(src / "lineage.json")
    require(old["revision"] == previous, "Source revision mismatch")
    archive = {}
    for name, entry in old["models"].items():
        require(
            name in FAMILIES.values() and entry["generator"] == "TRELLIS.2",
            "Unexpected source family",
        )
        require(
            all("_meshy" not in a["actor"] for a in entry["actors"]), "Mixed origin"
        )
        path = src / (name + ".pt")
        require(digest(path) == entry["sha256"], "Damaged base checkpoint")
        archive[name] = (path, entry)
    for key in keys:
        name, path, entry = collect(root, key)
        require(name not in archive, "Family already included")
        archive[name] = (path, entry)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        dest = Path(tmp) / "Readers"
        dest.mkdir()
        for name, (path, entry) in archive.items():
            target = dest / (name + ".pt")
            shutil.copyfile(path, target)
            require(digest(target) == entry["sha256"], "Bad copy")
            print(name, entry["poses"], entry["held_out_pixel_error"], flush=True)
        save(
            dest / "lineage.json",
            dict(revision=revision, models={k: v[1] for k, v in archive.items()}),
        )
        out.mkdir()
        dest.rename(out / "Readers")


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("previous")
    ap.add_argument("revision")
    ap.add_argument("keys", nargs="+")
    build(**vars(ap.parse_args()))
