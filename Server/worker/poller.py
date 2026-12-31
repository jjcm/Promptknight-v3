"""Outbound-only PromptKnight GPU worker. No inbound Sabin ports or arbitrary commands."""
from pathlib import Path
import base64,fcntl,hashlib,json,os,re,signal,subprocess,sys,threading,time
import shutil
import requests

# The service starts with python -I. Import the checked sibling only.
sys.path.insert(0, str(Path(__file__).resolve().parent))
import retention
from studio_receipt import CLIPS,studio_report,selected_sketch

ROOT=Path.home()/"demoBuild/prompts-night"
SETTINGS=Path.home()/".config/promptknight"
KEY=re.compile("p[0-9a-f]{32}")
LANES=("free","rapid")
# Leave room above Forge's 22 GiB safety floor for both lanes' intermediate files.
ADMISSION_SPACE=25<<30

def delay(info):
    until=info.get('retry_at')
    if info.get('stage')!='repair' or type(until) is not int:return 0
    return min(600,max(0,until-int(time.time())))


def reviewed(work,info,*,recovered=False):
    # Older active jobs stay pinned to their version during upgrades.
    # A current worker may publish failure only with the corresponding
    # terminal agent decision, bound to this job and generation revision.
    rev=info.get('revision')
    if type(rev) is int and rev<89:return not recovered
    phase='recovered' if recovered else 'exhausted'
    proof=info.get('intervention')
    if not isinstance(proof,dict) or proof.get('phase')!=phase or proof.get('model')!='gpt-6.3-astra':
        return False
    log=read(work/'interventions.json')
    calls=log.get('calls',[])
    # Ready is written atomically just before the final journal transition.
    # Accept either side of that one crash-recovery window.
    return (log.get('phase') in ('exhausted',phase) and log.get('revision')==rev and log.get('id')==work.name
            and bool(calls) and calls[-1].get('operation')=='cannot_repair' and calls[-1].get('actor')=='astra'
            and proof.get('operations')==[x['operation'] for x in calls if x['actor']=='astra'])


def publication(info,work=None):
    # Upgrades can drain an older, strict-only render after a service restart.
    # An ungraded modern job must never silently enter the public Blender.
    if 'grade' not in info and 'affected_animations' not in info and info.get('revision',0)<123:return {}
    grade=info.get('grade')
    clips=info.get('affected_animations')
    if (not isinstance(clips,list) or len(clips)>2 or
        not all(isinstance(name,str) and re.fullmatch('[a-z_]{1,28}',name) for name in clips)
        or len(set(clips))!=len(clips) or grade!=('imperfect' if clips else 'normal')):
        raise Paused('Invalid animation grade')
    if work is not None:
        try:
            evidence=read(work/'Export'/(work.name+'.quality.json'))
            if (evidence.get('grade')!=grade or evidence.get('affected_animations')!=clips or
                (not clips and evidence.get('passed') is not True) or
                (clips and not reviewed(work,info,recovered=True))):
                raise Paused('Animation grade does not match the review')
        except (OSError,ValueError,TypeError,AttributeError,KeyError) as exc:
            raise Paused('Missing animation review') from exc
    return dict(grade=grade,affectedAnimations=clips)


def fitted_take(work,script):
    """The worker never loads mesh code in its own process or exports raw tracks."""
    if not script.is_file() or script.is_symlink() or not (work/'runs').is_dir():return
    python=Path.home()/'code/TRELLIS.2/.venv/bin/python'
    env=dict(HOME=str(Path.home()),PATH='/usr/bin:/bin',CUDA_VISIBLE_DEVICES='-1',
             OPENBLAS_NUM_THREADS='1',OMP_NUM_THREADS='1',MKL_NUM_THREADS='1')
    result=subprocess.run([python,'-IB',script],env=env,cwd=work,stdin=subprocess.DEVNULL,
            timeout=28,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,check=False)
    if result.returncode:return
    label,_,data=result.stdout.partition(b'\n')
    if label in [v.encode() for v in CLIPS] and data.startswith(b'\xff\xd8') and len(data)<=2<<20:
        return label.decode(),data


class LeaseExpired(Exception):
    pass

class Canceled(Exception):
    """Explicit cancellation for this exact free reservation."""

class Paused(RuntimeError):
    """No owner for an unfinished render. Renew the claim and resume it."""


def scope(key,lane="free"):
    if not KEY.fullmatch(key) or lane not in LANES:
        raise ValueError("Bad job scope")
    return "promptknight-"+lane+"-"+key+".scope"


def atomic(p,data):
    # Claims, request inputs and release pins must survive a power loss.
    dest=p.with_name(p.name+".pending")
    with dest.open("wb") as stream:
        stream.write(data)
        stream.flush()
        os.fsync(stream.fileno())
    dest.replace(p)
    parent=os.open(p.parent,os.O_RDONLY)
    try:os.fsync(parent)
    finally:os.close(parent)

def safe_json(p,obj):
    atomic(p,json.dumps(obj,ensure_ascii=False).encode())

def read(p):
    return json.loads(p.read_bytes())
def carry_drawing(work,job):
    """Stage a drawing for a fresh free retry without changing the submitted inputs."""
    receipt=work/'.retry-prepared.json'
    if (job.get('lane')!='free' or job.get('reference') or (work/'reference.jpg').exists()
            or work.name!=job['id'] or not receipt.is_file() or receipt.is_symlink()
            or (work/'state.json').exists() or (work/'spec.json').exists()):return
    tag=retention.read(receipt)
    if not isinstance(tag,dict) or tag.get('motion') or tag.get('plate') or tag.get('sculpt') is not None:return
    key=job['id']
    fingerprint=hashlib.sha256(job['prompt'].encode()).hexdigest()
    ticket=tag.get('ticket',{})
    if type(ticket)!=dict or ticket.get('id')!=key or ticket.get('prompt')!=fingerprint:return
    old=work/'Repair'/'Previous'/key
    retention.folder(old)
    if (old/'declined.json').exists() or retention.read(old/'request.json')!=dict(id=key,rig='auto',prompt=job['prompt']):return
    info=retention.read(old/'state.json')
    if not isinstance(info,dict):return
    if (info.get('stage')!='failed' or info.get('policy_declined') or
        info.get('failure') in ('safety','moderation','policy') or
        retention.read(old/retention.RECEIPT)!=dict(version=1,key=key,stage='failed',
            generated_ns=(old/'state.json').stat().st_mtime_ns)):return
    # The server snapshot is the first drawing, even on a second retry.
    # A legacy failure may only have a full-size drawing left on this worker.
    raw=job.get('retrySketch')
    if raw and len(raw)>3<<20:return
    data=base64.b64decode(raw,validate=True) if raw else selected_sketch(old,info)
    if not data or not (32<=len(data)<=12<<20 and data.startswith(b'\x89PNG\r\n\x1a\n')):return
    folder=work/'Repair'
    for name in ('guide.png','guide.json'):
        target=folder/name
        if target.is_symlink() or target.with_name(name+'.pending').is_symlink():return
    atomic(folder/'guide.png',data)
    safe_json(folder/'guide.json',dict(id=key,prompt=fingerprint,sha=hashlib.sha256(data).hexdigest(),
             source='thumbnail' if raw else 'retained'))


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
        self.studio=False
        self.dedicated=lane=="rapid" and info.get("role")=="dedicated-rapid"
        self.hybrid=lane=="rapid" and info.get("role")=="hybrid-rapid"
        if self.dedicated and not self.free_host():
            self.http.headers["X-PK-Worker"]="dedicated-rapid"
        if self.hybrid and self.free_host() and (ROOT/self.release/'Tools/Forge/fal_sketch.py').is_file():
            self.http.headers["X-PK-Worker"]="hybrid-rapid"
        self.origin="https://promptknight.fun/v1/worker/"
        self.child=None
        self.stopping=threading.Event()
        self.short_of_space=False
        self.next_trim=0.

    def trim(self,now=False):
        # Local housekeeping is independent of upload, refunds and leases.
        # Missed locks and interrupted sweeps are retried on an idle poll.
        if self.journal.exists() or self.stopping.is_set():return
        if not now and time.monotonic()<self.next_trim:return
        self.next_trim=time.monotonic()+600.
        try:
            stats=retention.sweep(ROOT,SETTINGS)
            if stats["trimmed"] or stats["deferred"]:
                print(self.lane,"generation history",stats,flush=True)
            if stats["deferred"]:self.next_trim=time.monotonic()+30.
        except retention.RECOVERABLE as exc:
            print(self.lane,"generation cleanup deferred",type(exc).__name__,flush=True)
            self.next_trim=time.monotonic()+30.

    def room(self):
        low=shutil.disk_usage(ROOT/"jobs").free < ADMISSION_SPACE
        if low!=self.short_of_space:
            print(self.lane,"waiting for disk space" if low else "storage available",flush=True)
            self.short_of_space=low
        return not low

    def stop(self,*_):
        # A service restart ends the poller only. The scoped renderer owns
        # run.lock and continues to update the job's atomic status file.
        self.stopping.set()

    def call(self,action,**kw):
        method="PUT" if "data" in kw else "POST"
        # A transient preview must leave plenty of room for lease renewal.
        timeout=(3,12) if action.endswith(("/concept","/bind","/reel","/sketch")) else (8,65)
        r=self.http.request(method,self.origin+action,allow_redirects=False,timeout=timeout,**kw)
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
        if not name.exists():atomic(name,self.release.encode())
        ver=name.read_text()
        if not re.fullmatch("forge-[a-f0-9]{20}-(trellis[0-9]+|cold)",ver):raise ValueError("Invalid release")
        entry=ROOT/ver/"Tools/Forge/produce.py"
        if not entry.is_file():raise RuntimeError("Need the original worker version.")
        params=dict(id=key,rig="auto",prompt=job["prompt"])
        with (work/"entry.lock").open("a") as f:
            fcntl.flock(f,fcntl.LOCK_EX)
            note=work/"request.json"
            if note.exists() and read(note)!=params:raise ValueError("Changed request")
            photo=work/"reference.jpg"
            if photo.is_symlink():raise ValueError("Unexpected reference path")
            if job['reference']:
                data=base64.b64decode(job['reference'],validate=True)
                if not data.startswith(b'\xff\xd8') or len(data)>3<<20:raise ValueError("Invalid reference")
                if photo.exists() and photo.read_bytes()!=data:raise ValueError("Changed reference")
                if not photo.exists():atomic(photo,data)
            if not note.exists():safe_json(note,params)
            try:carry_drawing(work,job)
            except (OSError,ValueError,KeyError,TypeError,RuntimeError):
                print("Previous drawing unavailable",flush=True)
        state=work/"state.json"
        if not self.stopping.is_set() and (not state.exists() or read(state)["stage"] not in ("ready","failed","canceled")):
            self.start(work,entry)
        return work

    def start(self,work,entry):
        # The child outlives a brief network outage. A resumed poller reattaches
        # to the old output using the job ID and the process-owned run lock.
        if self.child is not None:self.child.poll()
        self.child=None
        with (work/"run.lock").open("a") as lock:
            try:fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
            except BlockingIOError:return
            # A render can finish between the outer status read and the
            # lock acquisition. Never restart an already exported package.
            state=work/"state.json"
            if state.is_file():
                info=read(state)
                if info["stage"] in ("ready","failed","canceled") or delay(info):return
            if self.stopping.is_set() or not self.room():return
            env=dict(os.environ)
            for key in ('NIGHT_CAMERA_LOCAL_STUDY','NIGHT_CAMERA_STATIONS','NIGHT_IMPORTED_PLATES','FAL_KEY',
                        'NIGHT_FREE_WORKER','NIGHT_RAPID','NIGHT_FAL_OPERATOR','NIGHT_SHARED_GPU','PYTHONPATH',
                        'NIGHT_RECUT_TRACKS','NIGHT_RECUT_PROFILE','NIGHT_RECUT_PLAN',
                        'NIGHT_FIT_VIEW','NIGHT_REPACK'):
                env.pop(key,None)
            # Only after all recordings and detections are sealed can another
            # lane use the GPU while this job checks and packs its CPU output.
            env['NIGHT_CPU_FINISH']='1'
            if self.lane=='rapid':
                env.update(NIGHT_RAPID='1',NIGHT_FAL_OPERATOR='worker')
                if self.hybrid:env['NIGHT_SHARED_GPU']='1'
            else:env.update(NIGHT_FREE_WORKER='1')
            command=[sys.executable,"-I","-B","-u",entry,str(lock.fileno())]
            # Neither lane belongs to the service cgroup. The unit name is
            # stable across reconnects, unique per job and usable for cancel.
            command=["systemd-run","--user","--quiet","--scope","--collect",
                     "--unit="+scope(work.name,self.lane),"--"]+command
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

    def send_preview(self,job,work,info,previous):
        # Only publish the generated, replaceable work image. Never send
        # the reference, its filename, intermediate mesh or private paths.
        art=info.get("art")
        p=work/"preview.png"
        if art not in ("concept","bind") or not p.is_file() or p.is_symlink():return previous
        st=p.stat()
        version=(art,st.st_mtime_ns,st.st_size)
        if previous==version or not 32<=st.st_size<=12<<20:return previous
        raw=p.read_bytes()
        if not raw.startswith(b"\x89PNG\r\n\x1a\n") or len(raw)!=st.st_size:return previous
        self.call("store/"+job["id"]+"/"+art,data=raw,headers={"X-PK-Lease":job["lease"]})
        return version

    def process(self,job):
        lease=dict(id=job["id"],lease=job["lease"])
        if not self.journal.exists() or read(self.journal)!=lease:
            safe_json(self.journal,lease)
        if self.stopping.is_set():return
        print(self.lane,"claimed",flush=True)
        work=self.submit(job)
        state=work/"state.json"
        preview=None
        retry_after=0
        while True:
            if self.stopping.is_set():return
            info=read(state) if state.is_file() else dict(stage="queue")
            stage=info["stage"]
            if self.studio:
                lease['studio']=studio_report(work,info)
                if stage in ("ready","failed"):
                    # The ordinary delivery path always wins over diagnostics.
                    try:
                        if stage=="failed":self.send_preview(job,work,info,preview)
                        take=fitted_take(work,ROOT/self.release/"Tools/Forge/admin_motion.py")
                        if take:
                            clip,data=take
                            self.call("store/"+job["id"]+"/reel",data=data,
                                      headers={"X-PK-Lease":job["lease"],"X-PK-Clip":clip})
                    except (Canceled,LeaseExpired):raise
                    except (OSError,ValueError,RuntimeError,subprocess.SubprocessError,requests.RequestException):
                        print("Optional studio preview unavailable",flush=True)
                    # This also covers jobs which bypassed the concept tick
                    # because they resumed straight from a rig checkpoint.
                    try:
                        sketch=selected_sketch(work,info)
                        if sketch:
                            self.call("store/"+job["id"]+"/sketch",data=sketch,
                                      headers={"X-PK-Lease":job["lease"]})
                    except (Canceled,LeaseExpired):raise
                    except (OSError,ValueError,RuntimeError,requests.RequestException):
                        print("Optional studio sketch unavailable",flush=True)
            if stage=="ready":
                grade=publication(info,work)
                for kind,prop in (("portrait","portrait"),("skin","result")):
                    if self.stopping.is_set():return
                    self.upload(job,work,kind,info[prop])
                self.call("tick",json=dict(**lease,state="ready",title=info["title"],progress=1,**grade))
                break
            if stage=="failed":
                if not reviewed(work,info):raise Paused("Waiting for repair receipt")
                report=dict(**lease,state="failed")
                code=info.get("failure")
                if code in ("rig","swing","swing_arc","eyes","concept","motion","size"):
                    report["step"]=code
                self.call("tick",json=report)
                break
            if stage=="canceled":raise RuntimeError("Canceled request returned by server")
            if self.child is not None:self.child.poll()
            waiting=False
            with (work/"run.lock").open("a") as lock:
                try:fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
                except BlockingIOError:pass
                else:
                    # A terminal state is written before the renderer
                    # releases its lock. An absent process alone is never
                    # evidence of a bad prompt or a reason for a refund.
                    if state.exists() and read(state)["stage"] in ("ready","failed"):continue
                    if (seconds:=delay(read(state) if state.is_file() else {})):
                        # Release only after the worker exits and the server
                        # confirms a pause. Do not mark this render settled.
                        self.call("tick",json=dict(**lease,state="deferred",step="repair",seconds=seconds))
                        self.journal.unlink(missing_ok=True)
                        return
                    if self.room():raise Paused("Resume interrupted production")
                    waiting=True
            if waiting:
                # Preserve an existing lease and allow an explicit cancellation.
                # The terminal paths above must still upload and clean up.
                self.call("tick",json=dict(**lease,state="working",progress=min(.999,max(0,info.get("fraction",0))),
                          seconds=0,step="queue",message="Waiting for studio space"))
                self.stopping.wait(15)
                continue
            seconds=info.get("seconds",0)
            if state.exists() and seconds:seconds=max(30,int(seconds-(time.time()-state.stat().st_mtime)))
            self.call("tick",json=dict(**lease,state="working",progress=min(.999,max(0,info.get("fraction",0))),
                      seconds=int(seconds),step=stage,message=info.get("message","Preparing the rapid studio" if self.lane=="rapid" else "Waiting for Sabin")[:150]))
            if time.monotonic()>=retry_after and not self.stopping.is_set():
                try:
                    preview=self.send_preview(job,work,info,preview)
                except (Canceled,LeaseExpired):
                    raise
                except (OSError,RuntimeError,ValueError,requests.RequestException):
                    # The next heartbeat and final package delivery have priority.
                    retry_after=time.monotonic()+90.
            self.stopping.wait(10)

        self.settle(job["id"])

    def settle(self,key):
        # The server confirmed a terminal state for this exact reservation.
        # Drop the reference before the receipt so cleanup itself can resume.
        if not KEY.fullmatch(key) or read(self.journal)["id"]!=key:
            raise RuntimeError("Unexpected settlement")
        work=ROOT/"jobs"/key
        if work.is_symlink():raise RuntimeError("Unexpected job directory")
        (work/"reference.jpg").unlink(missing_ok=True)
        if work.is_dir():retention.acknowledged(work)
        self.journal.unlink(missing_ok=True)
        print(self.lane,"settled",flush=True)
        self.trim(now=True)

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
                retention.acknowledged(work)
            if self.child is not None:self.child.poll()
        self.journal.unlink(missing_ok=True)
        print("free cancellation confirmed",flush=True)
        self.trim(now=True)

    @staticmethod
    def free_host():
        return any((SETTINGS/name).exists() for name in ("free.json","free-claim.json"))

    def cycle(self):
        try:
            return self.claim()
        except Canceled as event:
            self.cancel(event.args[0])
            return 0

    def claim(self):
        if self.stopping.is_set():return 0
        body=read(self.journal) if self.journal.is_file() else {}
        # A legacy worker may finish its existing lease. It must never
        # advertise fresh capacity, including after a restart or upgrade.
        if self.lane=="rapid" and not ((self.dedicated and not self.free_host()) or (self.hybrid and self.free_host())):
            self.http.headers.pop("X-PK-Worker",None)
        if self.lane=="rapid" and not body and "X-PK-Worker" not in self.http.headers:
            print("Rapid admission disabled on this host",flush=True)
            self.stopping.set()
            return 0
        # A new lease starts a delivery clock. Leave queued requests on the
        # server in FIFO order until the studio can safely accept more work.
        if not body and not self.room():return 15
        record=self.call("claim",json=body)
        self.studio=record.get("studio")==1
        if record["job"]:
            self.process(record["job"])
            return 0
        if body:
            if record.get("settled")==body["id"]:self.settle(body["id"])
            else:self.journal.unlink(missing_ok=True)
            return 0
        return max(5,min(30,int(record['poll'])))

    def run(self):
        backoff=3
        while not self.stopping.is_set():
            try:
                self.trim()
                delay=self.cycle()
                backoff=3
            except LeaseExpired:
                self.journal.unlink(missing_ok=True)
                delay=1
            except (requests.RequestException,RuntimeError,ValueError,KeyError,OSError,subprocess.TimeoutExpired) as e:
                # Never print HTTP headers, query strings, customer input or secrets.
                print(self.lane,"retrying",type(e).__name__,flush=True)
                delay=backoff;backoff=min(45,backoff*2)
            if delay:self.stopping.wait(delay)

if __name__=='__main__':
    os.umask(0o077)
    lane=sys.argv[1]
    if lane not in LANES:raise SystemExit("Expected a configured queue")
    with (SETTINGS/(lane+".lock")).open("a") as lock:
        fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        worker=Worker(lane,config(lane))
        for sig in (signal.SIGINT,signal.SIGTERM):
            signal.signal(sig,worker.stop)
        # The renderer link and both queue configurations are independent.
        # Confirm the release this process loaded without logging any lease.
        print("PromptKnight queue",lane,"loaded",worker.release,flush=True)
        worker.run()
