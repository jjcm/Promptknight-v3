"""Reassemble a pre-melee four-step control from that actor's real films.

Run on Sabin in an unused study. This only reads existing observations,
cuts their curves and restores the source receipts. No inference or live
jobs. The two-step treatment must use these exact cameras and reader.
"""
import argparse
import json
import os
from pathlib import Path
import shutil

import courier
import direct
import footage
from filmwire import require
import h3_study
import h3_compare
import process
import stunts


def restore(key, study, swings, portraits):
    os.umask(0o077)
    require(os.environ.get("CUDA_VISIBLE_DEVICES")=="", "Run this CPU-only")
    require(Path.cwd()==h3_study.STUDIES/study, "Use a private study")
    body=list(direct.ACTIONS)+["swing","skid","clamber","steer"]
    require(set(body[-3:])==set(stunts.TAKES) and len(body)==40,"Unknown clip set")
    old, shots, faces=h3_study.copy_subject(key,study,body,portraits,True,swings)
    sets={"swing":courier.WORK.parent/swings}
    sets.update({a:h3_study.STUDIES/"decks01" for a in stunts.TAKES})
    reader=courier.read(Path("tracking.json"))["model"]
    info=dict(actor=key,steps=4,body=body,portraits=portraits,shots={},reader=reader,
              source=courier.read(old/"state.json")["result"],
              restored=True,travelArchive="decks01",swingArchive=swings)
    for cue in shots+faces:
        run=cue.parent.parent
        base=sets.get(cue.stem,old)
        movie=run/"films"/(cue.stem+".mp4")
        movie.parent.mkdir(exist_ok=True)
        for path in (movie,movie.with_suffix(".json")):
            shutil.copyfile(base/path,path)
        ref=run/"ref"/footage.take_name(cue)["ref"]
        digest=h3_study.receipt(cue,4)
        info["shots"][cue.stem]=dict(movie=digest,reference=footage.digest(ref),cue=footage.digest(cue))
        if cue in shots:
            clip=run/"clips"/cue.stem
            clip.mkdir(parents=True)
            fit=courier.read(base/clip/"fit.json")
            require(fit["film"]==digest and fit["reader"]==reader and fit["frames"]==124,
                    "Source fit mismatch "+cue.stem)
            for name in ("fit.json","fit.npz","det.npz"):
                shutil.copyfile(base/clip/name,clip/name)
    h3_study.verify_and_cut(key,shots,info)
    process.call("stuntfit",key)
    process.call("hammer_review",key)
    info["checked"]=len(info["shots"])
    require(len(shots)==40 and info["checked"]==len(shots)+len(faces),"Lost an exposure")
    Path("result.json").write_text(json.dumps(info,indent=2,allow_nan=False)+"\n")
    print("Restored",key,info["checked"],"four-step films",flush=True)
    clocks={}
    for folder in [old,courier.WORK.parent/swings,h3_study.STUDIES/"decks01"]:
        entries={k:r for k,r in info["shots"].items() if sets.get(k,old)==folder}
        clocks.update(h3_compare.reference_times(folder,dict(info,shots=entries)))
    require(set(clocks)==set(info["shots"]),"Missing original timing")
    Path("matched.json").write_text(json.dumps(clocks,indent=2,allow_nan=False)+"\n")
    print("Verified",len(clocks),"matched clocks")


if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("key")
    ap.add_argument("study")
    ap.add_argument("swings",choices=("check-swing02","check-swing03"))
    ap.add_argument("portraits",nargs="*")
    args=ap.parse_args()
    restore(args.key,args.study,args.swings,args.portraits)
