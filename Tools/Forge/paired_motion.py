"""On Sabin, compare two completed cuts of the same films and skeleton."""
import argparse
import hashlib
import json
from pathlib import Path
import numpy as np
from export import load_clip
from inspect_motion import vertices
from scipy.spatial.transform import Rotation
import pose

def read(path):
    return json.loads(path.read_text())

def sha(path):
    with path.open("rb") as f:return hashlib.file_digest(f,"sha256").hexdigest()

def reader(path):
    data=read(path)
    if "selected" not in data:
        # Earlier workers saved a training history but no explicit checkpoint index.
        return dict(epochs=len(data["after"]),validation=data["validation"],
                    final_p95_px=round(data["after"][-1]["p95"],4))
    row=data["after"][data["selected"]]
    return dict(epochs=len(data["after"]),selected=data["selected"]+1,validation=data["validation"],
                end_s=data["after"][-1]["elapsed"],p95_px=round(row["p95"],4),goal_met=data["goal_met"])

def motion(base,key,model):
    run=base/"runs"/key
    if sha(base/"Readers/coils.pt")!=model:raise ValueError("Reader identity mismatch")
    actor=pose.Actor(base/"Binds/Local"/key)
    summary=read(run/"cut_audit.json")
    props=read(run/"cut_grips.json")
    assert len(summary)==51 and len(props)==31
    loose=0
    grips=[]
    reloads={}
    for name,row in props.items():
        for field in ("primary","support"):
            if field not in row:continue
            hand=row[field]
            if hand["release"]:
                assert field=="support" and name.startswith("reload")
                reloads[name]=dict(frames_apart=hand["loose"],gap_cm=hand["min_distance_cm"]["max"])
                continue
            loose+=hand["loose"]
            grips.append(hand["min_distance_cm"]["max"])
    active=("idle","walk","run","sprint","crouch","crouch_walk","left","right","reverse")
    sample=np.arange(len(actor.surface()["v"]))
    rows={}
    for name,stats in sorted(summary.items()):
        record=read(run/"cut"/(name+".json"))
        d=dict(s=round(stats["duration_seconds"],5),frames=stats["frames"],
               loop=stats["loop"],stride_cm=round(record.get("stride",0.),3),
               max_step_deg=stats["angular_step_degrees"]["max"],
               max_speed_deg_s=stats["angular_speed_degrees"]["max"],
               max_edge=stats["edge_length_ratio"]["worst"],
               chain_error_cm=stats["max_fk_error_cm"])
        if d["loop"]:
            d["loop_step_deg"]=stats["seam_degrees"]["max"]
            with np.load(run/"cut"/(name+".npz")) as take:
                r,p=take["rotations"],take["positions"]
            rot=r@np.roll(r,1,axis=0).swapaxes(-1,-2)
            omega=np.degrees(Rotation.from_matrix(rot.reshape(-1,3,3)).as_rotvec()).reshape(r.shape[:-1])
            accel=np.linalg.norm(omega-np.roll(omega,1,axis=0),axis=-1)
            displacement=np.linalg.norm(p-np.roll(p,1,axis=0),axis=-1)
            angular=np.linalg.norm(omega,axis=-1)
            joint=angular[0].argmax()
            d.update(wrap_neighbours_deg=np.round(angular[[-2,-1,0,1,2],joint],3).tolist(),
                     wrap_change_deg=round(float(accel[:2].max()),4),
                     full_change_deg=round(float(accel.max()),4),
                     wrap_cm=round(float(displacement[0].max()),4),
                     full_step_cm=round(float(displacement.max()),4))
        if name in active:
            clip=load_clip(actor,run/"cut",name)
            p,r=clip.matrices()
            # This is a measurement of the complete skinned shell, before
            # Unreal's terrain solver. Octopus arms have no foot markers.
            lower=[]
            for start in range(0,len(p),18):
                shell=vertices(actor,p[start:start+18],r[start:start+18],sample)
                lower.extend(shell[:,:,2].min(axis=1).tolist())
            for label,val in zip(("min","median","max"),np.quantile(lower,[0,.5,1])):
                d[label+"_base_cm"]=round(float(val),3)
        rows[name]=d
    return dict(reader=model,planned_support_release=reloads,loose_grips=loose,grip_frames=sum(g["frames"] for g in props.values()),
                max_grip_gap_cm=max(grips),clips=rows,
                worst={m:max(d[m] for d in rows.values() if m in d)
                       for m in ("max_step_deg","max_speed_deg_s","loop_step_deg","chain_error_cm","max_edge")})

def compare(source,trial,weights,out):
    a=read(trial/"comparison.json")
    key=a["actor"]
    assert a["family"]=="coils" and (not a.get("hammer") or a["hammer"]["strikes"]>=2)
    assert len(a["rows"])==36 and a["clips"]==51
    assert sha(source/"Binds/Local"/key/"rig.json")==sha(trial/"Binds/Local"/key/"rig.json")
    assert sha(weights/"coils.pt")==a["after"]
    reports=[source/"Readers"/n for n in ("coils.short.json","coils.json")]
    records=dict(previous=[reader(r) for r in reports if r.is_file()],
                 continuation=[reader(weights/"coils.json")])
    before,after=motion(source,key,a["before"]),motion(trial,key,a["after"])
    assert before["clips"].keys()==after["clips"].keys()
    assert before["loose_grips"]==after["loose_grips"]==0
    result=dict(actor=key,family="coils",validation=records,original=before,alternative=after,
                films=a["takes"],strike=a.get("hammer"),camera_original=a["reference"],
                camera_alternative=a["trial"],solver_seconds=a["seconds"],
                note="Same actor and video inputs. Heights are lowest surface points on a flat floor before runtime contact. Training times omit process launch.")
    out.write_text(json.dumps(result,indent=2,allow_nan=False)+"\n")
    print(records)
    for m in (before,after):
        print(m["worst"],m["max_grip_gap_cm"])
        print([(name,v["min_base_cm"],v["max_base_cm"]) for name,v in m["clips"].items() if "min_base_cm" in v])

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for field in ("source","trial","weights","out"):p.add_argument(field,type=Path)
    compare(**vars(p.parse_args()))
