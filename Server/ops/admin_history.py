"""One-off, private backfill of Studio status for retained skin requests.

Default mode reports coverage only. --apply copies only small rendered review
tiles and allowlisted counters to the existing game server. No owner details,
references, raw video or motion files are read from or sent to the web server.
Both hosts stay on the operator's existing SSH configuration.
"""
import argparse
import base64
import io
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import zipfile


def review(path,key):
    """Replay an existing run cycle from the game package at a fixed camera."""
    from types import SimpleNamespace
    import cv2
    import numpy as np
    import beats,night_bundle,studio,pose
    portrait={}
    tag,n,bones,tracks,*_=night_bundle.bundle(path,portrait=portrait)
    if tag!=key or not 0<n<1000000:raise ValueError('Unexpected geometry')
    clip=next(k for k in ('run','walk','idle') if k in tracks)
    positions,rotations,_=beats.unpack(bones,tracks[clip])
    rest=np.asarray([b[2] for b in bones])
    keys={b[0]:i for i,b in enumerate(bones)}
    body=portrait['surface']
    if np.max(body['f'])>=n or not np.isfinite(rest).all():raise ValueError('Unexpected surface')
    actor=SimpleNamespace(kind=portrait['kind'],aux={},p=rest,index=keys,at=lambda name:rest[keys[name]])
    surfaces=[body]
    if portrait.get('eyes'):
        import eyeview
        for i,eye in enumerate(portrait['eyes']):
            raw={'profile':portrait['profile'],'pts'+str(i):eye['lid'],'tb'+str(i):eye['tb']}
            patch=eyeview.surface(actor,raw,i,res=128)
            j=eye['joints'].ravel()
            w=eye['weights'].ravel()
            z=np.zeros_like(j)
            patch['joints']=np.column_stack([np.full(len(j),keys['head']),j,z,z])
            patch['weights']=np.column_stack([1.-w,w,z,z])
            surfaces.append(patch)
    cam=studio.camera(34,5)
    box=body['v']@cam
    center=((box.min(0)+box.max(0))*.5)@cam.T
    step=max(np.ptp(box,axis=0)[:2])*1.29/256
    frames=np.empty((4,5,256,256,3),np.uint8)
    bg=np.array([45,55,77])[None,None,:]+np.arange(256)[:,None,None]*28/256
    for j,k in enumerate(np.linspace(0,len(tracks[clip][3]),20,endpoint=False,dtype=int)):
        frame=SimpleNamespace(p=positions[k],r=rotations[k])
        buffer=None
        for surface in surfaces:
            actor.surface=lambda:surface
            mesh=pose.Actor.deform(actor,frame)
            if not np.isfinite(mesh['v']).all():raise ValueError('Unusable fitted frame')
            buffer=studio.project(mesh,256,256,cam,step,128,center,buffer=buffer)
        img=buffer[0]
        if not (img[:,:,3]!=0).any():raise ValueError('Missing surface')
        frames[j//5,j%5]=np.where(img[:,:,3:]!=0,img[:,:,:3],bg)
    sheet=frames.transpose(0,2,1,3,4).reshape(1024,1280,3)
    ok,encoded=cv2.imencode('.jpg',sheet[:,:,::-1],[cv2.IMWRITE_JPEG_QUALITY,91])
    if ok and encoded.size<2<<20:return clip,encoded.tobytes()
    raise ValueError('Oversized sheet')


def collect(release,mode,wanted=None):
    import collections,hashlib
    from studio_receipt import selected_sketch,studio_report
    if not re.fullmatch(r'forge-[a-f0-9]{20}-trellis[0-9]+',release):raise ValueError('Unknown release')
    base=Path.home()/'demoBuild/prompts-night'
    sys.path.append(str(base/release/'Tools/Forge'))
    from PIL import Image
    stats=collections.Counter()
    packet=[]
    for folder in sorted((base/'jobs').iterdir()):
        if not re.fullmatch('p[0-9a-f]{32}',folder.name) or folder.is_symlink() or not folder.is_dir():continue
        state=folder/'state.json'
        try:
            ack=json.loads((folder/'.settled.json').read_bytes())
            info=json.loads(state.read_bytes())
            status=info['stage']
            if status not in ('ready','failed') or ack.get('stage')!=status:continue
            if ack['key']!=folder.name or state.stat().st_mtime_ns!=ack['generated_ns']:continue
        except (OSError,ValueError,KeyError):continue
        if mode not in ('all','sketch') and mode!=status:continue
        digest=info.get('result','') if status=='ready' else ''
        if wanted is not None:
            token=hashlib.sha256((folder.name+'|'+status+'|'+digest).encode()).hexdigest()
            if token not in wanted:continue
        stats[status]+=1
        if mode=='sketch':
            if status=='ready' and (not re.fullmatch('[a-f0-9]{64}',digest) or ack.get('result')!=digest):continue
            try:
                data=selected_sketch(folder,info)
                if not data:continue
                with Image.open(io.BytesIO(data),formats=['PNG']) as src:
                    if max(src.size)>2048 or min(src.size)<16:continue
                    image=src.convert('RGBA')
                    image.thumbnail((448,448),Image.Resampling.LANCZOS)
                    out=io.BytesIO()
                    image.info.clear()
                    image.save(out,format='PNG')
                packet.append(dict(key=folder.name,state=status,bundle=digest,
                                   sketch=base64.b64encode(out.getvalue()).decode()))
                stats['sketches']+=1
            except (OSError,ValueError,KeyError,TypeError):stats['unavailable']+=1
            continue
        row=dict(key=folder.name,state=status,bundle=digest,report=studio_report(folder,info))
        if status=='failed':
            # Only generated artifacts. Do not glob for images: some work
            # folders also contain a private reference with unknown provenance.
            for path,art in [(folder/'preview.png',info.get('art','concept')),
                             (folder/'Portraits'/(folder.name+'.png'),'bind'),
                             (folder/'Concepts/1.png','concept')]:
                if art not in ('concept','bind'):continue
                if not path.is_file() or path.is_symlink() or path.stat().st_size>12<<20:continue
                try:
                    with Image.open(path,formats=['PNG']) as src:
                        if max(src.size)>5000:continue
                        image=src.convert('RGBA')
                        image.thumbnail((512,512),Image.Resampling.LANCZOS)
                        out=io.BytesIO()
                        image.info.clear()
                        image.save(out,format='PNG')
                    row.update(art=art,thumb=base64.b64encode(out.getvalue()).decode())
                    stats['failed_with_art']+=1
                    break
                except (OSError,ValueError):continue
        if status=='ready':
            path=folder/'Export'/(folder.name+'.pns')
            if (path.is_file() and not path.is_symlink() and path.stat().st_size<=44<<20 and
                    hashlib.sha256(path.read_bytes()).hexdigest()==info.get('result')==ack.get('result')):
                try:
                    clip,reel=review(path,folder.name)
                    row.update(clip=clip,reel=base64.b64encode(reel).decode())
                    stats['ready_reels']+=1
                except Exception as err:stats['unavailable_'+type(err).__name__]+=1
        packet.append(row)
    return dict(stats=dict(stats),rows=packet)


def apply_sketches(rows, path='file:/var/lib/promptknight/game.sqlite?mode=rw'):
    import sqlite3,hashlib
    db=sqlite3.connect(path,uri=True,timeout=8)
    added=0
    with db:
        for row in rows:
            key,status,bundle=row['key'],row['state'],row['bundle']
            if not re.fullmatch('p[0-9a-f]{32}',key) or status not in ('ready','failed'):
                raise ValueError('Invalid historical row')
            if status=='ready' and not re.fullmatch('[0-9a-f]{64}',bundle):raise ValueError('Missing bundle hash')
            data=base64.b64decode(row['sketch'],validate=True)
            if not data.startswith(b'\x89PNG\r\n\x1a\n') or len(data)>2<<20:raise ValueError('Invalid thumbnail')
            # Check again inside the write. A queued retry, new bundle or
            # live worker receipt always wins over this one-off migration.
            cur=db.execute("""INSERT INTO studio_inputs(skin,sketch,sketch_sha)
              SELECT id,?,? FROM skins WHERE id=? AND
                ((?='ready' AND state='ready' AND bundle=?) OR
                 (?='failed' AND state IN ('failed','refunded')))
              ON CONFLICT(skin) DO UPDATE SET sketch=excluded.sketch,
                sketch_sha=excluded.sketch_sha WHERE studio_inputs.sketch IS NULL""",
              (data,hashlib.sha256(data).hexdigest(),key,status,bundle,status))
            added+=cur.rowcount
    db.close()
    return added


def apply(rows):
    import sqlite3
    path='file:/var/lib/promptknight/game.sqlite?mode=rw'
    db=sqlite3.connect(path,uri=True,timeout=8)
    changed=0
    with db:
        for row in rows:
            if not re.fullmatch('p[0-9a-f]{32}',row['key']) or row['state'] not in ('ready','failed'):
                raise ValueError('Invalid historical row')
            art,clip=row.get('art',''),row.get('clip','')
            report=json.dumps(row['report'],separators=(',',':'))
            if art not in ('','concept','bind') or clip not in ('','run','walk','idle') or len(report)>2300:
                raise ValueError('Unexpected review metadata')
            thumb=base64.b64decode(row.get('thumb',''),validate=True) or None
            reel=base64.b64decode(row.get('reel',''),validate=True) or None
            if thumb and (not thumb.startswith(b'\x89PNG\r\n\x1a\n') or len(thumb)>2<<20):raise ValueError('Unexpected preview')
            if reel and (not reel.startswith(b'\xff\xd8') or len(reel)>2<<20):raise ValueError('Unexpected reel')
            bundle=row.get('bundle','')
            if reel and (row['state']!='ready' or not re.fullmatch('[0-9a-f]{64}',bundle)):
                raise ValueError('Missing bundle hash')
            # Never overwrite current receipts. Only link a matching terminal
            # request. No writes to the request, account or payment tables.
            cur=db.execute("""INSERT INTO studio_reports (skin,report,art,thumb,clip,reel)
                    SELECT id,?,?,?,?,? FROM skins WHERE id=? AND (state=? OR (state='refunded' AND ?='failed'))
                      AND (coalesce(bundle,'')=? OR ?='failed')
                    ON CONFLICT(skin) DO NOTHING""",
                    (report,art,thumb,clip,reel,row['key'],row['state'],row['state'],bundle,row['state']))
            changed+=cur.rowcount
    db.close()
    return changed


def stored(run,server):
    """Read final immutable assets when a later repair replaced the worker's original."""
    import collections,hashlib,shlex
    from types import SimpleNamespace
    import requests
    from cloud import env,CREDS,ROOT
    sys.path[:0]=[str(ROOT/'Tools/Art'),str(ROOT/'Tools/Forge')]
    query="""import sqlite3,json
db=sqlite3.connect('file:/var/lib/promptknight/game.sqlite?mode=ro',uri=True)
rows=db.execute('''SELECT id,bundle FROM skins WHERE state='ready' AND length(bundle)=64
    AND NOT EXISTS (SELECT 1 FROM studio_reports WHERE skin=skins.id)''')
print(json.dumps(rows.fetchall()))"""
    missing=json.loads(run(server,'sudo -n -u promptknight python3 -IB -c '+shlex.quote(query),b''))
    creds=env(CREDS)
    url=creds['PK_STORE_URL']
    if not re.fullmatch(r'https://promptknight-assets\.[\w-]+\.workers\.dev',url):
        raise ValueError('Unexpected store')
    stats=collections.Counter()
    rows=[]
    with requests.Session() as session:
        session.trust_env=False
        for key,digest in missing:
            if not re.fullmatch(r'p[0-9a-f]{32}',key) or not re.fullmatch(r'[0-9a-f]{64}',digest):
                raise ValueError('Unexpected skin')
            stats['ready']+=1
            with session.get(url+'/skin/'+digest+'.pns',headers={'Authorization':'Bearer '+creds['PK_STORE_KEY']},
                             timeout=90,allow_redirects=False,stream=True) as response:
                if response.status_code!=200:raise ValueError('Asset unavailable')
                payload=response.raw.read((44<<20)+1)
            if len(payload)>44<<20 or hashlib.sha256(payload).hexdigest()!=digest:raise ValueError('Bad content')
            clip,reel=review(SimpleNamespace(read_bytes=lambda:payload),key)
            rows.append(dict(key=key,bundle=digest,state='ready',clip=clip,
                             reel=base64.b64encode(reel).decode(),report={'step':'ready'}))
            stats['ready_reels']+=1
    return dict(stats=dict(stats),rows=rows)


def main():
    import inspect,shlex
    from cloud import ROOT,operator
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('release')
    parser.add_argument('--mode',choices=('ready','failed','all','store','sketch'),default='all',
                        help='store recovers final previews from game packages. sketch collects only retained generated sketches.')
    parser.add_argument('--apply',action='store_true',help='Insert missing private reports only')
    args=parser.parse_args()
    if not re.fullmatch('forge-[a-f0-9]{20}-trellis[0-9]+',args.release):raise SystemExit('Invalid release')
    def run(host,cmd,body):
        if not re.fullmatch(r'(?:[\w.-]+@)?[\w.-]+',host) or host.startswith('-'):raise ValueError('Expected SSH alias')
        return subprocess.run(['ssh','-T','-oBatchMode=yes','-oConnectTimeout=15',host,cmd],input=body,
                   stdout=subprocess.PIPE,check=True,timeout=660).stdout
    def finish(data):
        print('Historical reports',data['stats'],flush=True)
        if args.apply and data['rows']:
            fn=apply_sketches if args.mode=='sketch' else apply
            insert='import sys,json,re,base64\n'+inspect.getsource(fn)+f'\nprint({fn.__name__}(json.load(sys.stdin)))'
            result=run(server,'sudo -n -u promptknight python3 -IB -c '+shlex.quote(insert),
                       json.dumps(data['rows']).encode())
            print('New reports',int(result))
    server=operator("PK_DEPLOY_HOST")
    if args.mode=='store':
        finish(stored(run,server))
        return
    # Match only existing terminal jobs on this server. Don't send QA
    # captures, outdated versions, or any player identity to either side.
    tokens="""import sqlite3,json,hashlib
db=sqlite3.connect('file:/var/lib/promptknight/game.sqlite?mode=ro',uri=True)
rows=db.execute('''SELECT id,case when state='ready' then state else 'failed' end,
    case when state='ready' then coalesce(bundle,'') else '' end
    FROM skins WHERE state IN ('ready','failed','refunded') AND NOT EXISTS
    (SELECT 1 FROM studio_reports WHERE skin=skins.id)''')
print(json.dumps([hashlib.sha256('|'.join(row).encode()).hexdigest() for row in rows]))
"""
    if args.mode=='sketch':
        tokens=tokens.replace("studio_reports WHERE skin=skins.id", "studio_inputs WHERE skin=skins.id AND sketch IS NOT NULL")
    wanted=json.loads(run(server,'sudo -n -u promptknight python3 -IB -c '+shlex.quote(tokens),b''))
    if not all(re.fullmatch('[0-9a-f]{64}',v) for v in wanted):raise SystemExit('Bad report match')
    if not wanted:print('No missing reports');return
    archive=io.BytesIO()
    with zipfile.ZipFile(archive,'w') as z:
        z.writestr('matches.json',json.dumps(wanted))
        for module in ['Server/worker/studio_receipt.py','Tools/Art/beats.py',
                       'Tools/Art/night_bundle.py','Server/ops/admin_history.py']:
            z.write(ROOT/module,Path(module).name)
    # The helper archive contains source code only. Don't store player data
    # in intermediary files on the operator's machine.
    runner="""import tempfile,sys,os,json,contextlib
from pathlib import Path
with tempfile.TemporaryDirectory() as tmp:
    archive=Path(tmp)/'reader.zip'
    archive.write_bytes(sys.stdin.buffer.read())
    sys.path.insert(0,str(archive))
    import admin_history,zipfile
    with zipfile.ZipFile(archive) as z:
        wanted=set(json.loads(z.read('matches.json')))
    with contextlib.redirect_stdout(sys.stderr):
        packet=admin_history.collect(sys.argv[1],sys.argv[2],wanted)
    if sys.argv[3]!='apply':del packet['rows']
    print(json.dumps(packet,separators=(',',':')))
"""
    command=('umask 077; OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1 CUDA_VISIBLE_DEVICES=-1 '
             'nice -n 16 "$HOME/code/TRELLIS.2/.venv/bin/python" -IB -c '+shlex.quote(runner)+' '+args.release+' '+args.mode+(' apply' if args.apply else ' inspect'))
    data=json.loads(run(os.getenv('SABIN_HOST','sabin'),command,archive.getvalue()))
    finish(data)


if __name__=='__main__':main()
