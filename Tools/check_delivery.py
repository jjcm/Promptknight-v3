"""Exercise a completed delivery and a partial file through a packaged Dev client.

Replays the receipt locally. It starts no request on Sabin, even when the file
under test is invalid. Requires a fresh tag and a completed request directory.
"""
import argparse, json, hashlib, re, shutil, subprocess, time, uuid
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]

def exercise(tag,request,app,damaged,live=None):
    assert re.fullmatch(r"[a-z0-9_]{1,24}",tag)
    cache=ROOT/'Saved/Tests/Delivery'/tag
    saved=cache/'Saved'
    locker=saved/'Locker'/(tag+'.json')
    status=json.loads((request/'status.json').read_text())
    key=status['id']
    assert re.fullmatch('p[0-9a-f]{32}',key) and status['stage']=='ready'
    prompt=json.loads((request/'request.json').read_text())['prompt']
    assert not cache.exists()
    locker.parent.mkdir(parents=True)
    locker.write_text(json.dumps(dict(format=1,identity=uuid.uuid4().hex,alias='Reef',selected='sol',
        pending=key,request=prompt,skins=[],results=[])))
    box=saved/'ForgeRequests'/key
    box.mkdir(parents=True)
    if not live:
        for name in ('status.json','portrait.png'):
            shutil.copyfile(request/name,box/name)
    raw=(request/'result.pns').read_bytes()
    assert hashlib.sha256(raw).hexdigest()==status['result']
    if not live:(box/'result.pns').write_bytes(raw[:997] if damaged else raw)
    log=cache/'take.log'
    options=['-RenderOffscreen','-NoFocus','-DefaultViewportMouseCaptureMode=NoCapture','-NoSound','-NoSplash',
        '-NoCrashReports','-unattended','-unattendedscript','-windowed','-ResX=1600','-ResY=900','-NoScreenMessages',
        '-stdout','-FullStdOutLogOutput',f'-UserDir={cache}/',f'-abslog={cache}/ue.log',f'-NightProfile={tag}',
        '-NightLimit=26','-NightExercise=forge','-NightOut='+tag,'-ExecCmds=t.MaxFPS 48']
    if not damaged:options+=['-NightExpectSkin='+key]
    cmd=app.resolve()/'Contents/MacOS/PromptsNight'
    assert cmd.is_file()
    if live:
        assert not damaged
        live(box,log,[cmd,*options])
    else:
        with log.open('w') as output:
            subprocess.run([cmd,*options],stdout=output,stderr=subprocess.STDOUT,timeout=104,check=True)
    text=log.read_text(errors='replace')
    book=json.loads(locker.read_text())
    items=[x for x in book['skins'] if x['skin']==key]
    assert book['games']==0 and not book['ticket']
    path=saved/'Skins'/(key+'.pns')
    assert not path.with_suffix('.pns.incoming').exists()
    if damaged:
        assert not items and not path.exists() and book['pending']==key and book['selected']=='sol'
        assert 'failed its integrity check' in text
    else:
        assert len(items)==1 and items[0]['state']==0 and items[0]['name']==status['title']
        assert items[0]['prompt']==prompt and not book['pending'] and book['selected']==key
        assert path.read_bytes()==raw and path.with_suffix('.png').read_bytes()==(box/'portrait.png').read_bytes()
        assert text.count('Shot profile '+key+' ')==1
        assert f'Night delivery {key} passed' in text and 'Night submitted ' not in text
    print(tag,'partial file rejected' if damaged else 'one verified, playable trial',flush=True)
    return dict(damaged=damaged,added=len(items),retained_request=bool(book['pending']),file_present=path.exists())

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('tag')
    ap.add_argument('request',type=Path)
    ap.add_argument('--app',type=Path,default=Path('Builds/Development/PromptKnight.app'))
    ap.add_argument('--publish',action='store_true')
    args=ap.parse_args()
    assert re.fullmatch('[a-z0-9_]{1,20}',args.tag)
    runs=[exercise(args.tag+str(i),args.request,args.app,bool(i)) for i in range(2)]
    if args.publish:
        summary=dict(title=json.loads((args.request/'status.json').read_text())['title'],tests=runs)
        (ROOT/'Proof/Validation/Delivery.json').write_text(json.dumps(summary,indent=2)+'\n')
