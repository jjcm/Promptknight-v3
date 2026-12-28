"""Private Sabin playback of a folder from fal_takes. No account credentials.

A fresh body plan and an explicit manifest keep imported and locally filmed
takes separate. Preserve both the original files and normalized inputs. A
failed camera review writes a plan for just its specific required retakes.
"""
from pathlib import Path
import argparse
import fcntl
import json
import os
import time

import footage
from filmwire import require
import h3_finish
import produce
import stream_solve

MODEL = "minimax/h3-max-turbo/image-to-video"
STORE = Path.cwd()
CLOCK = time.monotonic


def write(path, data):
    path.write_text(json.dumps(data, indent=2, allow_nan=False)+"\n")


def receive(cues, source):
    import fal_import
    return fal_import.receive(cues,source,args.simulate_480p)


class Imported(h3_finish.Review):
    wave = 0

    def camera_ready(self, count=None):
        pass  # No local filming, only specifically supplied plates.

    def expose(self, jobs, poll=None):
        self.wave += 1
        wave = STORE/f"wave{self.wave}"
        wave.mkdir(exist_ok=True)
        cues = [Path(s) for s in Path(jobs).read_text().splitlines() if s]
        data = {p.stem:dict(cue=footage.digest(p),
               reference=footage.digest(p.parent.parent/"ref"/footage.take_name(p)["ref"])) for p in cues}
        write(wave/"plan.json",dict(actor=self.key,planned=data,
            body=[p.stem for p in cues if p.parts[1]==self.key],
            portraits=[p.stem for p in cues if p.parts[1]!=self.key]))
        require((wave/"submission.json").exists(), "Needed retakes in "+str(wave)+": "+str(list(data)))
        receive(cues,wave)
        if poll:
            poll()

    def corrections(self,jobs,attempt):
        return produce.Production.corrections(self,jobs,attempt)


def run(key, trial):
    home, data, job, _, _ = h3_finish.prepare(key,trial,streaming=True,review_class=Imported)
    require(Path(os.environ["NIGHT_IMPORTED_PLATES"])==Path.cwd()/"inputs.json", "Check study manifest")
    data.update(steps=None,provider=MODEL)
    actions = [Path("runs")/key/"cues"/(n+".json") for n in data["body"]]
    eyes = [Path("runs")/("eyes_"+key)/"cues"/(n+".json") for n in data["portraits"]]
    stages = {}
    t = CLOCK()
    manifest = receive(actions+eyes, STORE)
    require(all(all(manifest[str(c)][k]==v for k,v in data["planned"][c.stem].items())
                for c in actions+eyes), "Different plan")
    stages["ingest"]=CLOCK()-t
    if args.ingest_only:
        return
    with (home/"jobs/production.lock").open("a") as lease:
        fcntl.flock(lease, fcntl.LOCK_EX | fcntl.LOCK_NB)
        job.gpu(26500)
        t = CLOCK()
        job.acquire(actions,eyes)
        stages["eyes"]=CLOCK()-t
        t = CLOCK()
        produce.run(produce.PY,"-u",produce.HERE/"stream_solve.py","session.list",
                    "--report","solve.json","--streams",str(args.streams),log="solve.log")
        for cue in actions:
            stream_solve.verify(cue,data["reader"],manifest[str(cue)]["movie"])
        stages["track"]=CLOCK()-t
        write(Path("times.json"),stages)
        t = CLOCK()
        job.review_paired()
        produce.run(produce.PY,"-u",produce.HERE/"stuntfit.py",key)
        stages["review"]=CLOCK()-t
        t = CLOCK()
        job.align_face(data["portraits"])
        stages["expressions"]=CLOCK()-t
        t = CLOCK()
        job.finish()
        stages["polishExport"]=CLOCK()-t
    post = h3_finish.summarize(job,data,stages,None,False,False)
    post.update(provider=MODEL, hammer=produce.read(job.runfolder/"hammer.json"),
                selection=produce.read(job.runfolder/"selected.json"), waves=job.wave)
    post.update(simulated480=args.simulate_480p, resolution=produce.read(STORE/"submission.json")["resolution"])
    write(Path("post.json"),post)
    print("Verified", post["bundle"], stages)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("key")
    parser.add_argument("trial")
    parser.add_argument("--ingest-only",action="store_true")
    parser.add_argument("--simulate-480p",action="store_true",help="Replay existing 768p clips with an offline resolution reduction")
    parser.add_argument("--streams",type=int,default=1,choices=[1,2,3,4])
    args=parser.parse_args()
    run(args.key,args.trial)
