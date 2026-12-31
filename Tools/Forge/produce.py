"""One prompt, one finite production. Run from courier with an inherited lock.
Free jobs use the local artist and cameras. Only an authenticated Rapid
worker can dispatch sketches and motion references to the metered provider.
"""
from pathlib import Path
from functools import partial
import json,sys,os,hashlib,shutil,subprocess,time,fcntl,traceback,secrets,contextlib,re
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import courier
import production_checkpoint as checkpoint
import production_clock,production_quality
from courier import read,save
import direct,process,duration,stunts,filmwire
from h3session import Camera

HOME=Path.home()
PY=process.PY
IDEA=HOME/"models/ideogram4.6/venv/bin/python"
AM=process.AM
TRAINENV=dict(PYTHONPATH=str(process.CAP))
from readers import FAMILIES,family
ROOT=courier.ROOT
FOLDER=Path.cwd()
REVISION=129
GENERATOR='TRELLIS.2'
FACIAL_ACTIONS='idle win hit heal jump landing down turn glide crouch swap'.split()
SURFACE=ROOT.parent/".surface/bin/python"
ENV=dict(os.environ,HF_HUB_OFFLINE="1",TRANSFORMERS_OFFLINE="1",OPENBLAS_NUM_THREADS="1",
         OMP_NUM_THREADS="1",PYTHONDONTWRITEBYTECODE="1",TOKENIZERS_PARALLELISM="false")
class Problem(Exception):
    def __init__(self, message, *, code=''):
        super().__init__(message)
        self.code=code

def sha(path):
    with path.open("rb") as f:return hashlib.file_digest(f,"sha256").hexdigest()

def run(*cmd,env=None,cwd=None,poll=None,log=None):
    opts=dict(ENV,**(env or {}))
    print("run",*map(str,cmd),flush=True)
    with contextlib.ExitStack() as stack:
        f=stack.enter_context(Path(log).open("ab")) if log else None
        proc=stack.enter_context(subprocess.Popen([str(k) for k in cmd],env=opts,cwd=cwd,stdin=subprocess.DEVNULL,
              stdout=f,stderr=subprocess.STDOUT))
        while True:
            try:
                code=proc.wait(timeout=4 if poll else None)
                break
            except subprocess.TimeoutExpired:poll()
        if code in (-2,-9,-15,130,137,143):
            raise InterruptedError(f"Render interrupted ({code})")
        if code:raise subprocess.CalledProcessError(code,cmd)

def copy(source,target):
    target.parent.mkdir(exist_ok=True,parents=True)
    temp=target.with_suffix(".building")
    shutil.copyfile(source,temp)
    temp.replace(target)

def validate_sculpt(folder,key):
    dest=folder/"result"
    manifest=read(dest/"files.json")
    names=[f"Bake/{key}.glb",f"Bake/{key}.json",f"Dense/{key}_Relief.png",f"Dense/{key}_Irradiance.png",f"Dense/{key}.json"]
    for name in names:
        path=dest/name
        if sha(path)!=manifest[name]:raise Problem("Could not verify the mesh. Try a different drawing.")
    receipt=read(dest/"Bake"/(key+".json"))
    options=receipt.get('options',{})
    if options.get('mode')!='1536_cascade' or options.get('names')!=[key]:
        raise Problem("The sculpt returned an unexpected reconstruction.")
    return names

def pretrained(group):
    # The optional starter network must have a matching record that
    # identifies every training actor as a local reconstruction.
    folder=ROOT/'Readers'
    path=folder/(group+'.pt')
    if not (folder/'lineage.json').exists():return None
    data=read(folder/'lineage.json')
    entry=data['models'].get(group)
    if not entry:return None
    if entry.get('generator')!=GENERATOR or not entry.get('actors') or any('_meshy' in a['actor'] for a in entry['actors']):
        raise Problem("The tracking library has an unexpected source.")
    if entry.get('sha256')!=sha(path):
        raise Problem("The tracking library did not pass verification.")
    return path

def ready(path):
    return path.is_file() and path.stat().st_size>4

def fitting_order(kind):
    """Test a walking fan on the same cached sculpt before paying for another.

    A missing tentacle is a different case. A graft can reproduce eight
    contacts and still displace distinctive markings. Prefer complete
    silhouettes in the current set of three views before adding a rear arm.
    """
    if kind=='radial':
        return [(k,repair) for group in (range(3),range(3,6)) for repair in (False,True) for k in group]
    modes=(False,True) if kind=='crawler' else (False,)
    return [(index,repair) for index in range(4) for repair in modes]


class Production:
    def __init__(self,request,*,camera_pool=None):
        self.camera_pool=camera_pool
        self.request=request
        self.key=request["id"]
        self.summary=dict(revision=REVISION,generator=GENERATOR,films=0)
        self.start=time.time()
        self.times=read(Path('timeline.json')) if ready(Path('timeline.json')) else []
        self.runfolder=Path("runs")/self.key
        self.bind=Path("Binds/Local")/self.key
        self.state=Path("state.json")
        if ready(self.state):
            prior=read(self.state)
            if prior.get("revision")==REVISION and prior.get("generator")==GENERATOR:
                for k in ("fraction","films","planned","tracked","art","attempt","repair","walking_legs","title","rig",
                          "fit_checks","fit_diagnostics","surface_repair","swing_checks","swing_source","swing_attempts",
                          "swing_reach","swing_hold","swing_strategy","swing_conflicts"):
                    if k in prior:self.summary[k]=prior[k]
        self.camera=None

    def update(self,stage,text,fraction=0.,**extra):
        # This clock is an estimate for an active run only. A busy GPU,
        # retries and a stalled transfer must never inherit a previous ETA.
        self.summary.pop('seconds',None)
        if stage in ('concept','mesh','rig','samples','reader'):
            family=getattr(self,'family','')
            adapt=not family or (ROOT/'Readers'/(family+'.pt')).is_file()
            extra.setdefault('seconds',duration.setup(stage,getattr(self,'kind',''),adapt,
                                                      getattr(self,'shot_count',42),steps=filmwire.steps()))
        elif stage in ('finish','export'):
            extra.setdefault('seconds',duration.finish(self.kind,fraction))
        if getattr(self.camera_pool,'distributed',False):
            # Sabin's serial ETA is misleading when cameras run concurrently.
            # Keep real progress counts until a station pool is calibrated.
            extra.pop('seconds',None)
        # A second sculpt is progress through the same job. The numeric
        # meter should not jump back to the first drawing during retries.
        fraction=max(fraction,self.summary.get('fraction',0.))
        if stage=='ready' and self.summary.get('intervention'):
            self.summary['intervention']=dict(self.summary['intervention'],phase='recovered')
        self.summary.update(stage=stage,message=text,fraction=fraction,**extra)
        print(round(time.time()-self.start),text,flush=True)
        self.times.append({**self.summary,"at":time.time()})
        save(Path("timeline.json"),self.times)
        checkpoint.write(self.state,self.summary)

    def yield_priority(self):
        # An operator's normal workstation runs are unaffected. The web
        # workers share one GPU. Use a process-owned lock, never a marker
        # left behind by a worker which crashed or lost its lease.
        if not getattr(self,'free_worker',False):return
        path=courier.WORK/"rapid.lock"
        if not path.exists():return
        with path.open("a") as gate:
            try:fcntl.flock(gate,fcntl.LOCK_SH|fcntl.LOCK_NB)
            except BlockingIOError:
                if self.camera and self.camera.live():self.camera.release()
                state=self.summary.copy()
                self.update("queue","Saved your place while a rapid skin finishes",
                            self.summary.get("fraction",0))
                fcntl.flock(self.guard,fcntl.LOCK_UN)
                fcntl.flock(gate,fcntl.LOCK_SH)
                fcntl.flock(self.guard,fcntl.LOCK_EX)
                self.summary=state
                save(self.state,state)

    def gpu(self,required):
        self.yield_priority()
        # Serialize heavy work on this host and coexist with other GPU
        # workloads. Never unload a service or assume that a busy card is free.
        if (self.camera and not getattr(self.camera,'distributed',False)
                and self.camera.live() and process.free_vram()<required+4096):
            self.camera.release()
        while process.free_vram()<required:
            if self.summary.get("stage")!="queue":
                self.update("queue","Waiting for GPU memory",self.summary.get("fraction",0))
            time.sleep(30)

    def draw(self,folder,profile):
        self.gpu(76000)
        self.update("concept","Trying a clearer pose" if profile else "Sketching the character",.012)
        run(IDEA,"-u",HERE/"artist.py",cwd=folder,env={'NIGHT_FIT_VIEW':profile})

    def design(self):
        if not Path("choices.json").is_file():
            if Path('motion-reuse.json').exists():
                raise ValueError("Missing design for preserved motion")
            import repair_tools,studio_frame
            profile=getattr(self,'intervention','')
            if profile in studio_frame.PROFILES:
                repair_tools.redraw(sys.modules[__name__],self,profile)
            else:
                self.draw(Path('.'),'')
            if Path("declined.json").exists():raise Problem(read(Path("declined.json"))["reason"],code="concept")
        self.spec=read(Path("spec.json"))
        self.name=self.spec["name"]
        self.kind=self.spec["rig"]
        self.family=family(self.spec)
        self.summary.update(title=self.name,rig=self.kind)
        if self.kind=="quadruped":
            self.spec.update(seat_pads=True)
        if self.kind=="radial":
            self.spec.update(repair_rear=True,curl_weights=True)
        assert self.spec["id"]==self.key
        self.choices=read(Path("choices.json"))

    def sculpt(self,index,seed,attempt):
        # Stage the installed worker and validate its complete input set.
        # Exposed portraits can need an extra copy of the original PBR field.
        # Scope this extension to a single new job. Retain both script hashes.
        ref=Path("Concepts")/f"{index}.png"
        policy=Path(f"build-{attempt}.json")
        jobroot=HOME/"demoBuild/sabin-assets"
        if policy.is_file():
            last=read(policy)
            if (not re.fullmatch('[0-9a-f]{16}',last['id']) or last["seed"]!=seed or
                    last["concept"]["choice"]!=index or last["name"]!=self.key):
                raise Problem("The interrupted sculpt does not match this request.")
            old=jobroot/last["id"]
            if (old/"result/files.json").is_file():
                # A valid output manifest alone does not distinguish an earlier
                # drawing of the same actor. Reuse only the original inputs.
                if (old.is_symlink() or last['action']!='prop' or read(old/'job.json')!=last or
                        sha(ref)!=last['inputs']['source.png'] or
                        sha(ref.with_suffix('.txt'))!=last['inputs']['prompt.txt']):
                    raise Problem("The completed sculpt does not match this drawing.")
                return old,validate_sculpt(old,self.key)
            if (old/"sculpt.failed").is_file():
                raise subprocess.CalledProcessError(2,"previous sculpt failed")
            # A reboot can leave a partial sparse field. Keep it separate
            # for diagnosis, and retry this same seed and concept in a fresh
            # directory rather than consuming one of the artistic retries.
            checkpoint.write(Path(f"interrupted-{attempt}-{last['id']}.json"),last)
        self.gpu(70000)
        detail=f"Trying shape {attempt+1} for {self.name}" if attempt else "Sculpting "+self.name
        self.update("mesh",detail,.075+attempt*.017,attempt=attempt+1)
        jobid=secrets.token_hex(8)
        folder=jobroot/jobid
        folder.mkdir(parents=True,exist_ok=False,mode=0o700)
        copy(ref,folder/"source.png")
        copy(ref.with_suffix(".txt"),folder/"prompt.txt")
        copy(ROOT/"Skill/worker.py",folder/"worker.py")
        inp={p:sha(folder/p) for p in ("source.png","prompt.txt")}
        sculpt=process.CAP/"understory/sculpt.py"
        if self.kind in ('biped','quadruped','hover'):
            import material_plate
            inp.update(material_plate.stage(folder,ROOT/"Skill/worker.py",sculpt))
        # Only new work uses the verified shortcut. Interrupted tasks retain
        # their original launcher and input manifest until the next attempt.
        import sculpt_loader
        inp.update(sculpt_loader.stage(folder,sculpt,inp))
        import sculpt_budget
        inp.update(sculpt_budget.stage(folder))
        job=dict(action="prop",id=jobid,name=self.key,host="dedicated-rapid" if os.environ.get('NIGHT_RAPID')=='1' and os.environ.get('NIGHT_SHARED_GPU')!='1' else "sabin",inputs=inp,
              installed_worker=sha(ROOT/"Skill/worker.py"),sculpt_source=sha(sculpt),
              seed=seed,tokens=104000,triangles=72000,size=2048,rays=128,facade=0,
              worker_sha256=sha(folder/"worker.py"),concept=dict(choice=index))
        checkpoint.write(policy,job)
        checkpoint.write(folder/"job.json",job)
        try:
            self.run_sculpt(folder)
        except subprocess.CalledProcessError as exc:
            checkpoint.write(folder/"sculpt.failed",{"returncode":exc.returncode})
            raise
        return folder,validate_sculpt(folder,self.key)

    def run_sculpt(self,folder):
        # The sculpt helper owns job.log and prints its last lines if a
        # subprocess fails. Redirecting the helper back there makes tail
        # read its own output indefinitely. Keep the two streams separate.
        child=folder/'job.log'
        log=folder/'launcher.log'
        if log.is_symlink() or (log.exists() and child.exists() and log.samefile(child)):
            raise OSError("Sculpt helper needs a distinct diagnostic stream")
        run(sys.executable,"worker.py","run",cwd=folder,log=log)

    def model(self, *, order=fitting_order):
        path=Path("binding.json")
        if path.exists() and (self.bind/"surface.npz").is_file():return
        choices=self.choices["order"]
        plan=order(self.kind)
        extra_plates=getattr(self,'supplemental',{})
        if extra_plates:
            plan=[(attempt,graft) for graft in ((False,True) if self.kind in ('crawler','radial') else (False,))
                  for attempt in extra_plates]
        reviewed=Path("studio-choice.json")
        if reviewed.exists() and not extra_plates:
            entry=read(reviewed)
            pick=(int(entry['attempt']),bool(entry.get('graft_rear',False) or entry.get('mirror_legs',False)))
            if pick not in plan:raise ValueError('Unknown study selection')
            plan=[pick]+[k for k in plan if k!=pick]
        import recovery
        skipped=recovery.rejected(self)
        checks=[]
        self.summary['fit_checks']=checks
        self.summary['fit_diagnostics']=[]
        # A verified reconstruction is retried exactly once, against all the
        # same preshoot gates. The original sculpt and its manifest stay intact.
        from collections import deque
        pending=deque((n,g,None) for n,g in plan)
        while pending:
            attempt,graft,contour=pending.popleft()
            if attempt in skipped:continue
            if self.kind=="radial":self.spec['graft_rear']=graft
            if self.kind=="crawler":self.spec['mirror_legs']=graft
            if attempt in extra_plates:idx,seed=extra_plates[attempt]
            else:
                idx=choices[attempt%len(choices)]
                seed=self.choices["plates"][str(idx)]["seed"]+7963*(attempt//len(choices))
            report=Path("Inspections")/f"mesh-{attempt}.json"
            try:
                # The player sees the actual selected concept, even if
                # a later attempt wins. The verified 3D portrait replaces it.
                ref=Path("Concepts")/f"{idx}.png"
                if ref.is_file() and ref.stat().st_size<=courier.LIMITS['preview']:
                    copy(ref,Path("preview.png"))
                    self.summary['art']='concept'
                source,names=self.sculpt(idx,seed,attempt)
                for name in names:
                    target=Path("Art/Local")/(Path(name).name if name.startswith("Bake/") else name)
                    copy(source/"result"/name,target)
                if contour:copy(contour,Path('Art/Local')/(self.key+'.glb'))
                self.cast()
                layout="flight" if self.spec.get("winged") else self.kind
                message="Fitting the "+layout+" skeleton"
                if graft:
                    message="Checking the leg pairs" if self.kind=="crawler" else "Checking the rear tentacles"
                self.update("rig",message,.16,attempt=attempt+1,repair=graft)
                for extra in ('outer.npz','felt.npy','felt.json','visor.json','neck.json','patches.json','patches.npz','undercoat.json','coverage.json','coat.jpg','anchors.npz','body.bin','body.version','trim.npy'):
                    (self.bind/extra).unlink(missing_ok=True)
                # Reject severe cleanup damage before binding. A failed screen
                # follows the same cached, bounded retry order as a failed rig.
                screen=("--screen",report) if self.kind=="biped" else ()
                if self.kind=="hover" or (self.kind=="ray" and self.spec.get("winged")):
                    screen=("--concept",ref)
                run(PY,HERE/"anatomy.py","Local/"+self.key,*screen)
                if self.kind in ('quadruped','crawler'):
                    self.update("rig","Checking the silhouette from six angles",.168)
                    run(SURFACE,HERE/"undercoat.py",self.bind,"--auto")
                if self.kind=='biped':
                    run(SURFACE,HERE/"tufts.py","--bind",self.bind)
                if not (self.bind/'felt.npy').is_file():run(SURFACE,HERE/"stitch.py","--bind",self.bind)
                if self.kind=='biped' and not Path('reference.jpg').exists():
                    import brief
                    if brief.beaked_visor(self.spec.get("original",""),self.spec.get("prompt","")):
                        run(PY,HERE/"visor.py",self.bind,Path("Art/Local")/(self.key+".glb"),ref)
                if self.kind=='ray' and self.spec.get("winged"):
                    run(PY,HERE/"membrane.py",self.bind)
                if self.kind=='radial':
                    run(PY,HERE/'sucker.py',self.bind,self.bind)
                import fit_receipt
                # Pre-camera only. The later verification and export checks
                # must always reject a bad surface without changing it.
                path_report=self.bind/'fitcheck.json'
                path_report.unlink(missing_ok=True)
                early=not any(p.exists() for p in
                       (path,Path('tracking.json'),self.runfolder/'films',Path('fitting.pnf')))
                try:
                    options=('--verify-contour',) if contour else ('--repair',) if early else ()
                    run(PY,HERE/"fitcheck.py",self.key,*options)
                except subprocess.CalledProcessError as exc:
                    # Only a completed negative verdict justifies a new sculpt.
                    # A broken tool says nothing about the player's design.
                    if fit_receipt.rejected(path_report,self.key,exc.returncode):
                        if early and not contour and self.kind=='hover':
                            import dense_shell
                            master=source/'Master'/(self.key+'.pt')
                            diagnosis=fit_receipt.entry(path_report)
                            if dense_shell.eligible(self.spec,diagnosis,master.with_suffix('.pbr.json')):
                                candidate=Path('Repair')/f'shell-{attempt}'/'opaque.glb'
                                self.update('rig','Separating the solid body from its glow',.168)
                                try:
                                    run(SURFACE,HERE/'dense_shell.py',master,ref,candidate)
                                except subprocess.CalledProcessError:
                                    print('Opaque contour unavailable. Continuing the original fit plan.',flush=True)
                                else:
                                    pending.appendleft((attempt,graft,candidate))
                        raise
                    self.summary['failed_tool']='fitcheck'
                    raise Problem("The studio could not finish checking this rig.") from exc
                finally:
                    issue=fit_receipt.entry(path_report)
                    if issue and len(self.summary['fit_diagnostics'])<12:
                        self.summary['fit_diagnostics'].append(dict(issue,attempt=attempt+1,graft=graft))
                run(PY,HERE/"camera.py","ref",self.bind)
                run(PY,HERE/"portraits.py",self.key)
                copy(Path("Portraits")/(self.key+".png"),Path("preview.png"))
                self.summary['art']='bind'
                record=read(self.bind/'rig.json')
                repair=read(contour.with_suffix('.json')) if contour else None
                if repair:
                    if repair['mesh']!=sha(Path('Art/Local')/(self.key+'.glb')):
                        raise Problem("The fitted contour changed while it was being checked.")
                    self.summary['surface_repair']='opaque'
                save(path,dict(id=self.key,attempt=attempt,job=source.name,seed=seed,index=idx,verified=True,
                               contour=repair,
                               shape_repair=record['aux'].get('repair'),bind_sha256=sha(self.bind/'surface.npz'),
                               generator=GENERATOR,mesh_sha256=sha(Path('Art/Local')/(self.key+'.glb'))))
                return
            except subprocess.CalledProcessError as exc:
                print("Rig attempt",attempt,exc,flush=True)
                # Survive retirement of the sculpt without retaining its files.
                scripts=('anatomy','fitcheck','portraits','stitch','membrane','tufts','sucker','camera','undercoat','visor')
                step='sculpt'
                if isinstance(exc.cmd,(list,tuple)) and len(exc.cmd)>1:
                    name=Path(exc.cmd[1]).stem
                    if name in scripts:step=name
                if step=='anatomy' and report.is_file():
                    try:
                        if read(report).get('rejected') is True:step='mesh_cleanup'
                    except (ValueError,OSError,AttributeError):pass
                checks.append(step)
        if skipped:raise Problem("I couldn't recover the eyes on this character. Try a clearer face or a closed helmet.",code="eyes")
        if checks and all(c in ('sculpt','camera','portraits') for c in checks):
            raise Problem("Studio could not complete the model or the portrait.")
        raise Problem("This shape did not fit the rig. Try clearer, separated limbs or another body type.",code="rig")

    def cast(self):
        Path("Art/Briefs").mkdir(parents=True,exist_ok=True)
        save(Path("Art/Briefs/cast.json"),[self.spec])

    def teach(self):
        folder=Path("Samples")/self.family
        model=Path("Readers")/(self.family+".pt")
        if checkpoint.reader_ready(self,model,GENERATOR):return
        candidate=model.with_suffix('.training')
        self.update("samples","Checking joint placement",.183)
        model.parent.mkdir(exist_ok=True)
        count=2016 if self.kind in ("quadruped","radial","crawler") else 1728
        run(PY,"-u",HERE/"camera.py","samples",self.bind,"--name",self.family,
            "--count",count,"--workers",8)
        self.gpu(41400)
        self.update("reader","Training the motion tracker for "+self.name,.205)
        base=pretrained(self.family)
        env=dict(TRAINENV,MOCAP_CREATURE="assets/"+self.key)
        if base:
            import reader_plan
            plan=reader_plan.choose(self.family,'auto')
            schedules=['auto','reference'] if plan.name=='short' else ['reference']
            for policy in schedules:
                try:
                    run(AM,"-u",HERE/"adapt.py",folder,base,candidate,"--policy",policy,env=env)
                    break
                except subprocess.CalledProcessError:
                    print("Tracking schedule missed its quality target",self.family,policy,flush=True)
            else:base=None
        if not base:
            # No family weights or high held-out error. The original local
            # backbone can learn the whole rig from this character alone.
            run(AM,"-u","-m","mocap.train",folder,folder/"labels.json",model.with_suffix(".partial"),17,32,env=env)
            model.with_suffix(".partial").replace(candidate)
        checkpoint.publish_reader(self,model,GENERATOR,sha(base) if base else None)

    def face(self,*,allow_repair=False):
        # Read eyes from the *finished 3D bind*. No support is assumed for
        # opaque helmets, mechanical lights or non-paired eyes.
        home=Path("Expressions")/self.key
        if not (home/'socket.json').exists():
            self.update("rig","Checking the face and helmet",.17)
            run(PY,HERE/"faceview.py",self.key)
            if not (home/'portrait.png').is_file():return []
            if not (home/'boxes.json').is_file():
                self.gpu(26500)
                paired=("--pair",) if self.kind in ("biped","quadruped") else ()
                run(IDEA,"-u",HERE/"findeyes.py",home,"--device","cuda",*paired)
            if not (home/'socket.json').is_file():
                run(PY,HERE/"ocular.py",self.key)
        if allow_repair:
            import recovery
            recovery.attempt(sys.modules[__name__],self,home)
            report=Path("Restoration/coverage.json")
            if report.is_file() and read(report).get("rebuild_surface"):
                done=Path("Restoration/done.json")
                self.summary["surface_repair"]=("restored" if done.is_file() and read(done).get("verified")
                                                else "declined")
        if not read(home/'socket.json')['enabled']:return []
        if (self.kind=="ray" and self.spec.get("winged") and
                not (self.bind/"neck.json").exists() and not (self.bind/"anchors.npz").exists() and
                not (Path("Readers")/(self.family+".pt")).exists()):
            run(PY,HERE/"flight_neck.py",self.bind,home)
        if (self.bind/"neck.json").exists():
            binding=read(Path("binding.json"))
            changed=sha(self.bind/"surface.npz")
            if binding.get('bind_sha256')!=changed:
                run(PY,HERE/"fitcheck.py",self.key)
                run(PY,HERE/"camera.py","ref",self.bind)
                run(PY,HERE/"ocular.py",self.key)
                binding.update(bind_sha256=changed)
                save(Path("binding.json"),binding)
                if not read(home/'socket.json')['enabled']:return []
        run(PY,HERE/"facecues.py",self.key,"--alternates","--shared")
        shots=[Path(x) for x in Path("Expressions/eyes.list").read_text().splitlines() if x]
        if [x.stem for x in shots]!=['blink','glance']:raise Problem('A facial camera was not prepared')
        run(PY,HERE/"acting.py",self.key,"--shared")
        acting=[Path(x) for x in Path("Expressions/acting.list").read_text().splitlines() if x]
        if acting:
            if [x.stem for x in acting]!=['breath','cheer']:raise Problem("Incomplete portrait camera")
            # The accepted photo can change after an eye repair. Reuse
            # only a byte-for-byte match to today's final projection.
            import portrait_cache
            if not portrait_cache.current(home):
                self.gpu(26500)
                run(IDEA,"-u",HERE/"facemarks.py",self.key,"--device","cuda")
            run(PY,HERE/"muscles.py",self.key)
            if read(home/'controls.json')['features']:shots.extend(acting)
        return shots

    def body_cues(self):
        run(PY,HERE/"direct.py",self.key)
        files=[self.runfolder/"cues"/(f+".json") for f in direct.ACTIONS]
        assert len(files)==36 and all(p.is_file() for p in files)
        run(PY,HERE/"mallet.py",self.key)
        files.append(self.runfolder/"cues"/"swing.json")
        files.extend(stunts.prepare(self.key))
        return files

    def film(self,expressions=(),*,train=None):
        files=self.body_cues()
        # Use a separate subject folder in the same H3 session, so the body
        # tracker can never mistake an eye close-up for a two-camera shot.
        if getattr(self,'free_worker',False):
            # Capture finishes before tracking. The camera can stay parked for
            # a retry when the card has room. It never films concurrently with
            # the free worker’s reader.
            with self.camera_stage():
                self.acquire(files,expressions)
                self.yield_priority()
                if self.camera.live():
                    free=process.free_vram()
                    if free<26500:self.camera.release()
                    print("Camera before tracking", "parked" if self.camera.live() else "returned",
                          free, "MiB available", flush=True)
                self.track_shots(files,Path("session.list"))
                self.camera.release()
                run(PY,HERE/"stuntfit.py",self.key)
            self.align_face(expressions)
            return
        from overlap import ReadAhead
        with self.camera_stage(), ReadAhead(ENV) as reader:
            self.acquire(files,expressions,reader,train=train)
            self.track_shots(files,Path("session.list"),reader.finish())
            # Solve from the already fitted detections, no second GPU pass.
            run(PY,HERE/"stuntfit.py",self.key)
        self.align_face(expressions)

    @contextlib.contextmanager
    def camera_stage(self):
        if self.camera is not None:raise RuntimeError("Nested camera session")
        self.camera=self.camera_pool or Camera(ENV)
        try:
            yield
        finally:
            self.camera.release()
            self.camera=None

    def camera_ready(self,count=None):
        def start():
            if self.camera_pool:return self.camera.prepare(process.free_vram,count)
            return self.camera.prepare(process.free_vram)
        if not self.camera or not start():
            self.gpu(71000)
            if self.camera_pool and self.camera and not start():
                raise Problem("The camera needs more space.")

    def expose(self,jobs,poll=None):
        if self.camera and getattr(self,'free_worker',False):
            for line in Path(jobs).read_text().splitlines():
                if not line:continue
                self.yield_priority()
                self.camera_ready(1)
                one=Path("current.list")
                one.write_text(line+"\n")
                self.camera.film(one,poll)
                if poll:poll()
        elif self.camera:
            self.camera.film(jobs,poll)
        else:
            # Single-shot studies do not hold any resources between takes.
            run("bash",HERE/"film.sh",jobs,log="film.log",poll=poll)

    def pending(self,files):
        if self.camera_pool:return self.camera_pool.pending(files)
        return [f for f in files if not process.ready(f)]

    def acquire(self,body,expressions,reader=None,*,train=None,defer_faces=False):
        files=body+list(expressions)
        if self.camera_pool:
            from footage import unique
            files=unique(files)
            # A retry may interrupt the final switch. Replay the saved edit
            # before admitting the selected versions to the camera pool.
            if (self.runfolder/'decision.json').exists():
                self.commit_cameras()
        # An interrupted transfer can leave footage without its matching
        # camera record. Quarantine that take only and reacquire it.
        for f in files:
            movie=f.parent.parent/"films"/(f.stem+".mp4")
            if movie.exists() and not process.ready(f):
                movie.replace(movie.with_suffix(".interrupted"))
        todo=Path("remaining.list")
        allcues=Path("session.list")
        allcues.write_text("\n".join(map(str,body))+"\n")
        missing=self.pending(files)
        if missing:
            todo.write_text("\n".join(map(str,missing))+"\n")
            self.camera_ready(len(missing))
            def start_reader():
                if reader and not (self.runfolder/"decision.json").exists():
                    reader.open(body,process.free_vram,remote_camera=getattr(self.camera,'distributed',False))
            def tick():
                count=sum(int(process.ready(f)) for f in files)
                if self.summary.get("stage")!="video" or self.summary.get("films")!=count:
                    self.update("video",f"Filming {self.name}  ·  {count} / {len(files)}",.31+.483*count/len(files),
                                films=count,seconds=duration.batch(self.times,count,len(files),time.time(),self.kind,
                                                                   steps=filmwire.steps()))
            if train:
                self.camera.during_training(todo,train,start_reader,tick)
            else:
                start_reader()
                tick()
                self.expose(todo,tick)
        elif train:
            # A resumed production may still need to finish its local reader.
            train()
        if self.pending(files):raise Problem("A motion take was interrupted. Reconnect to the studio.")
        self.summary["films"]=len(files)
        if not defer_faces:self.portrait_motion(expressions,len(files))

    def portrait_motion(self,expressions,count,*,solve_body=None):
        """Read portraits independently of the body after all films verify."""
        if solve_body and not expressions:
            solve_body()
            return
        if expressions:
            if not solve_body:self.update("track","Reading the eye close-ups",.794,seconds=208)
            face=Path("Expressions")/self.key
            alternate=Path("runs")/("eyes_"+self.key)/"cues/watch.json"
            # When H3 pushes past the other eye leave the original film in
            # place for audit and acquire a second, wider composition.
            if alternate.exists() and not self.camera_pool and not process.ready(alternate):
                stale=alternate.parent.parent/"films/watch.json"
                if stale.exists():stale.replace(stale.with_suffix(".interrupted.json"))
            eyes=partial(run,PY,"-u",HERE/"readface.py",self.key,"--shared")
            features=partial(run,PY,"-u",HERE/"facesolve.py",self.key,"--shared")
            if solve_body:
                # The CPU reads disjoint portrait films. The GPU reads only
                # the body slate. Finish all readers before a wider take
                # can replace a receipt or extend the imported manifest.
                tasks=dict(body=solve_body,eyes=eyes)
                if len(expressions)>2:tasks['features']=features
                production_clock.parallel('tracking',tasks)
            else:eyes()
            metrics=read(face/"performance.json")
            if metrics['needs_wide'] or alternate.exists():
                run(PY,HERE/"facecues.py",self.key,"--wide","--shared","--list","wide.list")
                if self.pending([alternate]):
                    self.update("track","Retaking the eyes with a wider lens",.795,seconds=246)
                    movie=alternate.parent.parent/"films/watch.mp4"
                    if movie.exists():movie.replace(movie.with_suffix(".interrupted"))
                    self.camera_ready(1)
                    self.expose("Expressions/wide.list")
                    if self.pending([alternate]):raise Problem("Incomplete wide portrait")
                    eyes()
                self.summary["films"]=count+1
            if len(expressions)>2 and not solve_body:
                self.update("track","Fitting expressions to the skull",.797,seconds=205)
                features()

    def track_shots(self,files,allcues,solved=False):
        def track():
            # A workstation job can arrive during a long reader pass. Give
            # back the idle H3 reservation without unlocking the active solve.
            if (getattr(self,'free_worker',False) and self.camera and self.camera.live()
                    and process.free_vram()<16384):
                self.camera.release()
            count=sum(1 for p in (self.runfolder/"clips").glob("*/fit.json") if p.parent.name in direct.ACTIONS or p.parent.name=="swing" or p.parent.name in stunts.TAKES)
            if self.summary.get("stage")!="track" or self.summary.get("tracked")!=count:
                self.update("track",f"Fitting motion  ·  {count} / {len(files)}",.80+.107*count/len(files),tracked=count,seconds=round(92+108*(1.-count/len(files))))
        track()
        if not solved:
            self.gpu(18000)
            run(PY,"-u",HERE/"stream_solve.py",allcues,"--report","solve.json",poll=track,log="solve.log")
        if not all(process.done(f) for f in files):raise Problem("Some camera views did not track. This skin needs a new take.")

        self.summary["tracked"]=len(files)
        self.review()
        self.check_tool()

    def check_tool(self):
        # Missed or occluded hammer arcs only require another mallet film.
        # Leave all locomotion edits and all alternate footage intact.
        jobs=Path("hammer.list")
        for attempt in range(3):
            self.update("track","Checking hand placement and hammer clearance",.9145,seconds=92)
            run(PY,HERE/"hammer_review.py",self.key)
            result=read(self.runfolder/"hammer.json")
            if result["count"]==2 or (result["count"]==1 and attempt>=1):
                self.note_swing(result)
                return
            if attempt==2:break
            run(PY,HERE/"mallet.py",self.key,"--number",attempt+1,"--list",jobs)
            self.corrections(jobs,attempt+1)
        self.swing_failure(result)

    def note_swing(self,result):
        import hammer_review
        # A small diagnostic survives cleanup. No footage, player input or
        # exception text is needed to count recoveries by rig and strategy.
        selected=result.get('selected') or {}
        source=selected.get('arc_source','profile' if selected else 'none')
        if source in ('none','profile','front','front_independent','two_wrists'):
            self.summary['swing_source']=source
        # Recompute on final review. Weight correction can change the
        # chosen take, so never count a superseded shoulder adjustment.
        for key in ('swing_reach','swing_hold','swing_strategy','swing_conflicts'):
            self.summary.pop(key,None)
        notes=hammer_review.diagnostics(result)
        if notes:self.summary['swing_conflicts']=notes
        if selected.get('rig')=='biped':
            hold=selected.get('one_hand','two')
            if hold in hammer_review.HOLDS:
                self.summary['swing_hold']=hold
                if hold!='two' and type(selected.get('recorded_one_hand'))==bool:
                    self.summary['swing_strategy']='filmed' if selected['recorded_one_hand'] else 'retargeted'
        reach=selected.get('shoulder_reach')
        if type(reach)==int and reach in (1,2) and selected.get('rig')=='biped':
            self.summary['swing_reach']=reach
        self.summary['swing_attempts']=len(hammer_review.measured(result))
        self.summary['swing_checks']=[a['check'] for a in hammer_review.measured(result)
                                      if a.get('check') in hammer_review.CHECKS]

    def swing_failure(self,result):
        self.note_swing(result)
        # The repair loop constructs a fresh worker after every failed
        # attempt. Save the bounded observations before it reloads state.
        checkpoint.write(self.state,self.summary)
        if len(self.summary['swing_checks'])>=3 and set(self.summary['swing_checks'])=={'arc'}:
            raise Problem("No confirmed hammer lift and strike.",code="swing_arc")
        raise Problem("No clear hammer swing. Try a less crowded silhouette.",code="swing")

    def align_face(self,expressions):
        if expressions:
            # A replacement camera take can change a blink. Check against the
            # final source footage while the job still holds the GPU lock.
            self.update("track","Matching eye movement to the action",.915,seconds=78)
            run(PY,"-u",HERE/"actionface.py",self.key,"--clips",*FACIAL_ACTIONS)
            self.gpu(26500)
            run(IDEA,"-u",HERE/"blinkjudge.py",self.key,"--device","cuda")
            if len(expressions)>2:
                run(PY,"-u",HERE/"liveface.py",self.key,"--shots",*FACIAL_ACTIONS)

    def review(self):
        # On a retry, use the original scores and the same deterministic
        # retake seeds. The decision is saved before any source is switched.
        review=HERE/"camera_check.py"
        self.update("track","Comparing the front and side cameras",.908,seconds=84)
        jobs=Path("corrections.list")
        if not (self.runfolder/"decision.json").exists():
            run(PY,review,self.key,"--plan",jobs)
            if self.corrections(jobs,1):
                self.remaining_angles()
        self.commit_cameras()

    def review_paired(self):
        """Study mode. Place independent mallet retakes beside body retakes.

        The 36 direct actions and the mallet have disjoint cues, films and
        fit folders. A later angle or a second mallet must wait for its own
        previous result. No camera selection changes before the last solve.
        """
        if (self.runfolder/"decision.json").exists():
            # A published body may already point to a variant. Replay its
            # durable decision and let the ordinary tool resume logic run.
            self.review()
            self.check_tool()
            return
        self.update("track","Checking camera angles and hammer clearance",.908,seconds=84)
        camera=HERE/"camera_check.py"
        body=Path("corrections.list")
        tool=Path("hammer.list")
        run(PY,camera,self.key,"--plan",body)
        def lines(path):
            return [p for p in path.read_text().splitlines() if p]
        angles=lines(body)
        check=True
        for attempt in (1,2,3):
            shots=list(angles)
            if check:
                run(PY,HERE/"hammer_review.py",self.key)
                report=read(self.runfolder/"hammer.json")
                count=report["count"]
                check=count!=2 and not (count==1 and attempt>1)
                if not check:self.note_swing(report)
                if check:
                    if attempt==3:
                        self.swing_failure(report)
                    run(PY,HERE/"mallet.py",self.key,"--number",attempt,"--list",tool)
                    mallet=lines(tool)
                    if mallet!=[str(self.runfolder/"cues"/f"swing_v{attempt}.json")]:
                        raise Problem("Unexpected hammer cue")
                    shots.extend(mallet)
            if not shots:break
            jobs=Path(f"paired-{attempt}.list")
            jobs.write_text("\n".join(shots)+"\n")
            self.corrections(jobs,attempt)
            if not angles:continue
            if attempt==1:
                body=Path("angles.list")
                run(PY,camera,self.key,"--versions",21,"--version",22,"--refine",body)
                angles=lines(body)
            elif attempt==2:
                body=Path("closeout.list")
                run(PY,camera,self.key,"--versions",21,22,"--version",23,"--pair","--refine",body)
                angles=lines(body)
        self.commit_cameras()

    def remaining_angles(self):
        jobs=Path("angles.list")
        run(PY,HERE/"camera_check.py",self.key,"--versions",21,"--version",22,"--refine",jobs)
        if self.corrections(jobs,2):
            # If two takes still miss, do one final pair with different
            # directions, leaving all valid takes untouched.
            jobs=Path("closeout.list")
            run(PY,HERE/"camera_check.py",self.key,"--versions",21,22,"--version",23,"--pair","--refine",jobs)
            self.corrections(jobs,3)

    def commit_cameras(self):
        run(PY,HERE/"camera_check.py",self.key,"--versions",21,22,23,24,"--apply")

    def corrections(self,jobs,attempt):
        files=[Path(f) for f in jobs.read_text().splitlines() if f]
        if files:
            missing=self.pending(files)
            if missing:
                for f in missing:
                    out=self.runfolder/"films"/(f.stem+".mp4")
                    if out.exists():out.replace(out.with_suffix(".interrupted"))
                todo=Path("retakes.list")
                todo.write_text("\n".join(map(str,missing))+"\n")
                self.camera_ready(len(missing))
                def tick():
                    count=sum(int(process.ready(f)) for f in files)
                    tool=jobs.name=="hammer.list"
                    if (self.summary.get("retakes")!=count or self.summary.get("pass_number")!=attempt or
                        tool!=bool(self.summary.get("tool_pass"))):
                        label=("Repeating camera takes","Locking the wide angles","Matching the last views")[min(attempt,3)-1]
                        if tool:
                            report=read(self.runfolder/"hammer.json") if (self.runfolder/"hammer.json").exists() else {}
                            previous=report.get('attempts',[])[:attempt]
                            label=("Filming a clearer hammer swing" if previous and previous[-1].get('check')=='arc'
                                   else "Refining the hammer grip")
                        self.update("track",f"{label}  ·  {count} / {len(files)}",.91 if attempt==1 else .914,
                                    pass_number=attempt,tool_pass=tool,retakes=count,seconds=90+(len(files)-count)*35)
                tick()
                self.expose(todo,tick)
            self.update("track","Checking the new camera takes",.913 if attempt==1 else .9145,
                        seconds=51+duration.finish(self.kind,.916)+3*len(files))
            if not all(process.ready(f) for f in files):raise Problem("Interrupted camera take. Reconnect to the studio.")
            self.gpu(18000)
            # A later swing or wide-angle retry must not overwrite the
            # original gun and movement review with the same pass number.
            scope="tool-" if jobs.name=="hammer.list" else ""
            run(PY,"-u",HERE/"stream_solve.py",jobs,"--report",f"retakes-{scope}{attempt}.json",log="solve.log")
            if not all(process.done(f) for f in files):raise Problem("An alternate take did not track successfully.")
        return len(files)

    def review_recordings(self,*,repolish=False):
        """Verify a complete rehearsal on the same actor and cameras only."""
        import footage
        # A motion-complete mismatch is a damaged checkpoint, never a license
        # to mint a replacement from unknown poses.
        if any(Path(p).exists() for p in ('motion-complete.json','surface-complete.json')):
            raise ValueError('Incomplete motion receipt')
        if self.kind=='crawler':
            self.family=family(read(self.bind/'rig.json')['spec'])
        record=read(Path('binding.json'))
        reader=read(Path('tracking.json'))
        if (record.get('verified') is not True or record['id']!=self.key or
            record['mesh_sha256']!=sha(Path('Art/Local')/(self.key+'.glb')) or
            record['bind_sha256']!=sha(self.bind/'surface.npz') or
            reader['binding']!=sha(Path('binding.json')) or
            not checkpoint.reader_ready(self,Path('Readers')/(self.family+'.pt'),GENERATOR)):
            raise ValueError('Unverified motion review inputs')
        slate=footage.unique([Path(v) for v in Path('session.list').read_text().splitlines() if v])
        if set(slate)!={self.runfolder/'cues'/(n+'.json') for n in (*direct.ACTIONS,'swing',*stunts.TAKES)}:
            raise ValueError('Cannot grade incomplete motion')
        for cue in slate:
            fit=read(self.runfolder/'clips'/cue.stem/'fit.json')
            if (not process.done(cue) or not footage.delivered(cue) or fit['role']!=self.key
                    or fit['take']!=cue.stem or fit['reader']!=reader['model']
                    or fit['film']!=sha(self.runfolder/'films'/(cue.stem+'.mp4'))):
                raise ValueError('Motion review source mismatch')
        if not (self.runfolder/'decision.json').is_file():
            raise ValueError('Missing camera decision')
        self.commit_cameras()
        self.update('track','Reviewing the recorded hammer swing',.9145,seconds=92)
        run(PY,HERE/"hammer_review.py",self.key,*([] if repolish else ["--private-trial"]))
        result=read(self.runfolder/'hammer.json')
        if not result.get('selected'):self.swing_failure(result)
        self.note_swing(result)
        run(PY,HERE/'stuntfit.py',self.key)
        expressions=self.face()
        if not all(map(footage.delivered,expressions)):raise ValueError('Missing face recordings')
        if repolish and expressions:
            # These takes already went through the blink judge. Recheck the
            # saved evidence and merge against the new clocks in finish().
            checkpoint.verify_blinks(self,FACIAL_ACTIONS)
        else:self.align_face(expressions)
        checkpoint.remember(self)

    def finish(self):
        import hammer_review
        self.update("finish","Checking surface deformation",.916)
        # Standalone art tools can still request a fresh correction. Pinned
        # productions use the first completed solve of this camera slate.
        saving=getattr(self,"resume_surface",False)
        resumed=saving and checkpoint.surface_ready(self)
        if not resumed:
            run(PY,HERE/"stretch.py",self.key,"--write")
        # The final swing check can feather a blocked forearm back towards
        # its original weights. Until it succeeds, stretching again from
        # anchors is safe because no derived clip has been overwritten.
        if saving:before=checkpoint.surface_signature(self)
        private=getattr(self,'grade_review',False)
        options=['--private-trial'] if private else []
        try:
            run(PY,HERE/"hammer_review.py",self.key,"--final",*options)
        finally:
            # Final weights can change which take has clean clearance.
            # Record that decision even if no take survives the last check.
            receipt=self.runfolder/'hammer.json'
            if receipt.is_file():
                review=read(receipt)
                if review.get('final'):self.note_swing(review)
        _,approved=hammer_review.selected(self.key,private=private)
        self.imperfect_swing=bool(approved.get('imperfection'))
        if saving:
            if resumed:
                if not checkpoint.surface_ready(self):
                    raise ValueError("Lost the validated surface receipt")
            else:
                checkpoint.remember_surface(self,dict(before,surface=approved["surface"]))
        self.update("finish","Balancing footsteps and grips",.936)
        run(PY,HERE/"stream_solve.py","session.list","--recut","--report","polish.json")
        expression=Path("Expressions")/self.key
        if (expression/"evidence").is_dir():
            run(PY,HERE/"merge_eyes.py",self.key)
        self.update("finish","Reviewing the movement library",.967)
        # fitcheck can stamp crawler sockets. The remaining readers use
        # only this completed bind and write disjoint private outputs.
        run(PY,HERE/"fitcheck.py",self.key)
        audits=['inspect_motion','envelope','portraits']
        if self.kind in production_quality.HANDS:audits.insert(1,'test_touch')
        production_clock.parallel('review',
            {name:partial(run,PY,HERE/(name+'.py'),self.key) for name in audits})
        try:report=production_quality.verify(self)
        except ValueError as exc:
            raise Problem("A movement missed the quality check.",code="motion") from exc
        self.update("export","Packing the character",.985)
        run(PY,HERE/"export.py",self.key,"--glb",*options)
        folder=Path("Export")
        if self.kind in {'radial','biped'}:
            copy(self.runfolder/"cut_grips.json",folder/(self.key+".grips.json"))
        for record in ("coverage","decision","selected"):
            copy(self.runfolder/(record+".json"),folder/(self.key+"."+record+".json"))
        copy(self.runfolder/"cut_audit.json",folder/(self.key+".motion.json"))
        copy(self.bind/"fitcheck.json",folder/(self.key+".surface.json"))
        for root,record in ((expression,"socket"),(expression,"performance"),(expression,"shutter"),
                            (expression,"facial"),(expression,"controls"),(self.bind,"undercoat"),(self.bind,"neck"),(self.bind,"stitch"),(self.bind,"felt")):
            item=root/(record+".json")
            if item.is_file():copy(item,folder/(self.key+"."+record+".json"))
        manifest=read(folder/(self.key+".json"))
        result=folder/(self.key+".pns")
        portrait=Path("Portraits")/(self.key+".png")
        performance=hammer_review.packed(self.key,folder,private=private)
        if (manifest.get('mallet')!=performance or
            read(folder/(self.key+'.sources.json')).get('mallet')!=performance):
            raise Problem('The exported hammer motion failed verification.')
        if self.summary.get('revision',0)>=72:
            take=manifest.get('travel',{})
            if set(take.get('takes',{}))!=set(stunts.TAKES) or take.get('role')!=self.key:
                raise Problem('The travel actions were not captured on this character.')
            for name,shot in take['takes'].items():
                if sha(self.runfolder/'films'/(name+'.mp4'))!=shot['film']:
                    raise Problem('Motion study film receipt mismatch.')
        if manifest["fallback"] or len(manifest["tracks"])!=51 or not manifest["sha256"]==sha(result):
            raise Problem("The exported skin is missing some motion. Try again.")
        if result.stat().st_size>courier.LIMITS["result"]:raise Problem("This skin is too large for multiplayer.",code="size")
        for f in manifest["tracks"].values():
            film=self.runfolder/"films"/(f["take"]+".mp4")
            if sha(film)!=f["digest"]:raise Problem("Motion film receipt mismatch.")
        if bool(performance.get('imperfection'))!=('swing' in report['affected_animations']):
            raise Problem('Hammer grade changed during export.')
        self.update("ready",self.name+" is ready",1.,result=manifest["sha256"],portrait=sha(portrait),
                    grade=report['grade'],affected_animations=report['affected_animations'])

    def fit_before_cameras(self):
        import recovery
        recovery.resume_archive(self)
        while True:
            self.model()
            # A flexible crab may have a different number of walking
            # legs than the concept suggested. Resumed jobs need the
            # measured layout too, including any camera retraining.
            if self.kind=='crawler':
                fitted=read(self.bind/'rig.json')['spec']
                self.family=family(fitted)
                self.summary['walking_legs']=2*fitted['pairs']
            try:return self.face(allow_repair=True)
            except recovery.Resculpt:
                recovery.retire(self)
                self.update("rig","Trying another sculpt for clearer eyes",.17)

    def final_stage(self,resources):
        # The launcher's per-job run.lock stays held through export. Only the
        # shared GPU and priority reservations can pass to another lane. A
        # private study or standalone artist can keep the original policy.
        self.resume_surface=True
        if os.environ.get('NIGHT_CPU_FINISH')!='1':
            self.finish()
            return
        if self.camera is not None:raise RuntimeError("Camera still owns the render device")
        resources.close()
        self.guard=None
        name="CUDA_VISIBLE_DEVICES"
        previous=((os.environ,os.environ.get(name)),(ENV,ENV.get(name)))
        try:
            os.environ[name]=ENV[name]="-1"
            self.finish()
        finally:
            for target,value in previous:
                if value is None:target.pop(name,None)
                else:target[name]=value

    def run(self):
        self.free_worker=os.environ.get('NIGHT_FREE_WORKER')=='1' and not self.camera_pool
        rapid_worker=os.environ.get("NIGHT_RAPID")=="1"
        if rapid_worker and os.environ.get("NIGHT_FREE_WORKER")=="1":
            raise RuntimeError("Incompatible studio roles")
        self.update("queue","Preparing the rapid studio" if rapid_worker else "Waiting for Sabin",.001)
        # The paid artist is hosted. Start it as soon as the lease is
        # claimed, before requesting the GPU or interrupting the free job.
        if rapid_worker:
            if shutil.disk_usage(FOLDER).free<22*(1<<30):raise InterruptedError("Studio space")
            self.design()
            if not Path("binding.json").is_file():
                self.update('mesh','Sketch ready · Preparing the 3D model',.08)
        with contextlib.ExitStack() as work:
            if rapid_worker and os.environ.get('NIGHT_SHARED_GPU')=='1':
                gate=work.enter_context((courier.WORK/"rapid.lock").open("a"))
                fcntl.flock(gate,fcntl.LOCK_EX)
            guard=work.enter_context((courier.WORK/"production.lock").open("a"))
            fcntl.flock(guard,fcntl.LOCK_EX)
            self.guard=guard
            self.yield_priority()
            if shutil.disk_usage(FOLDER).free<22*(1<<30):
                # Capacity can change while waiting on the shared GPU. Let the
                # outbound poller hold the lease and resume when space returns.
                if self.free_worker or rapid_worker:raise InterruptedError("Studio space")
                raise Problem("The studio needs more space for this character.")
            if not rapid_worker:self.design()
            self.yield_priority()
            intervention=getattr(self,'intervention','')
            if intervention:
                import repair_tools
                repair_tools.alternatives(sys.modules[__name__],self,intervention)
                repair_tools.extra_swing(sys.modules[__name__],self,intervention)
            if checkpoint.complete(self):
                # Re-run the full quality gate on re-entry. No new cameras
                # or model calls are needed to finish a verified rehearsal.
                self.final_stage(work)
                return
            if Path('motion-reuse.json').exists():
                raise ValueError("Retry does not match the preserved motion")
            if getattr(self,'grade_review',False):
                self.review_recordings()
                self.final_stage(work)
                return
            closeups=self.fit_before_cameras()
            self.yield_priority()
            if not Path("fitting.pnf").exists():
                try:run(PY,HERE/"fitting.py",self.bind)
                except subprocess.CalledProcessError:
                    print("3D preview unavailable, keeping the fitted portrait",flush=True)
            self.shot_count=len(direct.ACTIONS)+1+len(stunts.TAKES)+len(closeups)
            self.summary["planned"]=self.shot_count
            if self.camera_pool is None and os.environ.get('NIGHT_CAMERA_LOCAL_STUDY')=='1':
                from film_pool import private_study
                self.camera_pool=private_study(self.key,guard)
            if getattr(self.camera_pool,'distributed',False):
                # Only off-host H3 cameras can safely start before the
                # reader finishes training on the newly bound actor.
                self.film(closeups,train=self.teach)
            else:
                self.teach()
                self.yield_priority()
                self.film(closeups)
            checkpoint.remember(self)
            if self.free_worker or rapid_worker:
                self.final_stage(work)
                return
        self.finish()

def main():
    os.umask(0o077)
    if len(sys.argv)!=2:raise SystemExit("Start via courier.py")
    lock=int(sys.argv[1])
    if not os.path.samestat(os.fstat(lock),Path("run.lock").stat()):raise SystemExit("Missing production lock")
    request=courier.spec(read(Path("request.json")))
    if FOLDER!=courier.WORK/request["id"]:raise SystemExit("Unexpected job directory")
    rapid=os.environ.get("NIGHT_RAPID")=="1"
    if rapid:
        # Only the signed worker selects a remote camera. Neither a prompt
        # nor the rig file can opt into metered submissions.
        sys.modules.setdefault("produce",sys.modules[__name__])
        from rapid import Rapid
    else:Rapid=None
    if rapid or os.environ.get('NIGHT_FREE_WORKER')=='1':
        # A failure from either hosted lane must survive the repair loop.
        # A stopped or malformed planner can never fall through to the
        # standalone development path below.
        import repair_loop
        sys.exit(repair_loop.run(lambda:(Rapid or Production)(request),problem=Problem,env=ENV))
    job=Production(request)
    try:
        if not rapid and os.environ.get('NIGHT_CAMERA_STATIONS'):
            # Only a trusted operator can opt into off-host filming. Count
            # time spent waiting for the GPU lock against the same budget.
            from film_pool import configured
            age=max(0.,time.time()-Path('request.json').stat().st_mtime)
            job.camera_pool=configured(job.key,admitted=time.monotonic()-age)
        job.run()
    except (InterruptedError,KeyboardInterrupt):
        job.update("queue","Resuming from the last saved step",job.summary.get("fraction",0))
        sys.exit(75)
    except Exception as exc:
        traceback.print_exc()
        label=job.summary.get("stage","setup")
        message=str(exc) if isinstance(exc,Problem) else f"Sabin stopped during {label}. Job saved for inspection."
        # Keep the stage and a bounded category through source retirement.
        # Never forward exception text, player prompts or filenames to the site.
        code=exc.code if isinstance(exc,Problem) else ''
        if isinstance(exc,subprocess.CalledProcessError) and isinstance(exc.cmd,(list,tuple)):
            # Subprocess arguments may include player data. Record just a
            # known script, never a full command or path.
            known=('artist','anatomy','fitcheck','facemarks','undercoat','stitch','tufts','camera',
                   'stream_solve','hammer_review','mallet','stuntfit','stretch','inspect_motion',
                   'envelope','test_touch','portraits','export','actionface','blinkjudge','liveface')
            for arg in exc.cmd[1:4]:
                if isinstance(arg,(str,Path)) and Path(arg).name in {k+'.py' for k in known}:
                    job.summary['failed_tool']=Path(arg).stem
                    break
        job.update("failed",message,job.summary.get("fraction",0),failed_step=label,failure=code)
        sys.exit(1)

if __name__=="__main__":main()
