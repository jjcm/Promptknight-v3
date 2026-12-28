"""Authenticated single-request command on Sabin. No daemon, HTTP or shell parsing."""
import fcntl
import json
import os
from pathlib import Path
import hashlib
import re
import subprocess
import sys
import time
import unicodedata

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[1]
WORK=ROOT.parent/"jobs"
ART={"fitting":"fitting.pnf","result":"Export/{id}.pns","preview":"preview.png","portrait":"Portraits/{id}.png"}
LIMITS={"fitting":36<<20,"result":44<<20,"preview":12<<20,"portrait":2<<20}

def read(path):
    return json.loads(path.read_text("utf8"))

def save(path,info):
    tmp=path.with_suffix(".part."+str(os.getpid()))
    tmp.write_text(json.dumps(info,indent=2,ensure_ascii=False),"utf8")
    tmp.replace(path)

def validate(message):
    key=message["id"]
    if not isinstance(key,str) or not re.fullmatch("p[a-f0-9]{32}",key):raise ValueError("Invalid ID.")
    return key

def spec(message):
    key=validate(message)
    prompt=message.get("prompt","")
    if not isinstance(prompt,str) or not 3<=len(prompt.strip())<=240:
        raise ValueError("Use a short character description (3–240 characters).")
    text=unicodedata.normalize("NFC"," ".join(prompt.split()))
    if any(unicodedata.category(c) in ("Cc","Cs") for c in text):raise ValueError("Remove control characters.")
    return {"id":key,"rig":"auto","prompt":text}

def status(folder):
    st=folder/"state.json"
    if not st.is_file():return dict(stage="queue",message="Waiting for Sabin",fraction=.0001)
    info=read(st)
    result={k:v for k,v in info.items() if k in
            ("stage","message","films","fraction","rig","title","result","portrait","revision","generator","art","attempt")}
    if info.get("revision",0)>=15 and info.get("seconds") and info["stage"] not in ("queue","failed","ready"):
        remaining=info["seconds"]-max(0,time.time()-st.stat().st_mtime)
        if remaining>0:result["seconds"]=int(remaining+.999)
    fitting=folder/"fitting.pnf"
    if fitting.is_file() and not fitting.is_symlink() and info["stage"] not in ("failed","ready","queue"):
        result["fitting"]=str(fitting.stat().st_mtime_ns)
    preview=folder/"preview.png"
    if preview.is_file():result["preview_version"]=str(preview.stat().st_mtime_ns)
    return result

def filming(folder,state,high=False):
    """Only list an H3 body take after the renderer has closed it."""
    if state.get("stage") in ("ready","failed","queue","reconnect") or not state.get("films"):return {}
    try:
        key=folder.name
        shots=folder/"runs"/key/"films"
        split=int(read(folder/"assets"/key/"creature.json")["layout"]["W_FRONT"])
        if not 352<=split<=882:return {}
        films=[p for p in shots.glob("*.mp4")
               if re.fullmatch(r"[a-z][a-z_0-9]{0,30}",p.stem) and not p.is_symlink()
               and p.is_file() and 5000<p.stat().st_size<256<<20
               and p.with_suffix(".json").is_file()]
        if not films:return {}
        clip=max(films,key=lambda p:(p.stat().st_mtime_ns,p.name))
        tag=hashlib.sha256((("monitor2." if high else "monitor1.")+clip.name+"."+str(clip.stat().st_mtime_ns)).encode()).hexdigest()[:24]
        return dict(slate=tag,take=clip.stem,split=split/1280.)
    except (KeyError,TypeError,ValueError,OSError):
        return {}

def replay(folder,key,slate,high=False):
    """Make a small JPEG atlas on Sabin, on demand. No model or GPU is loaded."""
    source=folder/"runs"/key/"films"/(slate["take"]+".mp4")
    try:
        cmd=[str(Path.home()/"code/TRELLIS.2/.venv/bin/python"),"-I","-B",
             str(HERE/"monitor.py"),str(source),str(slate["split"]),"full" if high else "legacy"]
        data=subprocess.run(cmd,stdin=subprocess.DEVNULL,stderr=subprocess.PIPE,stdout=subprocess.PIPE,
                            timeout=9,check=True,env=dict(os.environ,OPENBLAS_NUM_THREADS="1",
                            OMP_NUM_THREADS="1",CUDA_VISIBLE_DEVICES="")).stdout
        if 1000<len(data)<5<<20 and data.startswith(b"\xff\xd8") and data.endswith(b"\xff\xd9"):
            return dict(id=key,bytes=len(data),digest=hashlib.sha256(data).hexdigest(),slate=slate["slate"]),data
    except (OSError,subprocess.SubprocessError):
        pass
    # Preserve the complete camera feed when source dimensions or the
    # CPU image environment differ from the local H3 setup.
    try:
        ff=next(Path(d)/"ffmpeg" for d in ["/usr/local/bin","/usr/bin"] if (Path(d)/"ffmpeg").is_file())
        data=subprocess.run([str(ff),"-nostdin","-loglevel","error","-threads","2","-protocol_whitelist","file",
                    "-i",str(source),"-filter_threads","2","-vf","fps=12,scale=512:288:flags=lanczos,tile=6x10",
                    "-frames:v","1","-threads","1","-f","image2pipe","-c:v","mjpeg","-q:v","3","-"],
                    stdin=subprocess.DEVNULL,stderr=subprocess.PIPE,stdout=subprocess.PIPE,
                    timeout=14,check=True).stdout
    except (StopIteration,OSError,subprocess.SubprocessError) as exc:
        raise ValueError("That motion preview is unavailable.") from exc
    if not (1000<len(data)<5<<20 and data.startswith(b"\xff\xd8") and data.endswith(b"\xff\xd9")):
        raise ValueError("Could not read this motion preview.")
    return dict(id=key,bytes=len(data),digest=hashlib.sha256(data).hexdigest(),slate=slate["slate"]),data

def start(folder):
    # Hold the same open-file lock across exec so a reconnect never duplicates
    # a large GPU stage. If Sabin restarts, a subsequent query resumes its files.
    lock=(folder/"run.lock").open("a")
    try:
        try:fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        except BlockingIOError:return
        cmd=[sys.executable,"-I",str(HERE/"produce.py"),str(lock.fileno())]
        with (folder/"work.log").open("ab") as log:
            subprocess.Popen(cmd,stdin=subprocess.DEVNULL,stderr=subprocess.STDOUT,stdout=log,cwd=folder,
                             start_new_session=True,pass_fds=(lock.fileno(),))
    finally:lock.close()

def answer(message,launch=start):
    key=validate(message)
    folder=WORK/key
    op=message.get("op")
    high=message.get("monitor")==2
    if op=="submit":
        obj=spec(message)
        folder.mkdir(parents=True,exist_ok=True,mode=0o700)
        with (folder/"entry.lock").open("a") as L:
            fcntl.flock(L,fcntl.LOCK_EX)
            file=folder/"request.json"
            if file.exists():
                if read(file)!=obj:raise ValueError("That job ID was already used.")
            else:save(file,obj)
    if not (folder/"request.json").is_file():raise ValueError("No saved job for this ID.")
    state=status(folder)
    if op=="reel":
        live=filming(folder,state,high)
        if not live or message.get("slate")!=live["slate"]:raise ValueError("Receiving a newer take.")
        return replay(folder,key,live,high)
    if op in ART:
        if op not in ("preview","fitting") and state["stage"]!="ready":raise ValueError("Still working.")
        path=folder/ART[op].format(id=key)
        if not path.is_file() or path.is_symlink() or not 0<path.stat().st_size<=LIMITS[op]:
            raise ValueError("A required file is missing.")
        data=path.read_bytes()
        digest=hashlib.sha256(data).hexdigest()
        if op not in ("preview","fitting") and digest!=state[op]:raise ValueError("The exported skin has changed.")
        return dict(id=key,bytes=len(data),digest=digest),data
    if op not in {"submit","status"}:raise ValueError("Unknown operation.")
    if state["stage"] not in {"ready","failed"}:launch(folder)
    state.update(filming(folder,state,high))
    return dict(state,id=key,preview=(folder/"preview.png").exists()),b""

def main():
    os.umask(0o077)
    key=""
    try:
        message=json.loads(sys.stdin.buffer.read(8192).decode("utf-8"))
        key=validate(message)
        info,data=answer(message)
    except (KeyError,TypeError,UnicodeError,json.JSONDecodeError):
        info,data=dict(id=key,stage="rejected",message="Malformed request."),b""
    except ValueError as exc:
        info,data=dict(id=key,stage="rejected",message=str(exc)[:150]),b""
    header=json.dumps(info,ensure_ascii=False,separators=(",",":")).encode("utf8")+b"\n"
    sys.stdout.buffer.write(header+data)
if __name__=="__main__":main()
