"""Offline replay of the rapid lane from an archived TRELLIS.2 result.

Run from a fresh, private studies subdirectory on Sabin. Set PYTHONPATH to the
versioned Forge folder. No operator credentials or camera network calls.
"""
from pathlib import Path
import argparse,os,shutil,time
import courier,filmwire,footage,produce,rapid

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("--short",action="store_true",help="Try the existing experimental six-leg reader schedule in this study only")
parser.add_argument("--strict",action="store_true",help="Check reproducible CUDA reader fitting on this machine")
args=parser.parse_args()
if args.short:
    import reader_plan
    reference=reader_plan.choose
    def schedule(family,mode="reference",*a,**kw):
        if mode=="auto":
            assert family=="legs6"
            return reference(family,"short",*a,**kw)
        return reference(family,mode,*a,**kw)
    reader_plan.choose=schedule
if args.short or args.strict:
    # Training is a separate interpreter. Pin the experimental policy
    # there as well and keep the standard fallback after a rejected fit.
    run_command=produce.run
    def run_with_policy(*command,**options):
        if (produce.HERE/"adapt.py") in command:
            if args.short and command[-2:]==("--policy","auto"):
                command=(*command[:-1],"short")
            if args.strict:
                i=command.index(produce.HERE/"adapt.py")
                program=study/"adapt.py"
                if not program.exists():program=produce.HERE/"adapt.py"
                env=options.get("env") or {}
                options['env']=dict(env,CUBLAS_WORKSPACE_CONFIG=":4096:8",
                    PYTHONPATH=os.pathsep.join([str(produce.HERE),env["PYTHONPATH"]]))
                command=(*command[:i],program,*command[i+1:],"--strict")
        if args.strict and "mocap.train" in command:
            raise RuntimeError("Strict fit failed, do not start a new training run in its place")
        return run_command(*command,**options)
    produce.run=run_with_policy

key="ped90af7be603d4c8a2ed2bbbb12f6411"
src=courier.WORK/key
study=Path.cwd()
assert study.parent==courier.WORK.parent/'studies' and study.name.startswith('rehearsal')
assert not os.environ.get("NIGHT_FAL_OPERATOR") and not os.environ.get("FAL_KEY")
assert courier.read(src/"state.json")["stage"]=="ready"
os.umask(0o077)
for file in ("request.json","choices.json","spec.json","build-0.json"):
    dest=study/file
    if not dest.exists():shutil.copy2(src/file,dest)
    assert produce.sha(dest)==produce.sha(src/file)
if not Path("Concepts").exists():shutil.copytree(src/"Concepts","Concepts")
class Replay(rapid.Rapid):
    def sculpt(self,index,seed,attempt):
        # Read an existing recipe. No new artist, sculpt or paid camera job.
        assert attempt==0
        info=courier.read(Path("build-0.json"))
        root=Path.home()/"demoBuild/sabin-assets"/info["id"]
        return root,produce.validate_sculpt(root,self.key)
    def submit(self,sources,poll=None):
        assert not os.environ.get("NIGHT_FAL_OPERATOR")
        paths=footage.unique([Path(p) for p in sources])
        entries={}
        for c in paths:
            plate=c.parent.parent/'ref'/footage.take_name(c)['ref']
            entries[c.stem]=dict(cue=footage.digest(c),reference=footage.digest(plate))
        original=next((d for d in (src/"clips-480",src/"retake1")
            if courier.read(d/"plan.json")["planned"]==entries),None)
        if original is None:
            raise RuntimeError("No matching recorded batch for "+str(list(entries)))
        wave=self.root/filmwire.digest(filmwire.pack(entries))[:20]
        wave.mkdir(exist_ok=True)
        for name in ("raw","queue","submission.json"):
            if not (wave/name).exists():(wave/name).symlink_to(original/name)
        started=time.monotonic()
        super().submit(paths,poll)
        print("Replayed",len(paths),"verified camera receipts in",round(time.monotonic()-started,2),"s",flush=True)

request=courier.spec(courier.read(Path("request.json")))
assert request["id"]==key
job=Replay(request)
started=time.monotonic()
job.run()
assert job.state.is_file() and courier.read(job.state)["stage"]=="ready"
print("Completed rehearsal",round(time.monotonic()-started,2),job.shot_count)
