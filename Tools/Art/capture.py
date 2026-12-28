"""Build the capture viewer and audit each portable source recording."""

import json, base64, hashlib, argparse, struct, math, re
from pathlib import Path
from measure import NOTES, digest, read, PROOF, REPORTS

HERE = Path(__file__).resolve().parent


def verify(path, source, key, ref):
    data = path.read_bytes()
    assert hashlib.sha256(data).hexdigest() == ref["data"]
    assert data.startswith(b"window.NightCapture(") and data.endswith(b")\n")
    info = json.loads(data[len("window.NightCapture(") : -2])
    assert info["skin"] == key and info["source"] == source
    movie = base64.b64decode(info["movie"], validate=True)
    assert hashlib.sha256(movie).hexdigest() == ref["video"]
    a, n = info["config"]
    assert 7 <= n < 2048 and movie[a - 4 : a] == b"avcC" and movie[a] == 1
    assert sorted(p[0] for p in info["packet"]) == list(range(124))
    for f, o, l, i in info["packet"]:
        assert 0 <= o < o + l <= len(movie) and i in (0, 1)
    keys = info["keys"]
    assert len(set(keys)) == len(keys)
    assert all(0 <= v < len(keys) for e in info["edges"] for v in e)
    assert len(base64.b64decode(info["uv"], validate=True)) == 124 * 2 * len(keys) * 8
    assert len(base64.b64decode(info["confidence"], validate=True)) == 124 * 2 * len(
        keys
    )
    assert (
        info["median_residual"] == ref["error"] and info["max_retime"] == ref["retime"]
    )
    return len(movie), len(keys)


def build(partial=False, guests=False, output="Capture"):
    library = []
    reports = []
    actors = [(actor, kind, pick, None) for actor, (kind, pick, _) in NOTES.items()]
    if guests:
        for row in (
            (PROOF.parent / "Content/Wardrobe/Samples.pnt").read_text().splitlines()
        ):
            actor, title, kind, _ = row.split("\t")
            assert re.fullmatch("guest_[a-z0-9_]{2,25}", actor)
            actors.append((actor, kind, "local", title))
    for actor, kind, pick, guest in actors:
        stage = PROOF / "Studio" / (actor + ("_Solo.json" if guest else "_Pair.json"))
        if partial and not stage.exists():
            continue
        pair = read(stage)
        assert pair["actor"] == actor and pair["fps"] == 60
        assert pair["sha256"] == digest(stage.with_suffix(".mp4"))
        shots = [s for s in pair["shots"] if s["clip"] != "drive"]
        assert len(shots) == 51
        takes = {}
        glb = None
        for suffix in [""] if guest else ["", "_meshy"]:
            key = actor + suffix
            folder = PROOF / "Captures" / key
            if partial and not (folder / "index.json").exists():
                continue
            index = read(folder / "index.json")
            bank = read(
                REPORTS / "Live" / key[6:] / "bundle.json"
                if guest
                else REPORTS / "Bundles" / (key + ".json")
            )
            ledger = read(REPORTS / "Performances" / key / "edition.json")
            assert index["bundle"] == bank["sha256"] == ledger["bundle"]
            assert (
                pair["inputs"][key]
                == ledger["installed"]
                == digest(PROOF.parent / "Content/Wardrobe" / (key + ".pns"))
            ), key
            if guest:
                model = PROOF.parent / "Art/Live" / (ledger["source"] + ".glb")
                assert bank["id"] == ledger["source"] and digest(model) == ledger["glb"]
                glb = "../Art/Live/" + model.name
            assert (
                set(index["cuts"]) == set(bank["tracks"]) == {s["clip"] for s in shots}
            )
            assert len(index["takes"]) == 36
            for cut, detail in index["cuts"].items():
                assert detail["source"] == bank["tracks"][cut]["take"]
                assert detail["loop"] == bool(
                    next(s["loops"] for s in shots if s["clip"] == cut)
                )
                assert len(detail["frames"]) == bank["tracks"][cut]["frames"]
                assert (
                    index["takes"][detail["source"]]["video"]
                    == bank["tracks"][cut]["digest"]
                )
                assert (
                    all(0 <= round(t) < 124 for t in detail["frames"])
                    and len(detail["frames"]) > 1
                )
            for name, info in index["takes"].items():
                assert re.fullmatch("[a-z0-9_]+", name)
                length, count = verify(folder / (name + ".js"), name, key, info)
                reports.append(
                    dict(skin=key, source=name, bytes=length, keys=count, **info)
                )
            print(
                key,
                "36 verified takes",
                max(max(t["error"]) for t in index["takes"].values()),
                "px",
                flush=True,
            )
            takes[key] = index
        if takes:
            library.append(
                dict(
                    actor=actor,
                    pick=pick,
                    kind=kind,
                    title=guest or actor.capitalize(),
                    glb=glb,
                    movie=stage.with_suffix(".mp4").name,
                    shots=shots,
                    takes=takes,
                )
            )
    assert library and (
        partial or len(reports) == 360 + (len(actors) - len(NOTES)) * 36
    )
    assert len(set(r["video"] for r in reports)) == len(reports)
    if output == "Capture":
        (REPORTS / "Cameras.json").write_text(json.dumps(reports, indent=2) + "\n")
    style = (
        (HERE / "comparison.html")
        .read_text()
        .split("<style>", 1)[1]
        .split("</style>", 1)[0]
    )
    template = (HERE / "capture.html").read_text()
    page = template.replace("%%CSS%%", style).replace(
        "%%ARCHIVE%%", json.dumps(library, separators=(",", ":")).replace("</", "<\\/")
    )
    assert re.fullmatch(r"[A-Z][a-zA-Z0-9]{1,25}", output)
    (PROOF / (output + ".html")).write_text(page)
    print(
        len(reports),
        "source films,",
        sum(len(v["takes"]) * 51 for v in library),
        "clips",
    )


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("--partial", action="store_true")
    p.add_argument("--guests", action="store_true")
    p.add_argument("--output", default="Capture")
    build(**vars(p.parse_args()))
