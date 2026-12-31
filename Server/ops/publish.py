"""Stage one tested Mac, Linux or Windows archive, publish privately to R2, then promote.

For a multiplayer protocol change, stage here and use release_set.py for the cutover.

    .venv/bin/python Server/ops/publish.py stage
    .venv/bin/python Server/ops/publish.py publish
    .venv/bin/python Server/ops/publish.py verify

Add --platform linux or --platform windows for x86-64. The game builder
writes a tested archive and receipt to Builds. The operator's staging area
and upload journals remain private. Promotion swaps one platform manifest.
"""
import concurrent.futures as futures
import sys
import hashlib, json, os, plistlib, re, shutil, subprocess, tempfile, time, zipfile
from argparse import ArgumentParser
from pathlib import Path

import requests
from cloud import CREDS, OPS, ROOT, SITE, env
from deploy import run

sys.path.insert(0,str(ROOT/"Tools"))
import sign_mac

GAME=sign_mac.SOURCE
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
    if version_tuple(version)>=(0,7,0):
        check(report.get("update_receipt") is True and
              report.get("helper_sha256")==digest(GAME/"Contents/Helpers/PromptKnightUpdate"),
              "Run the packaged game and verify its embedded update helper")
    check(report["signed_locally"]==(GAME!=sign_mac.SIGNED), "Use --developer-id for a notarized game and its matching playtest")
    return version,report,OUTPUT/f"PromptKnight-{version}-Mac.zip"

def stage():
    version,report,destination=product()
    subprocess.run(["codesign","--verify","--deep","--strict",GAME],check=True)
    notarized=GAME==sign_mac.SIGNED
    if notarized:
        sign_mac.verify(GAME,ticket=True)
    else:
        sign_mac.check_permissions(GAME)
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
        if notarized:
            sign_mac.verify(restored,ticket=True)
        program=restored/main.relative_to(GAME)
        check(program.is_file() and os.access(program,os.X_OK) and digest(program)==checked,"Extraction failed")
        item=dict(version=version,sha256=digest(temp),bytes=temp.stat().st_size,notarized=notarized)
        temp.replace(destination)
        atomic(destination.with_suffix(".json"),item)
    print("Ready",destination.name,item,flush=True)

def meta():
    version,report,path=product()
    item=json.loads(path.with_suffix(".json").read_text())
    check(item["version"]==version and item["bytes"]==path.stat().st_size and digest(path)==item["sha256"] and
          item["notarized"]==(GAME==sign_mac.SIGNED), "The staged archive changed or has a different signing profile")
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

SUFFIX = {"mac":"Mac.zip", "linux":"Linux-x86_64.tar.gz", "windows":"Windows-x86_64.zip"}

def desktop_product(platform):
    check(platform in ("linux","windows"),"Unexpected desktop platform")
    config=(ROOT/"Config/DefaultGame.ini").read_text()
    m=re.search(r"^ProjectVersion=(\d+\.\d+\.\d+)$",config,re.M)
    check(m,"Missing build version")
    version=m.group(1)
    name=f"PromptKnight-{version}-{SUFFIX[platform]}"
    return version, ROOT/"Builds"/name, OUTPUT/name

def check_publisher(path,platform,version):
    # Archives older than 0.8.6 remain valid inputs for a differential update.
    if platform!="windows" or version_tuple(version)<(0,8,6):
        return
    from Windows import authenticode
    tools=os.environ.get("PK_WINDOWS_SIGNING_TOOLS")
    check(tools,"Set PK_WINDOWS_SIGNING_TOOLS to verify the Windows release")
    verified=authenticode.verify_archive(path,Path(tools).resolve(strict=True))
    check(set(verified)==set(authenticode.PROGRAMS),"Incomplete Authenticode verification")
    print("Verified Windows publisher and timestamps",len(verified),"programs",flush=True)

def stage_desktop(platform):
    label=platform.capitalize()
    version,source,path=desktop_product(platform)
    check(source.is_file() and not source.is_symlink(),f"Missing {label} archive")
    data=json.loads(source.with_name(source.name+".json").read_bytes())
    renderers={"linux":("Default Vulkan","Software Vulkan SM5"), "windows":("Direct3D 11","Direct3D 12")}
    check(data["platform"]==label+" x86_64" and data["build"]=="Shipping" and data["version"]==version and
          data["archive"]==source.name and data["trial_count"]>0 and data["loaded"] and
          data["renderer"] in renderers[platform] and data["ran_seconds"]>0 and
          data["assets"]["pak"]>0 and data["assets"]["utoc"]>0, f"Missing packaged {label} launch or asset checks")
    if version_tuple(version)>=(0,7,0):
        check(data.get("update_receipt") is True and data.get("lobby_seconds",0)>0,
              f"Missing {label} update helper launch receipt")
    with tempfile.TemporaryDirectory(dir=OUTPUT) as d:
        temp=Path(d)/source.name
        shutil.copyfile(source,temp)
        item=dict(version=version,bytes=temp.stat().st_size,sha256=digest(temp))
        check(item["sha256"]==data["sha256"] and item["bytes"]==data["bytes"] and item["bytes"]>2048,
              f"{label} archive changed since testing")
        check(source.with_name(source.name+".sha256").read_text()==item["sha256"]+"  "+source.name+"\n",
              f"Incorrect {label} checksum file")
        check_publisher(temp,platform,version)
        temp.replace(path)
        atomic(path.with_suffix(".json"),item)
    print("Ready",path.name,item,flush=True)

def desktop_meta(platform,version=None):
    # A later cook may have advanced the project while a multipart upload
    # was in flight. Only resume from a previously tested, staged archive.
    if version is None:
        version,_,path=desktop_product(platform)
    else:
        version_tuple(version)
        path=OUTPUT/f"PromptKnight-{version}-{SUFFIX[platform]}"
    item=json.loads(path.with_suffix(".json").read_text())
    check(item["version"]==version and item["bytes"]==path.stat().st_size and digest(path)==item["sha256"],
          f"Staged {platform.capitalize()} build changed")
    check_publisher(path,platform,version)
    return path,item

def upload(path,item,platform="mac",*,delta=False):
    keys=env(CREDS)
    endpoint=keys["PK_STORE_URL"]
    check(re.fullmatch(r"https://promptknight-assets\.[\w-]+\.workers\.dev",endpoint),"Unexpected asset endpoint")
    key=keys["PK_PUBLISH_KEY"]
    url=endpoint+"/release/"+item["sha256"]+(".pkd" if delta else ".zip" if platform in ("mac","windows") else ".tar.gz")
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

def version_tuple(value):
    check(re.fullmatch(r"\d+\.\d+\.\d+",value),"Invalid archive version")
    return tuple(map(int,value.split(".")))

def unpack(file,where,platform):
    where.mkdir()
    if platform=="mac":
        subprocess.run(["/usr/bin/ditto","-x","-k",file,where],check=True)
        app=where/"PromptKnight.app"
        subprocess.run(["codesign","--verify","--deep","--strict",app],check=True)
        return app
    if platform=="windows":
        with zipfile.ZipFile(file) as bundle:
            seen=set()
            for item in bundle.infolist():
                name=item.filename
                path=Path(name)
                check((name=="PromptKnight/PromptKnight.exe" or name.startswith("PromptKnight/Game/"))
                      and path.as_posix()==name and not item.is_dir() and ".." not in path.parts and
                      not any(c in name for c in ("\\",":")) and name.casefold() not in seen,
                      "Unexpected Windows ZIP member")
                seen.add(name.casefold())
                # Windows does not expose POSIX execute bits. Match Go's
                # Windows inventory when building the delta on macOS.
                dest=Path(bundle.extract(item,where))
                dest.chmod(0o644)
        game=where/"PromptKnight/Game"
        for rel in ("Version.txt","PromptsNight.exe","PromptsNight/Binaries/Win64/PromptsNight-Win64-Shipping.exe"):
            check((game/rel).is_file(),"Incomplete Windows game")
        check((game.parent/"PromptKnight.exe").is_file(),"Missing Windows launcher")
        return game
    check(platform=="linux","Unknown archive platform")
    import tarfile
    with tarfile.open(file,"r:gz") as bundle:
        for member in bundle:
            check(member.isfile() and Path(member.name).parts[0]=="PromptKnight","Unexpected Linux member")
        bundle.extractall(where,filter="data")
    return where/"PromptKnight"

def make_delta(path,item,platform,previous,*,dry=False,history=None):
    # Only generate a patch against bytes users actually downloaded.
    old=previous["version"]
    new=item["version"]
    check(version_tuple(new)>version_tuple(old),"Release must advance")
    name=SUFFIX[platform]
    base=OUTPUT/f"PromptKnight-{old}-{name}"
    check(base.is_file() and base.stat().st_size==previous["bytes"] and
          digest(base)==previous["sha256"],"Original published archive required for a binary patch")
    check(digest(path)==item["sha256"],"New archive has changed")
    check(not previous.get("notarized") or item.get("notarized"),"A notarized build must remain notarized")
    with tempfile.TemporaryDirectory(dir=OUTPUT) as tmp:
        scratch=Path(tmp)
        src=unpack(base,scratch/"before",platform)
        target=unpack(path,scratch/"after",platform)
        helper=Path("Contents/Helpers/PromptKnightUpdate") if platform=="mac" else Path("PromptKnightUpdate")
        if platform=="windows":
            for tree,ver in ((src,old),(target,new)):
                check((tree/"Version.txt").read_text().strip()==ver, "Mismatch in Windows payload version")
        elif not dry:
            check((src/helper).is_file() and (target/helper).is_file(),"A game archive is missing its updater")
        dest=OUTPUT/f"PromptKnight-{platform}-{old}-to-{new}{'-test' if dry else ''}.pkd"
        patch=scratch/"patch"
        args=["go","run","./cmd/pkdelta","-platform",platform,"-from",old,"-to",new,
              "-before",src,"-after",target,"-out",patch]
        if history is not None:
            route=scratch/"history.json"
            route.write_text(json.dumps(history,separators=(',',':')))
            args.extend(["-history",route])
        if item.get("notarized"):args.append("-notarized")
        if dry:args.append("-test")
        subprocess.run(args,cwd=ROOT/"Server",check=True)
        index=patch.with_suffix(".json")
        data=json.loads(index.read_bytes())
        check(data["release"]["bytes"] < item["bytes"],"Review unexpectedly large update")
        patch.replace(dest)
        index.replace(Path(str(dest)+".json"))
    return dest, data

def next_delta(path,item,platform):
    with requests.get(ORIGIN+"/v1/release",timeout=30,allow_redirects=False) as r:
        r.raise_for_status()
        previous=r.json().get(platform)
    if not previous or version_tuple(previous["version"])<(0,7,0):
        return None  # 0.7.0 is the first player with a built-in verifier.
    if previous["version"]==item["version"]:
        check(previous["sha256"]==item["sha256"],"Published archive has different bytes")
        return None
    return make_delta(path,item,platform,previous)

def promote_delta(data):
    script=r"""
import fcntl,json,os,pathlib,re,sys,tempfile
env=json.load(sys.stdin)
assert set(env)=={'release','signature'} and re.fullmatch(r'[A-Za-z0-9+/]{86}==',env['signature'])
v=env["release"]
assert v['format']=='PromptKnight/delta-1' and 0 < v['bytes'] <= 12 << 30 and 0 < v['installed'] <= 12 << 30
assert all(re.fullmatch(r'[a-f0-9]{64}',v[k]) for k in ('base','target'))
assert type(v['notarized']) is bool and (v['platform']=='mac' or not v['notarized'])
assert v['platform'] in ('mac','linux','windows') and re.fullmatch(r'\d+\.\d+\.\d+',v['from'])
assert re.fullmatch(r'\d+\.\d+\.\d+',v['to']) and re.fullmatch(r'[a-f0-9]{64}',v['sha256'])
root=pathlib.Path('/var/lib/promptknight')
lock=os.open(root,os.O_RDONLY|os.O_DIRECTORY)
fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
dest=root/('delta-'+v['platform']+'-'+v['from']+'.json')
active=json.loads((root/('release.json' if v['platform']=='mac' else 'release-'+v['platform']+'.json')).read_bytes())
assert active['version']==v['from'], 'Release base has moved'
assert tuple(map(int,v['to'].split('.'))) > tuple(map(int,v['from'].split('.'))), 'Update must advance'
assert not active.get('notarized') or v['notarized'], 'Missing Developer ID ticket'
if dest.exists():
    prev=json.loads(dest.read_bytes())
    assert prev==env, 'A different signed step already exists'
with tempfile.NamedTemporaryFile('w',dir=root,delete=False) as stream:
    json.dump(env,stream)
    stream.flush()
    os.fsync(stream.fileno())
os.replace(stream.name,dest)
"""
    import shlex
    run("sudo -nu promptknight /usr/bin/python3 -I -c "+shlex.quote(script),input=json.dumps(data).encode())

def check_delta(index):
    v=index["release"]
    route=ORIGIN+"/v1/updates/"+v["platform"]+"/"+v["from"]
    with requests.get(route,timeout=30,allow_redirects=False) as res:
        check(res.status_code==200 and res.json()==index,"Signed public patch record mismatch")
    with requests.get(route+"/"+v["sha256"],timeout=90,stream=True,allow_redirects=False) as res:
        verify_stream(res,v)
    print("Verified signed binary patch over HTTPS",v["from"],"to",v["to"],v["bytes"],flush=True)

def promote(item,platform="mac"):
    # Never transmit the publish capability or the local archive to the VPS.
    script=r"""
import fcntl,json,os,pathlib,re,sys,tempfile
v=json.loads(sys.argv[1])
target=sys.argv[2]
assert target in ('mac','linux','windows')
keys={'version','sha256','bytes'}
if target=='mac':
    keys.add('notarized')
    assert type(v['notarized']) is bool
assert set(v)==keys and re.fullmatch(r'\d+\.\d+\.\d+',v['version'])
assert re.fullmatch('[0-9a-f]{64}',v['sha256']) and v['bytes']>0
root=pathlib.Path('/var/lib/promptknight')
lock=os.open(root,os.O_RDONLY|os.O_DIRECTORY)
fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
dest=root/('release.json' if target=='mac' else 'release-'+target+'.json')
if dest.exists():
    previous=json.loads(dest.read_text())
    prior=tuple(map(int,previous['version'].split('.')))
    assert previous==v or tuple(map(int,v['version'].split('.'))) > prior, 'Version already published or newer version online'
    assert not previous.get('notarized') or v.get('notarized'), 'Missing Developer ID ticket'
    if previous!=v and prior>=(0,7,0):
        step=json.loads((root/('delta-'+target+'-'+previous['version']+'.json')).read_bytes())['release']
        assert step['platform']==target and step['from']==previous['version'] and step['to']==v['version']
        assert step['notarized']==v.get('notarized',False)
with tempfile.NamedTemporaryFile('w',dir=root,delete=False) as stream:
    json.dump(v,stream)
    stream.flush()
    os.fsync(stream.fileno())
os.replace(stream.name,dest)
"""
    import shlex
    run("sudo -nu promptknight /usr/bin/python3 -I - "+shlex.quote(json.dumps(item))+" "+shlex.quote(platform),input=script.encode())
    print("Promoted",item["version"],flush=True)

def public(path,item,platform="mac"):
    route="/download/"+platform
    head={"Accept-Encoding":"identity"}
    def fetch(route,method="GET",**headers):
        return requests.request(method,ORIGIN+route,headers={**head,**headers},allow_redirects=False,
                                stream=True,timeout=(10,180))
    with fetch("/v1/release") as r:
        check(r.status_code==200 and r.json().get("available") and r.json().get(platform)==item,"Unexpected release")
    with fetch(route+".sha256") as r:
        check(r.status_code==200 and r.text==item["sha256"]+"  "+path.name+"\n","Checksum download mismatch")
    with fetch(route,"HEAD") as r:
        check(r.status_code==200 and int(r.headers["Content-Length"])==item["bytes"] and
              r.headers["X-Checksum-SHA256"]==item["sha256"] and path.name in r.headers["Content-Disposition"] and
              r.headers["Accept-Ranges"]=="bytes","Missing download metadata")
        etag=r.headers["ETag"]
    with fetch(route,Range="bytes=-2048",**{"If-Range":etag}) as r:
        size=item["bytes"]
        check(r.status_code==206 and r.headers["Content-Range"]==f"bytes {size-2048}-{size-1}/{size}",
              "Resume request rejected")
        with path.open("rb") as f:
            f.seek(-2048,2)
            check(r.content==f.read(),"Resume test mismatch")
    with fetch(route) as r:verify_stream(r,item)
    print("Downloaded a complete copy over HTTPS and tested byte range resume",flush=True)
    receipt="Release.json" if platform=="mac" else "Release"+platform.capitalize()+".json"
    atomic(ROOT/"Proof/Validation/Online"/receipt,dict(url=ORIGIN+route,verified=["origin","https","range","checksum"],**item))

def main(action,platform="mac",staged_version=None):
    check(staged_version is None or (platform in ("linux","windows") and action in {"publish","verify"}),
          "Use --staged-version for an existing staged desktop build")
    os.umask(0o077)
    OUTPUT.mkdir(mode=0o700,parents=True,exist_ok=True)
    if action=="stage":return stage() if platform=="mac" else stage_desktop(platform)
    path,item=meta() if platform=="mac" else desktop_meta(platform,staged_version)
    if action=="publish":
        patch=next_delta(path,item,platform)
        upload(path,item,platform)
        if patch:
            file,data=patch
            upload(file,data["release"],platform,delta=True)
            promote_delta(data)
        promote(item,platform)
        if patch:check_delta(data)
    public(path,item,platform)

if __name__=="__main__":
    p=ArgumentParser(description=__doc__)
    p.add_argument("action",choices=("stage","publish","verify"))
    p.add_argument("--platform",choices=tuple(SUFFIX),default="mac")
    p.add_argument("--developer-id", action="store_true", help="Require a notarized Mac archive")
    p.add_argument("--staged-version",help="Publish or verify a previously staged desktop version after the next cook")
    args=p.parse_args()
    if args.developer_id:
        if args.platform!="mac":p.error("--developer-id is for macOS only")
        GAME=sign_mac.SIGNED
    main(args.action,args.platform,args.staged_version)
