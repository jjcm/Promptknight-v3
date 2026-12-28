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
    out=path/'boxes.json'
    tmp=out.with_suffix('.part')
    tmp.write_text(json.dumps(obj,indent=2)+'\n')
    tmp.replace(out)
    return obj


def preview(agent,home,eyes):
    """Use the resident model for a second look at the same 3D actor."""
    if (home.parent!=Path('Expressions') or
            eyes.get('type') not in ('human','animal') or
            not isinstance(eyes.get('eyes'),list) or len(eyes['eyes'])!=2 or
            (home/'marks.json').exists() or (home/'socket.json').exists()):
        return
    import subprocess,tempfile
    import process,facemarks
    with tempfile.TemporaryDirectory(dir=home,prefix='.face-') as d:
        work=Path(d)
        # Ocular runs on CPU in the fitting environment. It makes the
        # regular depth checks, then draws a provisional mouth/ear view.
        subprocess.run([process.PY,Path(__file__).with_name('ocular.py'),home.name,
                        '--preview',work],check=True)
        if (work/'acting.png').is_file():
            facemarks.label(agent,work)
            (work/'marks.json').replace(home/'marks.proposed')

if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('folders',nargs='+',type=Path)
    ap.add_argument('--device',choices=['cpu','cuda'],default='cpu')
    ap.add_argument('--pair',action='store_true',help='Also read a tentative expression view')
    q=ap.parse_args()
    if q.pair and len(q.folders)!=1:ap.error('Pairing expects one production folder')
    model=brief.language(q.device)
    for d in q.folders:
        eyes=detect(model,d)
        if q.pair:preview(model,d,eyes)
