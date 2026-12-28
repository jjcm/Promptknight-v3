"""Replay a real character through the progress protocol, with no GPU or new request."""
from pathlib import Path
import json,sys,os,time,shutil,hashlib,importlib.util
from tempfile import TemporaryDirectory

ROOT=Path(__file__).resolve().parents[1]
sys.path[:0]=[str(ROOT/'Content/Forge'),str(ROOT/'Tools/Forge')]
import courier,client
source=ROOT/'Saved/QA/Live/fox'

def read(file):
    return json.loads(file.read_text())

def rehearse(inbox,work,remember):
    job=read(source/'request.json')
    key=job['id']
    state=work/'state.json'
    shots=read(source/'timeline.json')
    queue=shots[0]
    real=lambda stage:next(d for d in shots if d['stage']==stage)
    start=real('mesh')
    concept=source/'study.png'
    if not concept.exists():raise Exception('Copy the selected fox drawing from Sabin to Saved/QA/Live/fox/study.png')
    # A private render of the current bind, before any idle or facial
    # take. Retain the first-generation preview separately for comparison.
    fitted=source/'fitted.png'
    if not fitted.exists():fitted=source/'preview.png'
    realfilm=next(d for d in shots if d['stage']=='video' and d['films']==17)
    folder=ROOT/'Saved/QA/Making'
    folder.mkdir(parents=True,exist_ok=True)
    (folder/'prompt.txt').write_text(job['prompt'])
    (work/'request.json').write_text(json.dumps(job))
    received=[]
    def ask(job,which):
        a,b=courier.answer(dict(job,op=which),launch=lambda _:None)
        assert a['id']==key
        if not b:return a
        assert hashlib.sha256(b).hexdigest()==a['digest']
        received.append(which)
        return b
    for n,(label,data,picture,art,estimate) in enumerate((
        ('Queue',queue,None,'',0),
        ('Concept',start,concept,'concept',0),
        ('Rig',real('samples'),fitted,'bind',0),
        ('Shooting',realfilm,None,'bind',886),
        ('Motion',real('track'),None,'bind',188),
        ('Delivery',real('export'),None,'bind',13),
        ('Lobby',realfilm,None,'bind',886)
    )):
        if picture:shutil.copyfile(picture,work/'preview.png')
        courier.save(state,dict(data,art=art,seconds=estimate,revision=15))
        now=time.time()
        os.utime(state,(now-5,now-5))
        for _ in range(2):
            info=ask(job,'status')
            assert not client.collect(inbox,job,info,request=ask)
            local=read(inbox/'status.json')
            assert local['stage']==data['stage']
            if estimate:assert abs(local["seconds"]-(estimate-5))<=2
            else:assert 'seconds' not in local
        if picture:
            assert (inbox/'preview.png').read_bytes()==picture.read_bytes()
        if remember:
            dst=folder/label
            dst.mkdir(exist_ok=True)
            for f in ('preview.png','status.json'):
                if (inbox/f).exists():shutil.copyfile(inbox/f,dst/f)
                elif (dst/f).exists():(dst/f).unlink()
    assert received==['preview','preview']
    os.utime(state,(now-3600,now-3600))
    assert 'seconds' not in ask(job,'status')
    courier.save(state,dict(realfilm,revision=12))
    assert 'seconds' not in ask(job,'status')
    courier.save(state,dict(realfilm,revision=15,stage='failed'))
    assert 'seconds' not in ask(job,'status')
    print('Seven stages, two distinct verified previews, no duplicate transfers, expires stale and legacy estimates.')

if __name__=='__main__':
    with TemporaryDirectory() as temp:
        courier.WORK=Path(temp)/'jobs'
        key=read(source/'request.json')['id']
        inbox=Path(temp)/'local'/key
        work=courier.WORK/key
        for p in [inbox,work]:p.mkdir(parents=True)
        rehearse(inbox,work,'--shots' in sys.argv)
