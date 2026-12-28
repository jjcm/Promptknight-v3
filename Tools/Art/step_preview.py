"""Build a private Unreal comparison using the original and refilmed bundles."""
from pathlib import Path
import argparse
import hashlib
import json
import re
import shutil

ROOT = Path(__file__).resolve().parents[2]
QA = ROOT / "Saved/QA"
DEST = ROOT / "Proof/Validation/Timing/Steps"
STUDY = QA / "Steps05"
# Gameplay seconds at 60Hz, identical camera, speed and phase origin.
CUTS = [
    ("idle", 114, 0, -18, 8, 1.04, "clean", 32),
    ("sprint", 129, 0, -70, 11, 1.04, "clean", 50),
    ("slide_hammer", 144, 2, -49, 7, 1.02, "clean", 26),
    ("wall_pull", 144, 2, -70, 14, 1.0, "clean", 18),
    ("swing", 108, 0, -37, 11, 1.04, "clean", 41),
    ("aim_rifle", 121, 2, -51, 8, 1.10, "clean", 15),
    ("reload_smg", 87, 1, -20, 15, 1.09, "clean", 10),
    ("glide", 135, 0, -16, 14, 1.08, "clean", 28),
    ("steer", 210, 0, -22, 11, 1.05, "clean", 47),
    ("win", 228, 0, -19, 9, 1.04, "clean", 37),
]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def runtime_sources(study, actor, rig, films, post=None):
    """Resolve the actual chosen movie, including mallet and gait reshoots.

    The matching study always compares the original pair on each side. A
    production export can choose a later take. Never credit its first shot.
    """
    if post is None and (study / "base" / "post.json").is_file():
        # A freshly filmed four-step control can need a reshoot of its own.
        post = json.loads((study / "base" / "post.json").read_bytes())
        assert post["steps"] == 4 and post["bundle"] == rig["sha256"]
    chosen = {k: {**record, "selected": k} for k, record in films.items()}
    selected = rig["mallet"]
    expected = {c["take"].split("_v")[0]: c["digest"] for c in rig["tracks"].values()}
    expected["swing"] = selected["film"]
    expected.update({k: v["film"] for k, v in rig["travel"]["takes"].items()})
    assert len(expected) == 40
    for take, movie in expected.items():
        if chosen[take]["movie"] == movie:
            continue
        if post is not None:
            alternates = [s for p in post["passes"] for s in p["shots"] if s["sha256"] == movie]
            shot, = alternates
            version = Path(shot["path"]).stem
            assert Path(shot["path"]) == Path("runs") / actor / "cues" / (version + ".json")
            assert post["films"][version] == movie
            seconds = shot["seconds"]
        else:
            assert take == "swing"
            version = selected["take"]
            source = study / "selected"
            meta = json.loads((source / (version + ".json")).read_bytes())
            assert meta["role"] == actor and meta["name"] == version and meta["action"] == take
            assert meta["frames"] == 124 and meta["steps"] == 4
            assert digest(source / (version + ".mp4")) == movie
            prefix = "Finished runs/" + actor + "/films/" + version + ".mp4 "
            entry, = [x for x in (source / "camera.log").read_text().splitlines() if x.startswith(prefix)]
            seconds = float(re.search(r" in ([\d.]+) s\. Peak", entry).group(1))
        assert re.fullmatch(take + "_v[0-9]+", version)
        assert 0 < seconds < 120
        chosen[take] = dict(selected=version, seconds=seconds, movie=movie)
    assert chosen["swing"]["selected"] == selected["take"]
    for clip in rig["tracks"].values():
        assert clip["digest"] == chosen[clip["take"].split("_v")[0]]["movie"]
    return chosen


def prepare_bank(bank, bundle, actor, rig, expected):
    target = bank / "Skins" / bundle.name
    target.parent.mkdir(exist_ok=True, parents=True)
    if not target.is_file():
        shutil.copy2(bundle, target)
    assert digest(target) == expected
    plan = []
    for clip, frames, weapon, yaw, pitch, zoom, view, arc in CUTS:
        if rig["form"] == "hover":
            if clip == "wall_pull":
                yaw, pitch, arc = -112, 22, 24
            if clip in {"slide_hammer","swing","aim_rifle","wall_pull"}:
                zoom = .88
            elif clip in {"glide","reload_smg"}:
                zoom = .94
        if rig["form"] == "quadruped":
            # Room ahead of the muzzle in the side-by-side crop.
            # View the mantle from the approach side of the wall.
            if clip == "aim_rifle":
                zoom = .82
            elif clip == "sprint":
                zoom = .96
            elif clip == "wall_pull":
                yaw, pitch, arc = -114, 20, 24
        if rig["form"] == "radial":
            # Arms fan out well beyond the head. Keep the outermost tips
            # inside each 960 px view, including the recovery from a leap.
            if clip == "wall_pull":
                yaw, pitch, arc = -114, 20, 24
            elif clip in {"idle", "sprint", "aim_rifle", "reload_smg", "win"}:
                zoom = .82
            elif clip == "glide":
                zoom = .84
            else:
                zoom = .92
        if rig["form"] == "crawler":
            if clip == "wall_pull":
                yaw, pitch, arc = -114, 20, 24
            elif clip == "sprint":
                zoom = .79
            elif clip == "aim_rifle":
                zoom = .73
            elif clip == "reload_smg":
                yaw, zoom, arc = -55, .79, 22
            elif clip == "swing":
                yaw, zoom, arc = -69, 1.06, 25
            elif clip == "glide":
                zoom = .84
            else:
                zoom = .93
        if rig["form"] == "serpent":
            # Bias the angle to see the grip clear the upper coil.
            # Keep the last tail joint inside the review crop.
            if clip == "wall_pull":
                yaw, pitch, arc = -110, 20, 25
            elif clip == "swing":
                yaw, pitch, arc = -64, 12, 36
            elif clip == "reload_smg":
                yaw, zoom, arc = -42, .90, 20
            elif clip == "aim_rifle":
                zoom = .84
            elif clip in {"sprint", "slide_hammer", "glide"}:
                zoom = .84
            else:
                zoom = .92
        plan.append(dict(actor=actor, clip=clip, count=frames, gun=weapon, angle=yaw, pitch=pitch,
                         zoom=zoom, view=view, arc=arc, warmup=72 if not plan else 9))
    (bank / "plan.json").write_text(json.dumps(plan, indent=2) + "\n")
    print(bank.name, rig["bones"], "bones", sum(c["count"] for c in plan), "samples")


def stage(label, trial, batch, study=STUDY):
    data = json.loads((study / "result.json").read_bytes())
    post = json.loads((study / trial / "post.json").read_bytes())
    actor = data["actor"]
    new = study / trial / "Export"
    old = study / "base" if data.get("travelArchive") else QA / "hazel/Skins"
    assert post["steps"] == data["steps"] == 2 and actor == post["role"]
    assert post["base"] == data["source"]
    before = json.loads((study / "matched.json").read_bytes())
    assert set(before) == set(data["shots"])
    assert len(data["body"]) == len(set(data["body"])) == 40
    if data["portraits"]:
        assert set(data["portraits"]) in ({"blink", "glance"}, {"blink", "glance", "breath", "cheer"})
    else:
        for folder in (old, new):
            state = json.loads((folder / (actor + ".socket.json")).read_bytes())
            assert state["enabled"] is False, "Portrait cues missing"
    assert set(before) == set(data["body"]) | set(data["portraits"])
    original = post["base"]
    if data.get("travelArchive"):
        # Refit contains the original four-step clips with the later three travel shots.
        original = json.loads((old / (actor + ".json")).read_bytes())["sha256"]
    sources = []
    for folder, expected, suffix in ((old, original, "four"), (new, post["bundle"], "two")):
        bank = QA / (label + suffix)
        rig = json.loads((folder / (actor + ".json")).read_bytes())
        bundle = folder / (actor + ".pns")
        assert rig["id"] == actor and len(rig["tracks"]) == 51 and not rig["fallback"]
        assert digest(bundle) == rig["sha256"] == expected
        films = data["shots"] if folder == new else before
        sources.append(runtime_sources(study, actor, rig, films, post if folder == new else None))
        assert len(rig["travel"]["takes"]) == 3
        prepare_bank(bank, bundle, actor, rig, expected)
    if batch:
        return
    assert post["bytes"] == (new / (actor + ".pns")).stat().st_size
    target = DEST if study == STUDY else DEST / actor
    target.mkdir(parents=True, exist_ok=True)
    (target / "Post.json").write_text(json.dumps(post, indent=2)+"\n")
    return sources


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("label")
    parser.add_argument("--trial", default="review04")
    parser.add_argument("--draft", action="store_true")
    parser.add_argument("--study", type=int, default=5)
    args = parser.parse_args()
    stage(args.label, args.trial, args.draft, QA / f"Steps{args.study:02d}")
