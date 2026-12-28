"""Provision only the dedicated PromptKnight resources. Keep the account token on this Mac."""
from pathlib import Path
import argparse,os,json,re,secrets,requests
ROOT=Path(__file__).resolve().parents[2]
OPS=ROOT/"Saved/QA/Ops"
CREDS=OPS/"cloud.env"
SITE="promptknight.fun"
SCRIPT="promptknight-assets"
BUCKET="promptknight-assets"
def env(file):
    result={}
    for line in file.read_text().splitlines():
        k,_,v=line.strip().removeprefix('export ').partition('=')
        if k and v:result[k.strip()]=v.strip().strip("'\"")
    return result

def operator(name):
    # Host details stay in the operator's private environment and are only
    # required when invoking an action that uses that host.
    path=OPS/"hosts.env"
    value=os.environ.get(name) or (env(path).get(name) if path.exists() else None)
    if not value:
        raise SystemExit(f"Set {name} in your environment or Saved/QA/Ops/hosts.env")
    return value

def save(values):
    tmp=CREDS.with_suffix(".new")
    tmp.write_text("".join(f"{k}={v}\n" for k,v in values.items()))
    os.chmod(tmp,0o600)
    tmp.replace(CREDS)

def main(args):
    os.umask(0o077)
    OPS.mkdir(parents=True,exist_ok=True)
    key=env(Path.home()/'.env')['CLOUDFLARE_TOKEN']
    def call(path,method="GET",**kw):
        r=requests.request(method,'https://api.cloudflare.com/client/v4/'+path,
            headers={'Authorization':'Bearer '+key},timeout=50,allow_redirects=False,**kw)
        try:d=r.json()
        except ValueError:raise SystemExit("Cloudflare response "+str(r.status_code))
        if not r.ok or not d.get('success'):
            raise SystemExit(f"Cloudflare {method} {path.split('/')[-1]} {r.status_code} "+repr([e.get('code') for e in d.get("errors",[])]))
        return d['result']
    z,=call("zones?name="+SITE)
    zone="zones/"+z['id']+"/"
    acct="accounts/"+z['account']['id']+"/"
    if args.dns:
        from ipaddress import IPv4Address
        IP=str(IPv4Address(operator("PK_SERVER_IP")))
        for host in [SITE,'www.'+SITE]:
            records=[r for r in call(zone+"dns_records?name="+host) if r['type'] in ('CNAME','AAAA','A')]
            if records:
                if not all(x["type"]=="A" and x["content"]==IP and not x["proxied"] for x in records):
                    raise SystemExit("Conflicting DNS, did not replace")
            else:call(zone+"dns_records","POST",json=dict(type="A",name=host,content=IP,proxied=False,ttl=300,comment="PromptKnight game service"))
            print('DNS ready',host)
    if not args.storage:return
    sub=call(acct+"workers/subdomain")['subdomain']
    assert re.fullmatch("[a-z0-9-]+",sub)
    app=acct+"workers/scripts/"+SCRIPT
    existing=any(s['id']==SCRIPT for s in call(acct+"workers/scripts"))
    bucket=any(s['name']==BUCKET for s in call(acct+"r2/buckets")["buckets"])
    if not CREDS.exists():
        if existing or bucket:raise SystemExit("Existing assets without this installation's secrets")
        save(dict(PK_STORE_KEY=secrets.token_urlsafe(40),PK_PUBLISH_KEY=secrets.token_urlsafe(40),
            PK_STORE_URL=f'https://{SCRIPT}.{sub}.workers.dev',PK_FREE_KEY=secrets.token_urlsafe(40),
            PK_RAPID_KEY=secrets.token_urlsafe(40)))
    cfg=env(CREDS)
    if not bucket:call(acct+"r2/buckets","POST",json={"name":BUCKET})
    print("Private R2 bucket ready",flush=True)
    meta=dict(main_module="assets.mjs",compatibility_date="2025-04-01",bindings=[
        {"type":"r2_bucket","name":"ASSETS","bucket_name":BUCKET},
        {"type":"secret_text","name":"GATEWAY","text":cfg["PK_STORE_KEY"]},
        {"type":"secret_text","name":"PUBLISH","text":cfg["PK_PUBLISH_KEY"]}])
    js=Path(__file__).with_name('assets.mjs').read_bytes()
    call(app,"PUT",files={"metadata":(None,json.dumps(meta),"application/json"),
               "assets.mjs":("assets.mjs",js,"application/javascript+module")})
    call(app+"/subdomain","POST",json={"enabled":True,"previews_enabled":False})
    print("Private asset origin ready")
if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dns",action="store_true")
    parser.add_argument("--storage",action="store_true")
    main(parser.parse_args())
