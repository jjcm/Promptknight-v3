"""Recover the Sabin camera sheets from the precise edition used in a build."""

import argparse
import json
import os
from pathlib import Path
import re
import sys

import dailies
from provenance import read, require

ROOT = Path(__file__).resolve().parents[2]


def prepare(record):
    alias, key = record["skin"], record["source"]
    for name in alias, key:
        require(re.fullmatch(r"[a-z0-9_]{3,36}", name) is not None, "Invalid actor")
    receipts = sorted(
        (ROOT / "Tests/Editions").glob("*/*/Export/" + key + ".sources.json")
    )
    # New guest trials can come straight from production, or a reviewed
    # re-shoot. Never combine cameras from one session with another rig.
    receipts.extend(sorted(ROOT.parent.glob(
        "check-*/Tests/Editions/*/" + alias + "/Export/" + key + ".sources.json"
    )))
    if re.fullmatch("p[0-9a-f]{32}", key):
        relative = Path(key) / "Export" / (key + ".sources.json")
        receipts.extend(sorted((ROOT.parent / "studies").glob("*/" + str(relative))))
        # A directed take is stored under its session name rather than
        # a fresh skin ID. Match the receipt and rig by digest below.
        receipts.extend(sorted((ROOT.parent / "studies/reshoots").glob(
            "*/Export/" + key + ".sources.json"
        )))
        live = ROOT.parent / "jobs" / relative
        if live.is_file():
            receipts.append(live)
    for path in receipts:
        info = read(path)
        if info["bundle_sha256"] != record["bundle"]:
            continue
        require(info["key"] == key, "Unexpected performance")
        require(
            dailies.digest(path.with_name(key + ".glb")) == record["glb"],
            "Different rig",
        )
        os.chdir(path.parent.parent)
        dailies.publish(key, alias=alias, out=ROOT / "Tests/SourceGallery")
        return
    raise RuntimeError("Missing original working files for " + alias)


if __name__ == "__main__":
    for record in json.load(sys.stdin):
        prepare(record)
