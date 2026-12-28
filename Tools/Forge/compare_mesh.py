"""One-off Meshy image-to-3D bench. Never called by the game or local forge.
Use MESHY_API_KEY or --env-file. Persist task IDs before polling, never signed links.
"""
import argparse,base64,hashlib,json,os,re,time
from pathlib import Path
import requests
ROOT='https://api.meshy.ai/openapi/v2/'
SETTINGS=dict(ai_model='meshy-7.5',texture_model='meshy-7',enable_pbr=True,
              should_remesh=True,topology='triangle',target_polycount=72000,
              texture_resolution='2k',should_texture=True,image_enhancement=False,target_formats=['glb'])

def key(path):
    if not path:return os.environ['MESHY_API_KEY']
    for line in path.read_text().splitlines():
        m=re.match(r'^\s*(?:export )?MESHY_API_KEY\s*=\s*(.+)',line)
        if m:return m[1].strip().strip('"\'')
    raise SystemExit('MESHY_API_KEY missing')

def record(path,data):
    tmp=path.with_suffix('.update')
    tmp.write_text(json.dumps(data,indent=2)+'\n')
    tmp.replace(path)
def main():
    args=argparse.ArgumentParser()
    args.add_argument('--env-file',type=Path)
    args.add_argument('--max-credits',type=int,default=0)
    args.add_argument('--out',type=Path,default=Path('Art/Meshy'))
    args.add_argument('sources',nargs='*',type=Path)
    a=args.parse_args()
    hdr={'Authorization':'Bearer '+key(a.env_file)}
    def get(part):
        r=requests.get(ROOT+part,headers=hdr,timeout=30)
        r.raise_for_status()
        return r.json()
    balance=get("balance")
    print("Available credits",balance['balance'])
    folder=a.out
    folder.mkdir(exist_ok=True,parents=True)
    for path in a.sources:
        receipt=folder/(path.stem+'.json')
        dest=folder/(path.stem+'.glb')
        blob=path.read_bytes()
        sha=hashlib.sha256(blob).hexdigest()
        if receipt.exists():
            rec=json.loads(receipt.read_text())
            if rec['input_sha256']!=sha:raise RuntimeError("New image at old job path")
            if dest.exists() and rec.get('output_sha256')==hashlib.sha256(dest.read_bytes()).hexdigest():continue
            if not rec.get('id'):raise RuntimeError("Unconfirmed submission. Reconcile with Meshy before continuing.")
        else:
            used=sum(json.loads(f.read_text()).get('reserved',0) for f in folder.glob('*.json'))
            if used+30>min(a.max_credits,150) or get('balance')['balance']<30:
                raise SystemExit('Insufficient credit allowance for the next comparison')
            rec=dict(input_sha256=sha,settings=SETTINGS,reserved=30,started=time.time())
            with receipt.open('x') as file:json.dump(rec,file,indent=2)
            r=requests.post(ROOT+'image-to-3d',headers=hdr,json=dict(SETTINGS,image_url='data:image/png;base64,'+base64.b64encode(blob).decode()),timeout=90)
            if r.status_code!=202:
                rec.update(response=r.status_code)
                if 400<=r.status_code<500:rec.update(reserved=0)
                record(receipt,rec)
                raise SystemExit('Submission failed '+str(r.status_code)+' '+str(r.json().get('message',''))[:180])
            rec.update(id=r.json()['id'])
            record(receipt,rec)
        prev=''
        while True:
            task=get('tasks/'+rec['id'])
            state=task["status"]
            if state!=prev:
                print(path.stem,state,flush=True)
                prev=state
            rec.update(status=state,consumed_credits=task.get('consumed_credits'),time_seconds=round(time.time()-rec['started'],2))
            record(receipt,rec)
            if state=='SUCCEEDED':break
            if state not in ('PENDING','IN_PROGRESS','PROCESSING','QUEUED'):
                raise RuntimeError('Mesh generation stopped: '+state)
            time.sleep(12)
        url=task['output']['model_urls']['glb']
        if not url.startswith('https://'):raise RuntimeError('Unexpected model URL')
        res=requests.get(url,timeout=120)
        if res.status_code!=200 or res.content[:4]!=b'glTF':raise RuntimeError('Download failed')
        dest.write_bytes(res.content)
        rec.update(output_sha256=hashlib.sha256(res.content).hexdigest(),bytes=len(res.content))
        record(receipt,rec)
        print(path.stem,rec['consumed_credits'],'credits',rec['time_seconds'],'s',flush=True)
if __name__=='__main__':main()
