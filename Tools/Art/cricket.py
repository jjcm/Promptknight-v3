"""Staged stress test. Stop between the new rig and the metered video shoot."""
from pathlib import Path
import sys,os,fcntl,json
sys.path.insert(0,str(Path(__file__).resolve().parent/'Tools/Forge'))
import produce,courier,direct,stunts
from produce import run,PY,HERE
class Stage(produce.Production):
    def film(self,expressions=(),*,train=None):
        assert train is None
        run(PY,HERE/"direct.py",self.key)
        files=[self.runfolder/"cues"/(f+".json") for f in direct.ACTIONS]
        run(PY,HERE/"mallet.py",self.key)
        files.append(self.runfolder/"cues"/"swing.json")
        files.extend(stunts.prepare(self.key))
        shots={}
        for p in files+list(expressions):
            image=p.parent.parent/'ref'/courier.read(p)['ref']
            shots[p.stem]=dict(cue=produce.sha(p),reference=produce.sha(image))
        assert len(files)==40
        courier.save(Path('plan.json'),dict(actor=self.key,body=[p.stem for p in files],portraits=[p.stem for p in expressions],planned=shots))
    def finish(self):
        self.update("video","Ready for the camera check",.31)
os.umask(0o077)
key="ped90af7be603d4c8a2ed2bbbb12f6411"
work=courier.WORK/key
work.mkdir(exist_ok=True)
os.chdir(work)
req=courier.spec(dict(id=key,rig="crawler",prompt="A lively emerald field cricket, six jointed legs with thick bent jumping hind legs, long black-tipped antennae, shiny dark eyes and tiny ivory freckles. A red silk neckerchief, folded teal wings and brass shell trim. No human arms."))
with Path('run.lock').open('a') as guard:
    fcntl.flock(guard,fcntl.LOCK_EX|fcntl.LOCK_NB)
    file=Path('request.json')
    if file.exists():assert courier.read(file)==req
    else:courier.save(file,req)
    produce.FOLDER=work
    Stage(req).run()
