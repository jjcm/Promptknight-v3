"""Verify a measured action event against raw source pixels on Sabin."""
import json,argparse,hashlib
from pathlib import Path
from PIL import Image
import brief

RULE="""Four video stills show one stylized game character. Top left is the character at rest with open eyes. Determine whether the two eyes close in the remaining panels. Return only a JSON object with keys top_right, bottom_left, bottom_right. Each value must be a single word from this list.
shut = closed eyes or a narrow slit, or eyelids covering nearly all of the eyes.
open = an iris or pupil is clearly visible on either side. A black round eye counts as open.
unsure = the face is blurry or covered, the head is turned away, or you cannot identify both eyes.
Read the image. Base each decision only on that panel."""
def examine(agent,path):
    with Image.open(path) as ref:
        image=ref.convert('RGB')
    content=[dict(type='image',image=image),dict(type='text',text='Check three test frames. Top right, bottom left, bottom right.')]
    try:
        output=brief.ask(agent,RULE,content,49)
        values={'shut':1,'open':0,'unsure':-1}
        return [values[str(output[k]).lower()] for k in ('top_right','bottom_left','bottom_right')]
    except (RuntimeError,ValueError,TypeError,KeyError) as exc:
        print(type(exc).__name__,str(exc)[:146],flush=True)
        return []

def check(agent,folder):
    output=folder/'answers.json'
    answers=json.loads(output.read_text()) if output.exists() else {}
    for file in sorted(folder.glob('*.json')):
        if file.name=='answers.json':continue
        read=json.loads(file.read_text())
        for event in read['events']:
            name=event['view']
            assert '/' not in name and name.endswith('.jpg')
            path=folder/name
            digest=hashlib.sha256(path.read_bytes()).hexdigest()
            if name in answers and answers[name].get('digest')==digest and answers[name].get('source')==read['source']:continue
            row=examine(agent,path)
            answers[name]=dict(shut=row,digest=hashlib.sha256(path.read_bytes()).hexdigest(),source=read['source'])
            temp=folder/'answers.partial'
            temp.write_text(json.dumps(answers,indent=2)+'\n')
            temp.replace(output)
            print(folder.parent.name,name,row,flush=True)
    (folder/'answers.json').write_text(json.dumps(answers,indent=2)+'\n')

if __name__=='__main__':
    cli=argparse.ArgumentParser()
    cli.add_argument('keys',nargs='+')
    cli.add_argument('--device',choices=['cpu','cuda'],default='cpu')
    args=cli.parse_args()
    root=Path('Expressions')
    folders=[root/k/'evidence' for k in args.keys]
    if not any(any(f.glob('*.jpg')) for f in folders):raise SystemExit(0)
    model=brief.language(args.device)
    for folder in folders:
        if folder.is_dir():check(model,folder)
