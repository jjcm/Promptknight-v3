"""Check the first matched local and fal H3 skin. Export a public, keyless summary."""
from pathlib import Path
import argparse
import json
import statistics
from step_preview import QA, ROOT, digest, prepare_bank
from step_screen import render_pair
from fal_takes import MODEL, prepare, sha

REMOTE = QA/"FalSpike01"
LOCAL = QA/"Steps12"
DEST = ROOT/"Proof/Validation/Timing/SpikeCap"


def read(file):
    return json.loads(file.read_bytes())


def validate(label):
    primary = read(LOCAL/"result.json")
    raw = read(REMOTE/"plan.json")
    assert primary["actor"] == raw["actor"] and primary["steps"]==4
    key = raw["actor"]
    original, trial = LOCAL/"review02", QA/"Steps16/review03"
    old, new = read(original/"post.json"), read(trial/"post.json")
    assert old["steps"]==4 and new["steps"] is None and new["provider"]==MODEL
    assert old["role"] == new["role"] == key
    assert old["base"] == new["base"] == primary["source"] == raw["source"]
    assert primary["reader"] == raw["reader"]
    assert set(primary["shots"]) == set(raw["planned"])
    assert len(raw["body"])==40 and len(raw["portraits"])==2 and new["waves"]==0
    result, selected = {},{}
    times = read(REMOTE/"submission.json")
    packets = prepare(REMOTE)
    manifest = {Path(k).stem:v for k,v in read(trial/"inputs.json").items()}
    assert set(manifest)==set(packets)==set(primary["shots"])
    assert len({read(REMOTE/"queue"/(n+".json"))["job"] for n in packets})==42
    for take, item in primary["shots"].items():
        q = read(REMOTE/"queue"/(take+".json"))
        source = manifest[take]
        assert source["raw"] == q["digest"] == digest(REMOTE/"raw"/(take+".mp4"))
        assert q["input"] == sha(packets[take]) and q["http"]==200 and q["result"]==200
        assert all(item[k]==source[k]==v for k,v in raw["planned"][take].items())
        assert q["submit"]<=q["ack"]<=q["done"]<=q["downloaded"]
        result[take]=dict(original=dict(selected=take,seconds=item["seconds"],movie=item["movie"]),
            trial=dict(selected=take,seconds=round(q["metrics"]["inference_time"],4),movie=source["movie"]),
            clock={k:q[k] for k in ("submit","ack","done","downloaded")},raw=source["raw"])
    for path, receipt, version, cache in [
            (original,old,"original",label+"four"),(trial,new,"trial",label+"two")]:
        rig = read(path/"Export"/(key+".json"))
        bundle=path/"Export"/(key+".pns")
        assert rig["id"]==key and not rig["fallback"] and len(rig["tracks"])==51
        assert rig["sha256"]==digest(bundle)==receipt["bundle"]
        assert receipt["hammer"]["count"]==2
        assert receipt["hammer"]["selected"]["film"]==result["swing"][version]["movie"]
        picks = read(original/"selected.json") if path==original else receipt["selection"]
        assert len(picks)==36 and not any(v["suspect"] for v in picks)
        for v in picks:
            name=v["action"]
            film=result[name][version]
            if v["film"]!=film["movie"]:
                assert version=="original"
                take,=[s for p in old["passes"] for s in p["shots"] if s["sha256"]==v["film"]]
                film.update(selected=Path(take["path"]).stem,seconds=take["seconds"],movie=v["film"])
            film["weightedPx"]=v["weighted"]
        for clip in rig["tracks"].values():
            assert result[clip["take"].partition("_v")[0]][version]["movie"]==clip["digest"]
        for name,clip in rig["travel"]["takes"].items():
            assert result[name][version]["movie"]==clip["film"]
        assert len(rig["travel"]["takes"])==3
        for name in raw["body"]:
            fit=read(path/"clips"/name/"fit.json")
            assert fit["film"]==result[name][version]["movie"] and fit["reader"]==raw["reader"]
        selected[version]=dict(bundle=receipt["bundle"],bones=rig["bones"],tracks=51,hammerStrikes=2,
            weightedMedianPx=round(statistics.median(v["weighted"] for v in picks),4),
            retakes=sum("_v" in row[version]["selected"] for row in result.values()))
        prepare_bank(QA/cache,bundle,key,rig,receipt["bundle"])
    last = {k:max(row["clock"][k] for row in result.values()) for k in ("submit","ack","done","downloaded")}
    result_data=dict(actor=key, title=rig["title"], inputs=raw["source"], tracker=raw["reader"],
        count=len(result), model=MODEL,resolution=times["resolution"],nominalUSD=round(times["nominalUsd"],4),
        latestSeconds=last,postSeconds=new["stages"],activeSeconds=round(last["downloaded"]+sum(new["stages"].values()),4),
        localCameraWithStartupSeconds=primary["elapsed"],localCameraWithoutStartupSeconds=sum(r["seconds"] for r in primary["shots"].values()),
        localThroughFitSeconds=primary["total"],selected=selected,takes=result,
        method="Same completed skin, 42 identical prompts, seeds and reference plates. One parallel submission. "
               "Last completion observed by polling. Inference time per film comes from fal. Cost is estimated. "
               "Active seconds exclude skin design, mesh generation, rigging, tracker preparation, Mac to Sabin transfer and queueing for the local GPU.")
    DEST.mkdir(parents=True,exist_ok=True)
    (DEST/"Motion.json").write_text(json.dumps(result_data,indent=2,allow_nan=False)+"\n")
    print(last,selected)
    return key,rig,result


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--label",default="takefal")
    parser.add_argument("--films",nargs=2)
    args=parser.parse_args()
    actor,skin,rows=validate(args.label)
    if args.films:
        inputs=list(zip((args.label+"four",args.label+"two"),args.films,strict=True))
        clips={k:{v:r[v] for v in ("original","trial")} for k,r in rows.items()}
        render_pair(inputs,DEST,actor,skin,clips,dict(original="Sabin · H3",trial="fal · H3 Turbo"))
