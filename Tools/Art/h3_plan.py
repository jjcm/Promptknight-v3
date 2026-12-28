"""Prepare a never-published matched capture on Sabin. Run with GPU access disabled."""
import argparse
import json
import os
from pathlib import Path

import courier
import direct
import footage
import h3_study
from filmwire import require


def build(key, label, hammer, portraits):
    os.umask(0o077)
    require(os.environ.get("CUDA_VISIBLE_DEVICES") == "", "Planning only")
    require(Path.cwd() == h3_study.STUDIES / label, "Unexpected working directory")
    body = list(direct.ACTIONS) + ["swing", "skid", "clamber", "steer"]
    original, actions, faces = h3_study.copy_subject(key, label, body, portraits, True, hammer)
    require(len(actions) == len(body) == 40 and sorted(f.stem for f in actions) == sorted(body)
            and sorted(f.stem for f in faces) == sorted(portraits), "Missing camera cue")
    session = courier.read(original/"state.json")
    require(session["stage"] == "ready", "Use a finished role")
    plan = dict(actor=key, steps=2, reader=courier.read(Path("tracking.json"))["model"],
                model=footage.digest(h3_study.h3session.STAGE), body=body, portraits=portraits,
                swingArchive=hammer, travelArchive="decks01", source=session["result"],
                planned={}, shots={})
    for cue in actions+faces:
        reference = cue.parent.parent/"ref"/footage.take_name(cue)["ref"]
        require(not (cue.parent.parent/"films"/(cue.stem+".mp4")).exists(), "Unexpected footage")
        plan["planned"][cue.stem] = dict(cue=footage.digest(cue), reference=footage.digest(reference))
    Path("session.list").write_text("".join(str(p)+"\n" for p in actions))
    Path("plan.json").write_text(json.dumps(plan, indent=2)+"\n")
    print("Ready to film", session["title"], len(actions), "actions and", len(faces), "facial takes")


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("key")
    ap.add_argument("label")
    ap.add_argument("hammer", choices=("check-swing02", "check-swing03"))
    ap.add_argument("portraits", nargs="*")
    opts = ap.parse_args()
    build(opts.key, opts.label, opts.hammer, opts.portraits)
