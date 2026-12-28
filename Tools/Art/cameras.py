"""Sync raw H3 recording packets for the exact installed client editions."""

import argparse
import json
import re
import subprocess

from measure import ROOT, REPORTS, PROOF, NOTES, digest, read


def rebuild(skins, host):
    assert re.fullmatch("[a-zA-Z0-9_@.-]+", host) and not host.startswith("-")
    studio = "demoBuild/prompts-night/cast01"
    code = (
        "cd "
        + studio
        + ' && export OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 PYTHONDONTWRITEBYTECODE=1 && nice -n 12 "$HOME"/code/TRELLIS.2/.venv/bin/python -u Tools/Forge/theater.py'
    )
    batch = []
    for key in skins:
        assert re.fullmatch("[a-z0-9_]+", key)
        row = read(REPORTS / "Performances" / key / "edition.json")
        assert row["skin"] == key and row["installed"] == digest(
            ROOT / "Content/Wardrobe" / (key + ".pns")
        )
        batch.append(row)
    subprocess.run(
        ["ssh", "-o", "BatchMode=yes", host, code],
        check=True,
        input=json.dumps(batch).encode(),
    )
    for row in batch:
        key = row["skin"]
        dest = PROOF / "Captures" / key
        dest.mkdir(exist_ok=True, parents=True)
        subprocess.run(
            [
                "rsync",
                "-ac",
                host + ":" + studio + "/Tests/SourceGallery/" + key + "/",
                str(dest) + "/",
            ],
            check=True,
        )
        assert read(dest / "index.json")["bundle"] == row["bundle"]
        print("Verified", key, row["bundle"][:15], flush=True)


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("skins", nargs="*")
    p.add_argument("--host", default="sabin")
    a = p.parse_args()
    rebuild(a.skins or [k + s for k in NOTES for s in ("", "_meshy")], a.host)
