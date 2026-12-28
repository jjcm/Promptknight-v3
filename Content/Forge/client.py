"""Finite job client for a single Unreal skin request. Uses the player's SSH setup.
The prompt travels in JSON on stdin. No prompt text or file name is shell code.
Works with the system Python 3.9 on macOS and offline on a trusted LAN.
"""
from concurrent.futures import ThreadPoolExecutor
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import time

LIMITS={"fitting":36<<20,"reel":5<<20,"preview":12<<20,"portrait":2<<20,"result":44<<20}
NAMES={"fitting":"fitting.pnf","reel":"reel.jpg","preview":"preview.png","portrait":"portrait.png","result":"result.pns"}
REMOTE="python3 -I demoBuild/prompts-night/forge/Tools/Forge/courier.py"
class BadJob(Exception):
    pass
def atomic(path,data):
    temp=path.with_suffix(".part")
    temp.write_bytes(data)
    temp.replace(path)

def put(folder,stage,line,**extra):
    info=dict(extra,id=folder.name,stage=stage,message=line,checked=int(time.time()))
    atomic(folder/"status.json",json.dumps(info,ensure_ascii=False).encode("utf-8"))

def rpc(job,op):
    host=os.environ.get("SABIN_HOST","sabin")
    if not re.fullmatch(r"(?:[A-Za-z0-9][A-Za-z0-9._-]*@)?[A-Za-z0-9][A-Za-z0-9._-]*",host):
        raise BadJob("Check the Sabin SSH address.")
    args=["/usr/bin/ssh","-T","-x","-a","-oBatchMode=yes","-oConnectTimeout=8",
          "-oServerAliveInterval=12","-oServerAliveCountMax=3","-oClearAllForwardings=yes",
          host,REMOTE]
    payload=dict(op=op,id=job["id"],monitor=2)
    if op=="reel":payload.update(slate=job['slate'])
    if op=="submit":
        payload.update(prompt=job["prompt"],rig="auto")
    result=subprocess.run(args,input=json.dumps(payload,ensure_ascii=False).encode(),stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE,timeout=160 if op in LIMITS else 45)
    if result.returncode:
        if result.returncode==255:
            raise ConnectionError("SSH is offline")
        raise BadJob("Sabin’s skin worker is unavailable. Check the installed worker.")
    if len(result.stdout)>LIMITS.get(op,128<<10)+4096:
        raise BadJob("Unexpected data from Sabin.")
    header,separator,content=result.stdout.partition(b"\n")
    if not separator or len(header)>12000: raise ConnectionError("Short response")
    info=json.loads(header)
    if not isinstance(info,dict) or info.get("id")!=job["id"]:
        raise BadJob("Sabin returned a different job.")
    if info.get("stage")=="rejected":raise BadJob(info["message"][:150])
    if op in LIMITS:
        if not (0<len(content)<=LIMITS[op] and info["bytes"]==len(content)
                and hashlib.sha256(content).hexdigest()==info["digest"]):
            raise ConnectionError("Incomplete artifact")
        if op=="reel":
            if not (info.get("slate")==job["slate"] and content.startswith(b"\xff\xd8") and content.endswith(b"\xff\xd9")):
                raise BadJob("Invalid take on Sabin.")
        elif op=="fitting":
            if content[:4] not in (b"PNF1",b"PNF2",b"PNF3"):raise BadJob("Invalid inspection model.")
        elif op!="result" and content[:8]!=b"\x89PNG\r\n\x1a\n":
            raise BadJob("Invalid preview on Sabin.")
        return content
    return info

def reel(folder,job,info,request):
    # This is optional while the model is being built. Losing the preview
    # must never postpone the actual delivery, including with older servers.
    token=info.get("slate")
    name=info.get("take")
    split=info.get("split")
    if not (isinstance(token,str) and re.fullmatch("[a-f0-9]{24}",token)
            and isinstance(name,str) and re.fullmatch("[a-z][a-z0-9_]{0,30}",name)
            and isinstance(split,(int,float)) and .27<=split<=.69):return {}
    clip=folder/NAMES["reel"]
    receipt=folder/"reel.version"
    try:
        if not clip.exists() or not receipt.is_file() or receipt.read_text()!=token:
            data=request(dict(job,slate=token),"reel")
            atomic(clip,data)
            atomic(receipt,token.encode("ascii"))
        return dict(slate=token,take=name,split=split)
    except (BadJob,OSError,ValueError,subprocess.TimeoutExpired):
        return {}

def fitting(folder,job,info,request):
    token=info.get("fitting","")
    if not token or not token.isascii() or not token.isdigit() or len(token)>21:return {}
    target=folder/NAMES["fitting"]
    stamp=folder/"fitting.version"
    try:
        if not target.exists() or not stamp.exists() or stamp.read_text()!=token:
            atomic(target,request(job,"fitting"))
            atomic(stamp,token.encode("ascii"))
        return dict(fitting=token)
    except (BadJob,OSError,ValueError,subprocess.TimeoutExpired):
        return {}

def current(folder,info,key):
    # A previous attempt may have downloaded only one of the two files.
    # Never reuse bytes just because they share the right filename.
    dest=folder/NAMES[key]
    digest=info.get(key)
    if (not digest or dest.is_symlink() or not dest.is_file()
            or not 0<dest.stat().st_size<=LIMITS[key]):return False
    check=hashlib.sha256()
    with dest.open('rb') as src:
        for piece in iter(lambda:src.read(1<<20),b''):
            check.update(piece)
    return check.hexdigest()==digest


def receive(folder,job,info,request):
    missing=[key for key in ('portrait','result') if not current(folder,info,key)]
    def fetch(key):
        data=request(job,key)
        if not 0<len(data)<=LIMITS[key] or hashlib.sha256(data).hexdigest()!=info[key]:
            raise BadJob("The skin changed during delivery.")
        atomic(folder/NAMES[key],data)
    if len(missing)==2:
        # One small portrait and one model. Commit ready only after both
        # have been verified and installed in this locked request folder.
        with ThreadPoolExecutor(max_workers=2) as pool:
            list(pool.map(fetch,missing))
    elif missing:fetch(missing[0])


def interval(stage):
    # Leave the long stages alone. Only the final cut and export benefit
    # from a faster pickup. The connection backoff still overrides this.
    return {'queue':18,'finish':4,'export':1}.get(stage,8)


def collect(folder,job,info,request=None):
    if request is None:request=rpc
    # The ready state is committed last. Unreal can never open a partial pack.
    stage=info["stage"]
    if stage not in ('ready','failed') and info.get("preview"):
        version=info.get("preview_version","")
        receipt=folder/"preview.version"
        fresh=bool(version and (not receipt.is_file() or receipt.read_text()!=version))
        if fresh or not (folder/"preview.png").exists():
            atomic(folder/NAMES["preview"],request(job,"preview"))
            if version:atomic(receipt,version.encode("ascii"))
    if stage=="ready":
        put(folder,"fetch","Bringing the skin into your locker",fraction=.998,films=info.get('films',0))
        receive(folder,job,info,request)
    values={k:info[k] for k in ("films","seconds","fraction","rig","title","result","portrait","preview_version","art","attempt") if k in info}
    if stage not in ('ready','failed'):
        values.update(reel(folder,job,info,request))
        values.update(fitting(folder,job,info,request))
    put(folder,stage,info["message"][:150],**values)
    return stage in ("ready","failed")

def deliver(folder):
    job=json.loads((folder/"request.json").read_text("utf-8-sig"))
    if job["id"]!=folder.name:raise BadJob("Request ID doesn’t match its folder.")
    status=folder/"status.json"
    op="submit"
    if status.exists():
        info=json.loads(status.read_text())
        if info["stage"]=="ready" and info.get("id")==job["id"]:
            if all(current(folder,info,key) for key in ('portrait','result')):return
            op="status"
            put(folder,"fetch","Recovering an interrupted delivery")
    errors=0
    while True:
        try:
            info=rpc(job,op)
            op="status"
            if collect(folder,job,info):return
            errors=0
            time.sleep(interval(info["stage"]))
        except (OSError,ConnectionError,subprocess.TimeoutExpired,json.JSONDecodeError):
            errors+=1
            put(folder,"reconnect","Reconnecting to Sabin…")
            if errors>=8:
                # The game has a bounded reconnect budget. A job already
                # accepted on Sabin remains collectible after a restart.
                sys.exit(2)
            time.sleep(min(30,3*errors))

def main():
    folder=Path(sys.argv[1]).resolve(strict=True)
    if not re.fullmatch(r"p[0-9a-f]{32}",folder.name) or folder.parent.name!="ForgeRequests":
        sys.exit(3)
    os.umask(0o077)
    with (folder/"client.lock").open("a") as lock:
        try:fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        except BlockingIOError:return
        try:deliver(folder)
        except BadJob as exc:put(folder,"failed",str(exc))
        except (OSError,ValueError,TypeError,KeyError,IndexError):
            put(folder,"failed","Could not read this skin request. Please try it again.")
if __name__=="__main__":main()
