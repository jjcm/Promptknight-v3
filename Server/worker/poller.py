"""Outbound-only PromptKnight GPU worker. No inbound Sabin ports or arbitrary commands."""
from pathlib import Path
import base64,fcntl,hashlib,json,os,re,subprocess,sys,time
import requests

ROOT=Path.home()/"demoBuild/prompts-night"
SETTINGS=Path.home()/".config/promptknight"
KEY=re.compile("p[0-9a-f]{32}")
LANES=("free","rapid")

class LeaseExpired(Exception):
    pass

class Canceled(Exception):
    """Explicit cancellation for this exact free reservation."""

def scope(key):
    if not KEY.fullmatch(key):
        raise ValueError("Bad job scope")
    return "promptknight-free-"+key+".scope"


def safe_json(p,obj):
    dest=p.with_suffix(".pending")
    dest.write_text(json.dumps(obj,ensure_ascii=False))
    dest.replace(p)

def read(p):
    return json.loads(p.read_bytes())
def config(lane):
    file=SETTINGS/(lane+".json")
    if file.is_symlink() or file.stat().st_mode&0o077:raise RuntimeError("Check private worker settings")
    info=read(file)
    if not re.fullmatch("forge-[a-f0-9]{20}-(trellis[0-9]+|cold)",info["release"]):raise ValueError("Invalid distribution")
    return info

class Worker:
    def __init__(self,lane,info):
        if lane not in LANES:raise ValueError("Unknown queue")
        self.lane=lane
        self.http=requests.Session()
        self.http.trust_env=False
        self.http.headers.update(Authorization='Bearer '+info['key'])
        self.journal=SETTINGS/(lane+"-claim.json")
        self.release=info["release"]
        self.origin="https://promptknight.fun/v1/worker/"
        self.child=None

    def call(self,action,**kw):
        method="PUT" if "data" in kw else "POST"
        r=self.http.request(method,self.origin+action,allow_redirects=False,timeout=(8,65),**kw)
        if r.status_code==409:
            # Never stop a process for a generic conflict or transport error.
            # A store uses the same worker identity and lease in its headers.
            key=action.split('/')[1] if action.startswith('store/') else kw.get('json',{}).get('id','')
            info=r.json()
            if self.lane=='free' and info.get('code')=='canceled':
                if KEY.fullmatch(key) and info.get('id')==key:
                    raise Canceled(key)
                raise RuntimeError("Mismatched cancellation")
            raise LeaseExpired()
        if not r.ok or r.status_code!=200:raise RuntimeError(f"Service status {r.status_code}")
        return r.json()

    def submit(self,job):
        key=job["id"]
        if KEY.fullmatch(key) is None or job["lane"]!=self.lane or not re.fullmatch('[a-f0-9]{64}',job['lease']):
            raise ValueError("Bad reservation")
        work=ROOT/"jobs"/key
        work.mkdir(exist_ok=True,mode=0o700)
        if work.is_symlink():raise ValueError("Unexpected directory")
        name=work/"distribution"
        if not name.exists():name.write_text(self.release)
        ver=name.read_text()
        if not re.fullmatch("forge-[a-f0-9]{20}-(trellis[0-9]+|cold)",ver):raise ValueError("Invalid release")
        entry=ROOT/ver/"Tools/Forge/produce.py"
        if not entry.is_file():raise RuntimeError("Need the original worker version.")
        params=dict(id=key,rig="auto",prompt=job["prompt"])
        with (work/"entry.lock").open("a") as f:
            fcntl.flock(f,fcntl.LOCK_EX)
            note=work/"request.json"
            if note.exists():
                if read(note)!=params:raise ValueError("Changed request")
            else:
                if job['reference']:
                    data=base64.b64decode(job['reference'],validate=True)
                    if not data.startswith(b'\xff\xd8') or len(data)>3<<20:raise ValueError("Invalid reference")
                    (work/"reference.jpg").write_bytes(data)
                safe_json(note,params)
        state=work/"state.json"
        if not state.exists() or read(state)["stage"] not in ("ready","failed"):
            self.start(work,entry)
        return work

    def start(self,work,entry):
        # The child outlives a brief network outage. A resumed poller reattaches
        # to the old output using the job ID and the process-owned run lock.
        self.child=None
        with (work/"run.lock").open("a") as lock:
            try:fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
            except BlockingIOError:return
            env=dict(os.environ)
            for key in ('NIGHT_CAMERA_LOCAL_STUDY','NIGHT_CAMERA_STATIONS','NIGHT_IMPORTED_PLATES','FAL_KEY',
                        'NIGHT_FREE_WORKER','NIGHT_RAPID','NIGHT_FAL_OPERATOR','PYTHONPATH'):
                env.pop(key,None)
            if self.lane=='rapid':env.update(NIGHT_RAPID='1',NIGHT_FAL_OPERATOR='worker')
            else:env.update(NIGHT_FREE_WORKER='1')
            command=[sys.executable,"-I","-B","-u",entry,str(lock.fileno())]
            # Isolate each free render, including cameras with their own process
            # groups. A reconnect can stop that scope without trusting a saved PID.
            if self.lane=='free':
                command=["systemd-run","--user","--quiet","--scope","--unit="+scope(work.name),"--"]+command
            with (work/"work.log").open("ab") as log:
                self.child=subprocess.Popen(command,cwd=work,
                    env=env,stdin=subprocess.DEVNULL,stdout=log,stderr=subprocess.STDOUT,pass_fds=(lock.fileno(),))

    def upload(self,job,work,kind,expected):
        key=job["id"]
        p=work/("Export/"+key+".pns" if kind=="skin" else "Portraits/"+key+".png")
        if not p.is_file() or p.is_symlink() or p.stat().st_size>(44 if kind=='skin' else 2)<<20:
            raise ValueError("Missing or oversized asset")
        data=p.read_bytes()
        if hashlib.sha256(data).hexdigest()!=expected:raise ValueError("Unexpected digest")
        record=self.call("store/"+key+"/"+kind,data=data,headers={"X-PK-Lease":job["lease"]})
        if record["digest"]!=expected:raise ValueError("Storage integrity check failed")

    def process(self,job):
        lease=dict(id=job["id"],lease=job["lease"])
        safe_json(self.journal,lease)
        print(self.lane,"claimed",job["id"],flush=True)
        try:
            work=self.submit(job)
            state=work/"state.json"
            while True:
                info=read(state) if state.is_file() else dict(stage="queue")
                stage=info["stage"]
                if stage=="ready":
                    for kind,prop in (("portrait","portrait"),("skin","result")):
                        self.upload(job,work,kind,info[prop])
                    self.call("tick",json=dict(**lease,state="ready",title=info["title"],progress=1))
                    break
                if stage=="failed":raise ValueError("Generation failed")
                if self.child is not None and self.child.poll() is not None:
                    if state.exists() and read(state)["stage"]=="ready":continue
                    raise ValueError("Worker stopped")
                if self.child is None:
                    with (work/"run.lock").open("a") as lock:
                        try:fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
                        except BlockingIOError:pass
                        else:
                            if state.exists() and read(state)["stage"]=="ready":continue
                            raise ValueError("Production process disappeared")
                seconds=info.get("seconds",0)
                if state.exists() and seconds:seconds=max(30,int(seconds-(time.time()-state.stat().st_mtime)))
                self.call("tick",json=dict(**lease,state="working",progress=min(.999,max(0,info.get("fraction",0))),
                          seconds=int(seconds),message=info.get("message","Waiting for Sabin")[:150]))
                time.sleep(10)
        except (ValueError,KeyError) as e:
            print(self.lane,"job stopped",type(e).__name__,flush=True)
            self.call("tick",json=dict(**lease,state="failed"))
        self.journal.unlink(missing_ok=True)
        print(self.lane,"settled",job["id"],flush=True)
        ref=ROOT/"jobs"/job["id"]/"reference.jpg"
        if ref.is_file() and not ref.is_symlink():ref.unlink()

    def cancel(self,key):
        if self.lane!="free" or not KEY.fullmatch(key) or read(self.journal)["id"]!=key:
            raise RuntimeError("Unconfirmed cancellation")
        work=ROOT/"jobs"/key
        if work.is_symlink():
            raise ValueError("Unexpected directory")
        if work.is_dir():
            unit=scope(key)
            def status():
                result=subprocess.run(["systemctl","--user","show",unit,"--property=ActiveState","--value"],
                                      capture_output=True,text=True,timeout=8)
                if result.returncode:raise RuntimeError("Could not check render scope")
                return result.stdout.strip()
            if status() not in ("inactive","failed"):
                stopped=subprocess.run(["systemctl","--user","stop",unit],capture_output=True,timeout=40)
                if stopped.returncode and status() not in ("inactive","failed"):
                    raise RuntimeError("Could not stop render scope")
            # A claim can be canceled as systemd-run registers its scope. Keep
            # the journal and retry if the lock still belongs to a live process.
            with (work/"run.lock").open("a") as handle:
                fcntl.flock(handle,fcntl.LOCK_EX|fcntl.LOCK_NB)
                if status() not in ("inactive","failed"):
                    raise RuntimeError("Render still stopping")
                safe_json(work/"state.json",dict(stage="canceled",message="Request canceled.",fraction=0))
                (work/"reference.jpg").unlink(missing_ok=True)
            if self.child is not None:self.child.poll()
        self.journal.unlink(missing_ok=True)
        print("free cancellation confirmed",flush=True)

    def cycle(self):
        try:
            return self.claim()
        except Canceled as event:
            self.cancel(event.args[0])
            return 0

    def claim(self):
        body=read(self.journal) if self.journal.is_file() else {}
        record=self.call("claim",json=body)
        if record["job"]:
            self.process(record["job"])
            return 0
        if body:self.journal.unlink(missing_ok=True);return 0
        return max(5,min(30,int(record['poll'])))

    def run(self):
        backoff=3
        while True:
            try:
                delay=self.cycle()
                backoff=3
            except LeaseExpired:
                self.journal.unlink(missing_ok=True)
                delay=1
            except (requests.RequestException,RuntimeError,ValueError,KeyError,OSError,subprocess.TimeoutExpired) as e:
                # Never print HTTP headers, query strings, customer input or secrets.
                print(self.lane,"retrying",type(e).__name__,flush=True)
                delay=backoff;backoff=min(45,backoff*2)
            if delay:time.sleep(delay)

if __name__=='__main__':
    os.umask(0o077)
    lane=sys.argv[1]
    if lane not in LANES:raise SystemExit("Expected a configured queue")
    with (SETTINGS/(lane+".lock")).open("a") as lock:
        fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        Worker(lane,config(lane)).run()
