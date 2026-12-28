"""Check source previews, caching and the three camera positions in Unreal."""
from pathlib import Path
import tempfile, sys, json, argparse, hashlib, shutil
from PIL import Image
import numpy as np

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'Content/Forge'))
import client


def run(folder,take,publish=False):
    base=ROOT/'Saved/QA/Production'/folder
    footage=ROOT/'Saved/Shots'/take
    info=json.loads((base/'status.json').read_text())
    job={'id':info['id']}
    atlas=base/'reel.jpg'
    with Image.open(atlas) as im:
        assert im.size in ((3072,2880),(7680,5184)) and im.format=='JPEG'
        columns,rows=(10,12) if im.width==7680 else (6,10)
        frames=columns*rows
        pictures=np.array(im.resize((128*columns,72*rows))).reshape(rows,72,columns,128,3)
        sequence=pictures.transpose(0,2,1,3,4).reshape(frames,72,128,3)
        assert len(set(p.tobytes() for p in sequence))>=frames*.83
    with tempfile.TemporaryDirectory() as d:
        path=Path(d)
        fetched=[]
        fitting=[]
        fit=base/'fitting.pnf'
        if 'fitting' in info:
            assert fit.is_file() and fit.read_bytes()[:4] in (b'PNF1',b'PNF2',b'PNF3')
        def request(q,op):
            if op=='fitting':
                fitting.append(info['fitting'])
                return fit.read_bytes()
            assert op=='reel' and q['slate']==info['slate']
            fetched.append(q['slate'])
            return atlas.read_bytes()
        def unavailable(q,op):
            raise client.BadJob('Take not ready')
        for p in [info,dict(info,slate='wrong'),dict(info,split=1.4)]:
            assert not client.reel(path,job,p,unavailable)
        for _ in range(3):
            assert not client.collect(path,job,info,request)
            assert json.loads((path/'status.json').read_text())['slate']==info['slate']
        assert fetched==[info['slate']]
        if 'fitting' in info:
            assert fitting==[info['fitting']] and (path/'fitting.pnf').read_bytes()==fit.read_bytes()
            assert (path/'fitting.version').read_text()==info['fitting']
            assert not client.fitting(path,job,dict(info,fitting='9999999'),unavailable)
            assert not client.fitting(path,job,dict(info,fitting='bad'),request)
            assert (path/'fitting.version').read_text()==info['fitting']
        other=dict(info,slate='0'*24)
        assert client.reel(path,job,other,unavailable)=={}
        assert not client.collect(path,job,other,unavailable)
        assert json.loads((path/'status.json').read_text())['stage']==info['stage']
        assert (path/'reel.version').read_text()==info['slate']
    images={}
    for view in ('Side','Model','Front','Stop','Still','Next'):
        with Image.open(footage/(view+'.png')) as im:
            r=im.width/1600
            images[view]=np.asarray(im.convert('RGB').crop(tuple(round(k*r) for k in (414,260,693,491))),dtype='float32')
    delta=lambda a,b:float(np.abs(images[a]-images[b]).mean())
    checks={x+'-'+y:delta(x,y) for x,y in [('Side','Next'),('Front','Side'),('Front','Model'),('Stop','Still')]}
    print(info['take'],checks)
    assert checks['Side-Next']>.5 and checks['Front-Side']>3 and checks['Front-Model']>12
    assert checks['Stop-Still']<.6
    views=['Side','Front','Model']
    if 'fitting' in info:
        names=['Inspect3D','Bones','SideBones','FitZones','Spin','Return']
        views.extend(names)
        for view in names:
            with Image.open(footage/(view+'.png')) as im:
                images[view]=np.asarray(im.convert('RGB').resize((560,315)),dtype='float32')[:,146:458]
        for before,after in zip(names,names[1:]):
            change=delta(before,after)
            checks[before+'-'+after]=change
            assert change>.6,(before,after,change)
        print('Fitting',fit.stat().st_size,'bytes',len(fitting),'transfer for three polls')
    if (footage/'Both.png').exists():
        for name in ('Both','First','Last','Held','Slow'):
            with Image.open(footage/(name+'.png')) as im:
                scale=min(im.width/1600,im.height/900)
                images[name]=np.array(im.convert('RGB').crop((im.width/2-466*scale,im.height/2-284*scale,
                              im.width/2+466*scale,im.height/2+242*scale)),dtype='float32')
        for name in ('First','Last','Held','Slow'):
            change=delta('Both',name)
            checks['Both-'+name]=change
            assert change<.05 if name=='Held' else change>.2,(name,change)
        views.extend(('Both','First','Last'))
        print('Screening',frames,checks['Both-Held'],checks['Both-Slow'])
    if publish:
        out=ROOT/'Proof/Play/Creation'
        out.mkdir(exist_ok=True,parents=True)
        for name in views:
            shutil.copyfile(footage/(name+'.png'),out/('Take'+name+'.png'))
        record=dict(title=info['title'],take=info['take'],stage=info['stage'],split=info['split'],
                    fps=frames//5,atlas_sha256=hashlib.file_digest(atlas.open('rb'),'sha256').hexdigest(),
                    bytes=atlas.stat().st_size,transfers_per_three_polls=len(fetched),
                    on_missing_reel='Preserve current stage and continue polling',
                    fitted_bytes=fit.stat().st_size if fitting else 0, fitting_transfers=len(fitting),
                    mean_absolute_error_8bit=checks)
        (ROOT/'Proof/Validation/Creation.json').write_text(json.dumps(record,indent=2)+'\n')

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('folder')
    p.add_argument('take')
    p.add_argument('--publish',action='store_true')
    run(**vars(p.parse_args()))
