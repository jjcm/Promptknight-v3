"""Run on Sabin with the local Ideogram environment. No web or cloud inference."""
from pathlib import Path
import sys, time, json, os
os.environ.update(HF_HUB_OFFLINE="1",TRANSFORMERS_OFFLINE="1")

VIEWS = {
 "hover": (1152,1152,"Front view, lens slightly elevated above the eyes, centered looking straight towards the viewer. A single unified floating body. Keep its unusual natural shape. No anthropomorphic limbs. Full silhouette in frame. No ground shadow."),
 "serpent": (1472,960,"High three quarter side profile of the complete length of this one limbless creature. Head high, at the LEFT of image looking LEFT, neck upright, long horizontal tail trailing out behind it towards the RIGHT edge. Camera looking down from about 32 degrees. Thick stylized tapered body in a shallow gentle wave from front to back. Clearly separated end of tail. No coiling around itself, no crossings, no overlapping parts, no limbs."),
 "biped": (1024,1344,"An absolutely straight-on front orthographic camera. Neutral rigging A pose. Symmetric, upright, feet parallel shoulder width apart, head facing straight forward. BOTH arms are straight, held diagonally out 45 degrees from body and angled down, clear open triangular gaps below the armpits. Hands relaxed in loose fists. Both legs straight showing daylight between them down to soles."),
 "quadruped": (1344,1024,"Level three-quarter camera, near side view, facing the left of the image. Whole four-legged creature standing naturally on all four feet, looking directly ahead along body axis. Each leg visible and separated. Body horizontal, all four paws on the same plane."),
 "radial": (1344,1088,"Frontal view from slightly above showing the radial arrangement. The base is wide, all eight arms arranged evenly in a low flat star around the upright central body with clear gaps. Show all eight curled tips, no overlapping arms."),
 "crawler": (1344,1088,"A slightly elevated three-quarter front view. Camera about 36 degrees above a symmetrical low standing insect, facing toward the viewer and a little to image left. Body horizontal. Both rows of legs spread in a wide fan from the sides. Chunky angular segments and clearly bent knees, planted feet splayed well apart with bright white gaps between every individual leg. All soles touch the same ground plane. Closed shell across the back. Head clearly in front, looking ahead. Show the animal entirely, including the ends of its legs."),
 "ray": (1344,1024,"Seen from the front and 35 degrees above, hovering horizontally, symmetric fins stretched out straight to the sides. Entire body from wingtips to tail.")
}
def main():
    import torch
    from ideogram4 import (PRESETS_4_6,Ideogram4_6Pipeline,Ideogram4_6PipelineConfig,
        Qwen3VlLoraMagicPrompt,aspect_ratio_from_size,resolve_lora_dir)
    jobs=json.loads(Path(sys.argv[1]).read_text())
    out=Path("Plates")
    out.mkdir(exist_ok=True)
    weights=str(Path.home()/"models/ideogram4.6/weights")
    config=Ideogram4_6PipelineConfig()
    config.weights_repo=weights
    pipe=Ideogram4_6Pipeline.from_pretrained(config=config,device="cuda",dtype=torch.bfloat16)
    magic=Qwen3VlLoraMagicPrompt.from_pipeline(pipe,resolve_lora_dir(weights),seed=0)
    pre=PRESETS_4_6["V4_6_TURBO_12"]
    for j in jobs:
        name=j["id"]
        w,h,pose=VIEWS[j["rig"]]
        prompt="Single isolated full-body character in a polished stylized 3D action adventure game. "+j["prompt"]+" "+pose+" A beautiful high-end 3D character model render with vibrant saturated colors, intentional chunky forms, crisp heroic silhouette, finely hand-painted surface details and convincing physically based materials. Even diffuse studio light. Centered, fills the frame with some white margin on every edge. Seamless pure white background. No floor, no cast shadow, no base, no scenery, no text, no border. Only one character."
        cap=None
        for var in range(j.get("variants",3)):
            key=f"{name}_{var}"
            if (out/(key+".png")).exists():continue
            t0=time.monotonic()
            if cap is None:
                print("Directing",name,flush=True)
                cap=magic.expand(prompt,aspect_ratio=aspect_ratio_from_size(w,h),reference_images=None)
            seed=j["seed"]+var
            im=pipe(cap,reference_images=[[]],height=h,width=w,num_steps=pre.num_steps,mu=pre.mu,std=pre.std,alpha=pre.alpha,seed=seed,raise_on_caption_issues=False,snapback=True)[0]
            im.save(out/(key+".png"))
            (out/(key+".json")).write_text(json.dumps(dict(request=j,prompt=prompt,caption=cap,seed=seed,model="Ideogram 4.6 Turbo 12",seconds=time.monotonic()-t0),indent=2))
            print("Ready",key,im.size,flush=True)
if __name__=="__main__":main()
