"""Named integration fixtures for the deployed service. No personal profiles or real payments."""
from pathlib import Path
import argparse,base64,hashlib,json,os,re,secrets
from cloud import ROOT,OPS
import requests
URL='https://promptknight.fun'
os.umask(0o077)

def saved(name):
    assert re.fullmatch('[a-z0-9_]{1,25}',name)
    return OPS/("fixture-"+name+".json")
def credentials(name,create=False):
    dest=saved(name)
    if not dest.exists():
        if not create:raise SystemExit("Unknown fixture")
        user='pkqa_'+secrets.token_hex(5)
        with dest.open('x') as f:json.dump(dict(username=user,password=secrets.token_hex(24),email=user+'@example.test',request=secrets.token_hex(16)),f)
    assert not dest.is_symlink() and dest.stat().st_mode&0o077==0
    return json.loads(dest.read_bytes())
def request(session,path,body=None,expected=(200,)):
    r=session.request('GET' if body is None else 'POST',URL+'/v1/'+path,json=body,timeout=45,allow_redirects=False)
    if r.status_code not in expected: raise RuntimeError((path,r.status_code))
    return r.json()
def login(name,create=False):
    cfg=credentials(name,create)
    s=requests.Session()
    s.trust_env=False
    if create and "id" not in cfg:
        result=request(s,'register',{k:cfg[k] for k in ('username','email','password')},(200,409))
        if 'id' not in result:result=request(s,'login',{k:cfg[k] for k in ('username','password')})
        cfg['id']=result['id']
        # Only the private operator tool can tag a new playtest identity.
        # Loopback sessions and arbitrary signup payloads never do so.
        if URL=="https://promptknight.fun":
            from fixture_accounts import sync
            sync([cfg],write=True)
        saved(name).write_text(json.dumps(cfg))
    else:
        result=request(s,'login',{k:cfg[k] for k in ('username','password')})
        assert cfg['id']==result['id']
    return cfg,s
def link(s,dest):
    code=request(s,'link/start',{})
    request(s,'link/allow',dict(code=code['code']))
    game=request(s,'link/poll',dict(secret=code['secret']))
    assert re.fullmatch('[0-9a-f]{64}',game['token'])
    dest.parent.mkdir(mode=0o700,exist_ok=True,parents=True)
    dest.write_text(game['token'])
    dest.chmod(0o600)

def main(args):
    cfg,s=login(args.fixture,args.op in ('register','reference'))
    if args.op=='reference':
        image=ROOT/'Saved/QA/Cricket40/Plates/2.png'
        # Same body plan for the free-queue control. Vary the styling so
        # accidental reuse of an earlier result is immediately visible.
        prompt="A cobalt blue cricket with six long jointed legs, two black antennae, a bright yellow neckerchief and a brass-trimmed pair of folded wing covers. Keep the body plan in the reference. All six feet on the ground."
        payload=dict(request=cfg['request'],lane='free',prompt=prompt,reference=base64.b64encode(image.read_bytes()).decode())
        q=request(s,'queue')
        assert q['free']['online'] and q['test']
        item=request(s,'skins',payload)
        assert item['id']=='p'+hashlib.sha256((cfg['id']+'/'+cfg['request']).encode()).hexdigest()[:32]
    elif args.op=='authorize':
        assert request(s,"queue")['test']
        (OPS/'tester-id').write_text(cfg['id'])
    elif args.op=='register':return
    data=request(s,'skins')
    print('queue',data['queue'])
    for item in data['skins']:
        print({k:item.get(k) for k in ('id','state','hasReference','title','progress','message','seconds','position','ownership')})
        if args.op=='download' and item['state']=='ready':
            dest=OPS/'downloads'
            dest.mkdir(exist_ok=True)
            for kind,col,ext in [('skin','digest','pns'),('portrait','portrait','png')]:
                response=s.get(URL+'/v1/skins/'+item['id']+'/'+kind,timeout=120,allow_redirects=False)
                assert response.status_code==200 and hashlib.sha256(response.content).hexdigest()==item[col]==response.headers['X-Checksum-SHA256']
                (dest/(item['id']+'.'+ext)).write_bytes(response.content)
                print(kind,len(response.content),'verified')
if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('fixture')
    parser.add_argument('op',choices=['register','reference','status','download','authorize'])
    main(parser.parse_args())
