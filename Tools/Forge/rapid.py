"""The metered camera for ready-to-run jobs. Caller owns the existing GPU + job leases.

An initial wave includes both views of each move and all portrait shots. Retakes
are separate waves. A partial receipt can be collected again but never re-sent.
Artist references and account data stay out of the camera request.
"""
from functools import partial
from pathlib import Path
import os
from types import SimpleNamespace
import filmwire,footage,produce,production_clock
from produce import HERE,PY,run,read,save,Problem
from filmwire import require
import fal_import


def action_readers(key,features,*,lanes=2):
    """Measure lids and facial controls on the same committed action films."""
    if lanes not in (1,2,3):raise ValueError('Unsupported portrait split')
    actions=produce.FACIAL_ACTIONS
    if len(actions)!=len(set(actions)) or len(actions)<lanes:
        raise ValueError('Each facial action must have one writer')
    tasks={}
    cpu=dict(CUDA_VISIBLE_DEVICES='-1',OPENCV_FOR_THREADS_NUM='1',OPENCV_FFMPEG_THREADS='1')
    for i in range(lanes):
        shots=actions[i::lanes]
        tasks['eyes'+str(i)]=partial(run,PY,'-u',HERE/'actionface.py',key,'--clips',*shots,env=cpu)
        if features:
            tasks['features'+str(i)]=partial(run,PY,'-u',HERE/'liveface.py',key,'--shots',*shots,env=cpu)
    production_clock.parallel('actions',tasks,limit=4)


class Rapid(produce.Production):
    distributed=True
    def __init__(self,request):
        super().__init__(request)
        self.camera_pool=self
        self.manifest=Path.cwd()/"imported.json"
        os.environ['NIGHT_IMPORTED_PLATES']=produce.ENV['NIGHT_IMPORTED_PLATES']=str(self.manifest)
        self.root=Path("Fal")
        self.root.mkdir(mode=0o700,exist_ok=True)
        self.summary["camera"]="fal H3 Max Turbo 480p"
        self.summary["artist"]="fal Ideogram 4.6"

    def draw(self,folder,profile):
        # No GPU admission and no local artist fallback, including retakes.
        if os.environ.get("NIGHT_FAL_OPERATOR")!="worker" or os.environ.get('NIGHT_RAPID')!='1':
            raise Problem('Hosted sketch is unavailable')
        self.update("concept","Refining the sketch on fal" if profile else "Creating the sketch on fal",.012)
        run(produce.IDEA,"-u",HERE/"artist.py",cwd=folder,env={'NIGHT_FIT_VIEW':profile,'CUDA_VISIBLE_DEVICES':'-1',
                                                              'NIGHT_RAPID':'1','NIGHT_FAL_OPERATOR':'worker'})

    def camera_ready(self,count=None):
        pass

    def pending(self,cues):
        # Normalization publishes one manifest atomically after *every*
        # movie in the reserved wave verifies. Recover a crash before that
        # rename from the saved provider queue, never from new submissions.
        known=read(self.manifest) if self.manifest.exists() else {}
        pending=[]
        for c in cues:
            if str(c) in known:
                require(footage.delivered(c),'Missing committed footage')
                continue
            target=c.parent.parent/'films'/(c.stem+'.mp4')
            for partial in (target,target.with_suffix('.json')):
                if partial.is_file():partial.replace(partial.with_name(partial.name+'.interrupted'))
            pending.append(c)
        return pending

    def submit(self,sources,poll=None):
        paths=footage.unique([Path(p) for p in sources])
        entries={}
        for c in paths:
            cue=footage.take_name(c)
            require(cue['role'] in (self.key,'eyes_'+self.key),'Wrong actor')
            plate=c.parent.parent/'ref'/cue['ref']
            filmwire.check(cue,plate.read_bytes())
            require(c.stem not in entries,'Duplicate name')
            entries[c.stem]=dict(cue=footage.digest(c),reference=footage.digest(plate))
        plan=dict(actor=self.key,body=[p.stem for p in paths if p.parts[1]==self.key],
                  portraits=[p.stem for p in paths if p.parts[1]!=self.key],planned=entries)
        wave=self.root/filmwire.digest(filmwire.pack(entries))[:20]
        # The same subject may be resumed after loss of a network connection.
        # Count all reserved waves, even those without a response. Never
        # submit partial duplicates or launch an unbounded set of retakes.
        total=len(entries)
        for prior in self.root.glob("*/plan.json"):
            if prior.parent==wave:continue
            old=read(prior)['planned']
            require(not set(old).intersection(entries),"Ambiguous earlier take, inspect saved receipts.")
            total+=len(old)
        require(0<len(entries)<=48 and total<=60,"Exceeded the rapid video budget")
        wave.mkdir(exist_ok=True)
        if not (wave/"plan.json").exists():save(wave/"plan.json",plan)
        require(read(wave/"plan.json")==plan,'Changed camera manifest')
        if not (wave/"runs").exists():(wave/"runs").symlink_to(Path.cwd()/"runs",target_is_directory=True)
        # A human-operated test can prepare the bundle on the Mac. The
        # production worker receives permission only for a verified paid job.
        if os.environ.get("NIGHT_FAL_OPERATOR")=="worker":
            import fal_takes
            cred=Path.home()/".config/promptknight/fal.key"
            require(cred.is_file() and not cred.is_symlink() and not (cred.stat().st_mode&0o077),"Missing private camera credentials")
            token=cred.read_text().strip()
            require(len(token)>12,"Unavailable rapid camera")
            args=SimpleNamespace(root=wave,submit=not (wave/"queue").exists(),estimate=False,resolution="480P",max_usd=6.21)
            fal_takes.main(args,provider_key=token)
        if not (wave/"submission.json").exists():
            raise Problem("Waiting for camera approval in "+str(wave))
        require(read(wave/"submission.json")["resolution"]=="480P","Different rapid video recipe")
        fal_import.receive(paths,wave)
        if poll:poll()

    def expose(self,jobs,poll=None):
        self.submit([c for c in Path(jobs).read_text().splitlines() if c],poll)

    def align_face(self,expressions):
        if not expressions:return
        # Each per-action optical solve writes its own output. Join every
        # writer before asking the GPU to read the combined blink evidence.
        self.update("track","Matching eye movement to the action",.915,seconds=78)
        action_readers(self.key,len(expressions)>2)
        self.gpu(26500)
        run(produce.IDEA,'-u',HERE/'blinkjudge.py',self.key,'--device','cuda')

    def film(self,expressions=(),*,train=None):
        files=self.body_cues()
        planned=files+list(expressions)
        self.update("video","Sending the paired camera views",.305,films=0)
        if (self.runfolder/"decision.json").exists():self.commit_cameras()
        missing=self.pending(planned)
        # Training and fal are independent. The solver starts only after
        # both the freshly adapted reader and all the reference films exist.
        tasks={}
        if missing:tasks['camera']=partial(self.submit,missing)
        if train:tasks['training']=train
        if tasks:production_clock.parallel('capture',tasks)
        self.update("track","Checking the camera views",.79,films=len(planned))
        self.acquire(files,expressions,defer_faces=True)
        self.gpu(26500)
        self.update("track","Solving the movement in 3D",.794)
        body=partial(run,PY,"-u",HERE/"stream_solve.py","session.list","--report","solve.json","--streams","3",log="solve.log")
        self.portrait_motion(expressions,len(planned),solve_body=body)
        self.update("track","Checking the solved movements",.81)
        self.review_paired()
        run(PY,HERE/"stuntfit.py",self.key)
        self.align_face(expressions)
