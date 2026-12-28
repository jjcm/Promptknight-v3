"""Build the native fal quality comparison from verified private receipts and 2 Unreal renders."""
import argparse,json,statistics,subprocess
from pathlib import Path
from step_preview import QA,ROOT,digest,prepare_bank
from step_screen import render_pair
from fal_takes import prepare,sha,RATES
def read(p):return json.loads(p.read_bytes())
def compare(render=False):
    names=[("FalSpike01","Steps16/review03","768P","original","draftv401"),
           ("FalDraft40","Steps42/review42","480P","trial","draftv403")]
    results={}
    takes={}
    source=read(QA/"FalSpike01/plan.json")
    key=source["actor"]
    for run,solved,size,label,cache in names:
        home=QA/run
        assert read(home/"plan.json")==source
        job=read(home/"submission.json")
        inputs=prepare(home,size)
        assert job["resolution"]==size and job["count"]==len(inputs)==42
        assert abs(job["nominalUsd"]-RATES[size]*job["seconds"]*42)<.0001
        folder=QA/solved
        post=read(folder/"post.json")
        manifest={Path(k).stem:v for k,v in read(folder/"inputs.json").items()}
        bundle=folder/"Export"/(key+".pns")
        rig=read(bundle.with_suffix(".json"))
        assert rig["sha256"]==digest(bundle)==post["bundle"] and post["base"]==source["source"]
        assert len(rig["tracks"])==51 and post["waves"]==0 and post["hammer"]["count"]==2
        assert len(post["selection"])==36 and not any(v["suspect"] for v in post["selection"])
        assert not post.get("simulated480")
        times=[]
        for action,payload in inputs.items():
            r=read(home/"queue"/(action+".json"))
            item=manifest[action]
            assert sha(payload)==r["input"] and r["result"]==200 and item["cue"]==source["planned"][action]["cue"]
            movie=home/"raw"/(action+".mp4")
            assert digest(movie)==item["raw"]==r["digest"]
            size_px="1344,768" if size=="768P" else "832,480"
            got=subprocess.check_output(["ffprobe","-v","error","-show_entries","stream=width,height,r_frame_rate,nb_frames","-of","csv=p=0",movie],text=True).strip()
            assert got==size_px+",24/1,124"
            times.append(r["downloaded"])
            takes.setdefault(action,{})[label]=dict(seconds=round(r["metrics"]["inference_time"],4),
                                                   selected=action,movie=item["movie"])
        for clip in rig["tracks"].values():
            assert manifest[clip["take"]]["movie"]==clip["digest"]
        for v in post["selection"]:
            takes[v["action"]][label]["weightedPx"]=v["weighted"]
        errors=[v["weighted"] for v in post["selection"]]
        prepare_bank(QA/cache,bundle,key,rig,post["bundle"])
        results[size]=dict(pixels=size_px.split(","),seconds=job["seconds"],clips=len(inputs),
            videoUSD=round(job["nominalUsd"],4),lastRetrievalS=max(times),postSeconds=post["stages"],
            trackedActions=len(errors),medianWeightedPx=round(statistics.median(errors),4),worstWeightedPx=max(errors),
            retakes=post["waves"],tracks=len(rig['tracks']),sha256=post["bundle"])
    output=ROOT/"Proof/Validation/Timing/NativeDraft"
    output.mkdir(exist_ok=True)
    if render:
        render_pair([("draftv401","draftfilm401"),("draftv403","draftfilm403")],output,key,rig,takes,
                    dict(original="768p  •  $8.69",trial="480p  •  $5.43"))
    report=dict(skin=rig['title'],reader=source["reader"],provider=job["model"],results=results,takes=takes,
                method="Two independent 42-take batches, identical reference images, prompts, durations, seeds and rig. Each action shows a dual view. Both normalized to 1024 x 576 for the same Sabin reader. Error is the median of weighted tracking residuals for the 36 primary action edits. Not a ground-truth pose error. Excludes GPU charges for sculpt, rig, reader adaptation, tracking, packaging, delivery and any future retries. Prices are estimated from fal posted rates.")
    (output/"Comparison.json").write_text(json.dumps(report,indent=2)+"\n")
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--render',action='store_true')
    compare(p.parse_args().render)
