"""Have Sabin's local Qwen vision model propose anatomical anchors, never code."""
from pathlib import Path
import argparse,os,json
import brief
from PIL import Image

RULE="""Locate the pair of real visible eyes on this one stylized character. Ignore bubble highlights, eyebrows, goggles, holes in a visor, markings on clothing and jewelry. Return one compact JSON object with keys eyes and type. eyes is an array of tight boxes for both visible eyeballs in the order left to right in this image. Each box is [x_min,y_min,x_max,y_max] of the entire visible eye including the white and iris and excluding eyelids, using integer coordinates from 0 to 1000 with origin at upper left. For an opaque helmet or visor, no eyes, unclear eyes, or a different number of eyes, return an empty array. type is human, animal, creature, robot, or hidden. Return JSON only."""
def detect(agent,path):
    im=Image.open(path/'portrait.png').convert('RGB')
    content=[dict(type='image',image=im),dict(type='text',text='Detect the eyes. Output normalized bounding boxes as JSON.')]
    try:
        obj=brief.ask(agent,RULE,content,114)
    except (RuntimeError,KeyError,TypeError,ValueError) as exc:
        print(type(exc).__name__,str(exc)[:129],flush=True)
        obj=dict(eyes=[],type='unknown')
    print(path.name,json.dumps(obj)[:265],flush=True)
    (path/'boxes.json').write_text(json.dumps(obj,indent=2)+'\n')
if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('folders',nargs='+',type=Path)
    ap.add_argument('--device',choices=['cpu','cuda'],default='cpu')
    q=ap.parse_args()
    model=brief.language(q.device)
    for d in q.folders:detect(model,d)
