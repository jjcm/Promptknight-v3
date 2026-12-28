"""Suggest expressive landmarks on the photographed head with Sabin's local VLM."""
from pathlib import Path
import hashlib,argparse,json
from PIL import Image
import brief

RULE="""Find the visible mouth and paired ears or eyebrows in the stylized character portrait.
Return exactly one compact JSON object with three keys. mouth is the tight bounding box of the visible opening of the mouth from corner to corner, including teeth and tongue, excluding nose. For a closed smile enclose the crease. tips is a pair of boxes, one enclosing each entire upright animal ear including its tip. Do not include human ears, goggles, headgear, hair or horns. brows is a pair of boxes enclosing the human eyebrows. Use [] for an absent or ambiguous feature. All boxes must be normalized [xmin,ymin,xmax,ymax] on a scale of 0 to 1000 starting at the top left. Sort each pair from screen left to right. Output only the JSON."""
def label(agent,folder):
    path=folder/'acting.png'
    out=folder/'marks.json'
    identity=hashlib.sha256(path.read_bytes()).hexdigest()
    if out.is_file() and json.loads(out.read_text()).get('photo')==identity:return
    image=Image.open(path).convert('RGB')
    request=[dict(type='image',image=image),dict(type='text',text='Detect mouth, tips, brows. Return tight normalized bounding boxes as JSON.')]
    try:
        answer=brief.ask(agent,RULE,request,168)
    except (RuntimeError,ValueError,TypeError,KeyError) as exc:
        print(type(exc).__name__,str(exc)[:126],flush=True)
        answer={}
    data={k:answer.get(k,[]) for k in ('mouth','brows','tips')}
    print(folder.name,data,flush=True)
    data['photo']=identity
    tmp=out.with_suffix('.part')
    tmp.write_text(json.dumps(data,indent=2)+'\n')
    tmp.replace(out)
if __name__=='__main__':
    cli=argparse.ArgumentParser()
    cli.add_argument('keys',nargs='+')
    cli.add_argument('--device',choices=['cpu','cuda'],default='cpu')
    args=cli.parse_args()
    agent=brief.language(args.device)
    for key in args.keys:
        target=Path('Expressions')/key
        if (target/'acting.png').is_file():label(agent,target)
