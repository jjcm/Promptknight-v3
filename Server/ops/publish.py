"""Stage one checked Apple silicon game archive, publish privately to R2, then promote.

    .venv/bin/python Server/ops/publish.py stage
    .venv/bin/python Server/ops/publish.py publish
    .venv/bin/python Server/ops/publish.py verify

Keep credentials, upload journals and the archive in the operator's ignored QA
directory. The only routing change is an atomic release.json swap on the VPS.
"""
import concurrent.futures as futures
import hashlib, json, os, plistlib, re, subprocess, tempfile, time, zipfile
from argparse import ArgumentParser
from pathlib import Path

import requests
from cloud import CREDS, OPS, ROOT, SITE, env
from deploy import run

GAME=ROOT/"Builds/PromptKnight.app"
OUTPUT=OPS/"archives"
RECEIPT=ROOT/"Proof/Validation/Archive.json"
ORIGIN=f"https://{SITE}"
PART=32*1024*1024

def check(condition,message):
    if not condition:raise RuntimeError(message)

def digest(file):
    with file.open("rb") as f:return hashlib.file_digest(f,"sha256").hexdigest()

def atomic(path, data):
    tmp=path.with_suffix(".new")
    tmp.write_text(json.dumps(data,indent=2)+"\n")
    tmp.replace(path)

def product():
    report=json.loads(RECEIPT.read_text())
    meta=plistlib.loads((GAME/"Contents/Info.plist").read_bytes())
    version=report["version"]
    check(re.fullmatch(r"\d+\.\d+\.\d+",version) and version==meta["CFBundleShortVersionString"],
          "Run check_app.py --assets --publish for this build")
    check(report["build"]==meta["CFBundleVersion"] and report["exe"]==meta["CFBundleExecutable"] and
          report["platform"]=="Mac arm64" and report["required_assets"] and report["loaded"] and
          "Shipping" in report["exe"] and "guest_fiddle" in report["trials"],"Not a tested shipping build")
    return version,report,OUTPUT/f"PromptKnight-{version}-Mac.zip"

def stage():
    version,report,destination=product()
    subprocess.run(["codesign","--verify","--deep","--strict",GAME],check=True)
    main=GAME/"Contents/MacOS"/report["exe"]
    checked=digest(main)
    check(checked==report["executable_sha256"],"Executable has changed since the playtest")
    for suffix in ("pak","ucas","utoc"):
        name="PromptsNight-Mac."+suffix
        check(digest(GAME/"Contents/UE/PromptsNight/Content/Paks"/name)==report[name],"Untested game assets")
    for p in GAME.rglob("*"):
        check(p.name not in ("Saved",".env",".git","client.py","cloud.env",".DS_Store","id_rsa") and
              p.suffix.lower() not in (".session",".key",".pem",".p12",".env",".sqlite",".log",".dSYM".lower()),
              f"Unexpected file in application bundle: {p.name}")
        if p.is_symlink():check(p.resolve().is_relative_to(GAME),"Symlink leaves application")
    with tempfile.TemporaryDirectory(dir=OUTPUT) as d:
        folder=Path(d)
        temp=folder/destination.name
        subprocess.run(["/usr/bin/ditto","-c","-k","--norsrc","--keepParent",GAME,temp],check=True)
        with zipfile.ZipFile(temp) as z:
            for path in map(Path,z.namelist()):
                check(not path.is_absolute() and ".." not in path.parts and
                      path.parts[0]==GAME.name,"Unexpected ZIP path")
        # Confirm executable permissions, code signatures and Apple framework
        # symlinks survive the same expand operation used by Archive Utility.
        subprocess.run(["/usr/bin/ditto","-x","-k",temp,folder],check=True)
        restored=folder/GAME.name
        subprocess.run(["codesign","--verify","--deep","--strict",restored],check=True)
        program=restored/main.relative_to(GAME)
        check(program.is_file() and os.access(program,os.X_OK) and digest(program)==checked,"Extraction failed")
        item=dict(version=version,sha256=digest(temp),bytes=temp.stat().st_size,notarized=False)
        temp.replace(destination)
        atomic(destination.with_suffix(".json"),item)
    print("Ready",destination.name,item,flush=True)

def meta():
    version,report,path=product()
    item=json.loads(path.with_suffix(".json").read_text())
    check(item["version"]==version and item["bytes"]==path.stat().st_size and digest(path)==item["sha256"],
          "The staged archive changed")
    return path,item

def call(method,url,token,*,attempts=1,**kw):
    # Never include an upload capability or a key in the log.
    for attempt in range(attempts):
        try:
            r=requests.request(method,url,headers={"Authorization":"Bearer "+token,"Accept-Encoding":"identity"},
                               timeout=(12,180),allow_redirects=False,**kw)
            if r.status_code in (200,201,204,404):return r
            last=f"HTTP {r.status_code}"
            if r.status_code not in (408,425,429,500,502,503,504,520,522,524):break
        except requests.RequestException as e:last=type(e).__name__
        if attempt+1<attempts:time.sleep(2**attempt)
    raise RuntimeError(f"R2 {method} failed ({last})")

def upload(path,item):
    keys=env(CREDS)
    endpoint=keys["PK_STORE_URL"]
    check(re.fullmatch(r"https://promptknight-assets\.[\w-]+\.workers\.dev",endpoint),"Unexpected asset endpoint")
    key=keys["PK_PUBLISH_KEY"]
    url=endpoint+"/release/"+item["sha256"]+".zip"
    journal=OUTPUT/(item["sha256"]+".upload")
    existing=call("HEAD",url,key,attempts=3)
    if existing.status_code==404:
        if journal.exists():
            state=json.loads(journal.read_text())
            check(state["partBytes"]==PART,"Upload chunk size changed")
        else:
            op=call("POST",url,key,params={"op":"begin"})
            check(op.status_code==200,"Upload unavailable")
            state=dict(id=op.json()["id"],partBytes=PART,parts={})
            atomic(journal,state)
        count=(item["bytes"]+PART-1)//PART
        check(1<=count<=200,"Review R2 chunk size")
        def piece(index):
            with path.open("rb") as f:
                f.seek((index-1)*PART)
                body=f.read(PART)
            r=call("PUT",url,key,data=body,attempts=5,params=dict(op="part",id=state["id"],number=index))
            check(r.status_code==200,"Failed to upload a chunk")
            part=r.json()
            check(part["partNumber"]==index and part["etag"],"Malformed part response")
            return part
        with futures.ThreadPoolExecutor(max_workers=3) as pool:
            jobs={pool.submit(piece,i):i for i in range(1,count+1) if str(i) not in state["parts"]}
            for job in futures.as_completed(jobs):
                state["parts"][str(jobs[job])]=job.result()
                atomic(journal,state)
                print("Uploaded",len(state["parts"]),"of",count,"parts",flush=True)
        op=call("POST",url,key,json=[state["parts"][str(i)] for i in range(1,count+1)],
                params=dict(op="finish",id=state["id"]))
        check(op.status_code==200 and op.json()["size"]==item["bytes"],"R2 size mismatch")
    else:
        check(int(existing.headers["Content-Length"])==item["bytes"],"Existing release has wrong size")
    with call("GET",url,key,stream=True,attempts=3) as r:
        verify_stream(r,item)
    journal.unlink(missing_ok=True)
    print("Verified private origin",flush=True)

def verify_stream(r,item):
    check(r.status_code==200 and int(r.headers.get("Content-Length",0))==item["bytes"],"Download metadata mismatch")
    sha=hashlib.sha256()
    size=0
    for buf in r.iter_content(2**20):
        sha.update(buf)
        size+=len(buf)
    check(sha.hexdigest()==item["sha256"] and size==item["bytes"],"Downloaded bytes do not match staged build")

def promote(item):
    # Never transmit the publish capability or the local archive to the VPS.
    script=r"""
import json,os,pathlib,re,sys,tempfile
v=json.loads(sys.argv[1])
assert set(v)=={'version','sha256','bytes','notarized'} and re.fullmatch(r'\d+\.\d+\.\d+',v['version'])
assert re.fullmatch('[0-9a-f]{64}',v['sha256']) and v['bytes']>0
root=pathlib.Path('/var/lib/promptknight')
dest=root/'release.json'
if dest.exists():
    previous=json.loads(dest.read_text())
    assert previous==v or tuple(map(int,v['version'].split('.'))) > tuple(map(int,previous['version'].split('.'))), 'Version already published or newer version online'
with tempfile.NamedTemporaryFile('w',dir=root,delete=False) as stream:
    json.dump(v,stream)
    stream.flush()
    os.fsync(stream.fileno())
os.replace(stream.name,dest)
"""
    import shlex
    run("sudo -nu promptknight /usr/bin/python3 -I - "+shlex.quote(json.dumps(item)),input=script.encode())
    print("Promoted",item["version"],flush=True)

def public(path,item):
    head={"Accept-Encoding":"identity"}
    def fetch(route,method="GET",**headers):
        return requests.request(method,ORIGIN+route,headers={**head,**headers},allow_redirects=False,
                                stream=True,timeout=(10,180))
    with fetch("/v1/release") as r:
        check(r.status_code==200 and r.json()==dict(available=True,mac=item,url="/download/mac"),"Unexpected release")
    with fetch("/download/mac","HEAD") as r:
        check(r.status_code==200 and int(r.headers["Content-Length"])==item["bytes"] and
              r.headers["X-Checksum-SHA256"]==item["sha256"] and path.name in r.headers["Content-Disposition"] and
              r.headers["Accept-Ranges"]=="bytes","Missing download metadata")
        etag=r.headers["ETag"]
    with fetch("/download/mac",Range="bytes=-2048",**{"If-Range":etag}) as r:
        size=item["bytes"]
        check(r.status_code==206 and r.headers["Content-Range"]==f"bytes {size-2048}-{size-1}/{size}",
              "Resume request rejected")
        with path.open("rb") as f:
            f.seek(-2048,2)
            check(r.content==f.read(),"Resume test mismatch")
    with fetch("/download/mac") as r:verify_stream(r,item)
    print("Downloaded a complete copy over HTTPS and tested byte range resume",flush=True)
    atomic(ROOT/"Proof/Validation/Online/Release.json",
           dict(url=ORIGIN+"/download/mac",verified=["origin","https","range"],**item))

def main(action):
    os.umask(0o077)
    OUTPUT.mkdir(mode=0o700,parents=True,exist_ok=True)
    if action=="stage":return stage()
    path,item=meta()
    if action=="publish":
        upload(path,item)
        promote(item)
    public(path,item)

if __name__=="__main__":
    p=ArgumentParser(description=__doc__)
    p.add_argument("action",choices=("stage","publish","verify"))
    main(p.parse_args().action)
