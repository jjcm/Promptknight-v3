"""Replay 0.3.15 and 0.3.16 from captured Unreal frames, tied to both course runs."""
from dataclasses import dataclass
from pathlib import Path
import argparse
import hashlib
import json
import numpy as np
from PIL import Image, ImageDraw

from bank_camera import SAVED, FIELDS, read, measure
from ledge_reel import ICE, FOG, WHITE, PROOF, ground, label
from outcrop_reel import LEFT, TINTS, make, SIZE


@dataclass(frozen=True)
class Scene:
    number: int
    route: str
    actor: str
    title: str
    frame: int
    framing: bool = False


SCENES = (
    Scene(1,"ice057","guest_cider","SQUIDPOST   /   OVER THE CREST",32),
    Scene(6,"ice099","sumi_meshy","SUMI   /   DOWN THE BANK",32),
    Scene(2,"ice064","guest_mango","TANGERINE TAIL   /   SNOWY LANDING",279),
    Scene(3,"ice110","guest_biscuit","SUNSPOT   /   BETWEEN THE PINES",475),
    Scene(7,"r067f16","guest_velvet","STAR JUMPER   /   THE ROCKY EDGE",266),
    Scene(4,"ice022","guest_plum","FRECKLE FLIP   /   AT CAMP",232,True),
    Scene(5,"r090f20","guest_viper","VIPER RING   /   THE TAIL",266,True),
)


def read_run(scene, baseline, prefix, batch):
    tag = prefix + f"{scene.number:02d}"
    home = (SAVED/"QA/Bevel315/Saved" if baseline else SAVED)/"Shots"/tag
    land = scene.route.startswith("ice")
    plan = "horizon0" if land else "rimgrade01"
    reference = SAVED/"Shots"/(("bankland" if land else "allrim")+batch+"a")
    log = (SAVED/(tag+".log")).read_text()
    args = ["-NightTravel="+scene.route,"-NightTravelPlan="+plan,"-NightSkin="+scene.actor,
            "-NightSled","-NightHz=30","-NightSlidePitch=-6","-NightFrameAudit","-NightSlopeAudit"]
    command = next(line for line in log.splitlines() if " -NightTravel=" in line).replace('"'," ").split()
    assert all(x in command for x in args),tag
    path, _, _ = measure(home,"travel",30)
    coverage = read(home/"Sight/travel.csv")
    # The last trace sample closes the route before the next render.
    frames=sorted(int(f.stem[1:]) for f in home.glob("f??????.png"))
    assert frames==list(range(len(path["frame"])-1)),tag
    for group, folder in ((path,reference),(coverage,reference/"Sight")):
        expected = read(folder/(scene.route+".csv"))
        assert expected.keys()==group.keys()
        for k in group:
            assert np.array_equal(group[k],expected[k]),(tag,k)
    assert not path["hidden"].any() and np.all(coverage["total"]==1024)
    relative = np.stack([path["eye_"+axis]-path[axis] for axis in "xyz"])
    travel = np.linalg.norm(np.diff(relative,prepend=relative[:,:1]),axis=0)
    fraction = coverage["inside"]/coverage["total"]
    return home,path,travel,fraction


def paired(scene, batch, prefix):
    runs = read_run(scene,True,"foldold","21"),read_run(scene,False,prefix,batch)
    for field in FIELDS:
        assert np.array_equal(runs[0][1][field],runs[1][1][field]), (scene.route,field)
    first, last = scene.frame-25, min(len(runs[0][1]["frame"])-2,scene.frame+25)
    assert 0<=first<scene.frame<=last
    return runs, first, last


def template(index, scene, runs, first, last):
    output = Image.new("RGB",SIZE,"#0b1227")
    output.paste(ground("Downhill"))
    pen=ImageDraw.Draw(output)
    title = label(pen,1046,47,scene.title,45,WHITE,"heavy","mm")
    assert title<970
    label(pen,1884,47,f"{index+1:02d}   /   {len(SCENES):02d}",26,FOG,"bold","rm")
    graphs=[]
    for x,ink,edition,(_,path,travel,fraction) in zip(LEFT,TINTS,("0.3.15","0.3.16"),runs,strict=True):
        pen.rounded_rectangle((x,94,x+912,860),20,"#18294b")
        pen.ellipse((x+24,119,x+37,132),fill=ink)
        label(pen,x+51,126,edition,28,ink)
        # The axis is identical on both sides. Never stretch the smaller
        # camera jump or independently crop either of the gameplay images.
        values = fraction if scene.framing else travel/100.
        values = values[first:last+1]
        assert np.all((0.<=values)&(values<=1.))
        metric = "SURFACE IN FRAME" if scene.framing else "CAMERA SHIFT"
        label(pen,x+24,719,metric,24,WHITE)
        value=(f"Low   {100*values.min():.1f}%" if scene.framing else f"Peak   {100*values.max():.1f} cm")
        label(pen,x+450,719,value,23,FOG,"regular","mm")
        for row in [759,794,829]:
            pen.line((x+26,row,x+886,row),fill="#364e77",width=2)
        curve=[(x+26+860*k/(last-first),829-70*value) for k,value in enumerate(values)]
        pen.line(curve,ink,4,joint="curve")
        graphs.append(curve)
    note=("Projected surface at 83°   /   1,024 samples per frame" if scene.framing else
          "Camera movement relative to the player   /   0–100 cm per frame")
    label(pen,37,894,note,23,FOG,"regular")
    return output,graphs


def film(index,batch,prefix,proof,preview=False):
    scene=SCENES[index]
    runs,first,last=paired(scene,batch,prefix)
    base,graphs=template(index,scene,runs,first,last)
    entry=dict(route=scene.route,actor=scene.actor,first=first,last=last,hold=scene.frame,
               graph="coverage" if scene.framing else "shift",inputs={})
    proof["clips"].append(entry)
    for folder,_,travel,fraction in runs:
        segment=slice(first,last+1)
        entry["inputs"][folder.name]=dict(
            shiftPeakCm=round(float(travel[segment].max()),4),
            shiftAtHoldCm=round(float(travel[scene.frame]),4),
            lowestFraming=float(fraction[segment].min()),
            framingAtHold=float(fraction[scene.frame]),
            positions=hashlib.sha256((folder/"travel.csv").read_bytes()).hexdigest())
    for frame in range(first,last+1):
        hold=frame==scene.frame
        if preview and not hold:continue
        out=base.copy()
        pen=ImageDraw.Draw(out)
        for x,ink,graph,(folder,path,travel,fraction) in zip(LEFT,TINTS,graphs,runs,strict=True):
            with Image.open(folder/f"f{frame:06d}.png") as image:
                assert image.size==(1152,648)
                out.paste(image.convert("RGB").resize((912,513),Image.Resampling.LANCZOS),(x,158))
            state="Sliding" if path["slide"][frame]>=0 else "On foot"
            label(pen,x+888,126,state,23,WHITE,"regular","rm")
            value=f"{fraction[frame]*100:.1f}%" if scene.framing else f"{travel[frame]:.1f} cm"
            label(pen,x+886,717,value,42,ink,"heavy","rm")
            u,y=graph[frame-first]
            pen.line((u,754,u,839),fill=WHITE,width=2)
            pen.ellipse((u-7,y-7,u+7,y+7),fill=ink,outline=WHITE,width=2)
        suffix="Hold" if hold else "Half speed"
        label(pen,1884,894,f"{suffix}    /    30 Hz    /    Frame {frame}",23,ICE,"bold","rm")
        yield out,29 if hold else 2


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--batch",default="34")
    ap.add_argument("--prefix",default="foldnew")
    ap.add_argument("--preview",type=int,choices=range(len(SCENES)))
    args=ap.parse_args()
    proof=dict(versions=["0.3.15","0.3.16"],frameRate=30,sameFields=FIELDS,clips=[])
    if args.preview is not None:
        view,_=next(film(args.preview,args.batch,args.prefix,proof,True))
        view.save(SAVED/"QA"/f"shoulder{args.preview}.png")
    else:
        dest=PROOF/"Hills/Snowcap/ShoulderCam.mp4"
        make(dest,lambda n:film(n,args.batch,args.prefix,proof),len(SCENES))
        proof["movie"]=hashlib.sha256(dest.read_bytes()).hexdigest()
        dest.with_suffix(".json").write_text(json.dumps(proof,indent=2,allow_nan=False)+"\n")


if __name__=="__main__":
    main()
