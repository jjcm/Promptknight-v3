"""Exercise the finite capture protocol with CPU stand-ins and real OS pipes."""
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from h3session import Camera, checked


class Stage(unittest.TestCase):
    def setUp(self):
        temp=tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.addCleanup(os.chdir,Path.cwd())
        os.chdir(temp.name)
        self.cues=Path("runs/pet/cues")
        self.cues.mkdir(parents=True)
        self.listfile=Path("todo.list")
        self.worker=Path("test.py").absolute()
        root=Path(__file__).resolve().parent
        self.worker.write_text(f"""import sys
sys.path.insert(0,{str(root)!r})
from h3session import shoot
from pathlib import Path
shoot(int(sys.argv[1]),Path('film.py').absolute())
""")
        Path("film.py").write_text("""import sys,os
from pathlib import Path
from types import SimpleNamespace
torch=SimpleNamespace(cuda=SimpleNamespace(empty_cache=lambda:None))
assert os.environ["H3_STEPS"]=="4"
with open("cold","a") as f:f.write(str(os.getpid())+"\\n")
def render(path):
    if path.stem=="fail":raise ValueError("Fail this shot")
    with open("calls","a") as f:f.write(path.stem+"\\n")
for p in sys.argv[1:]:render(Path(p))
""")
        self.camera=Camera(os.environ,interpreter=sys.executable,program=self.worker)
        self.addCleanup(self.camera.release)

    def take(self,*clips):
        cues=[]
        for clip in clips:
            path=self.cues/(clip+".json")
            path.write_text(json.dumps(dict(role="pet",name=clip)))
            cues.append(str(path))
        self.listfile.write_text("\n".join(cues)+"\n")
        self.camera.film(self.listfile)

    def test_repeat(self):
        self.assertFalse(self.camera.prepare(lambda:90000))
        self.take("idle","carry_smg","win")
        self.assertTrue(self.camera.prepare(lambda:24000))
        self.take("carry_smg_v21")
        self.take("carry_smg_v22","watch")
        worker=self.camera.worker
        self.camera.release()
        self.assertEqual(worker.returncode,0)
        self.assertEqual(len(Path("cold").read_text().split()),1)
        self.assertEqual(Path("calls").read_text().split(),"idle carry_smg win carry_smg_v21 carry_smg_v22 watch".split())

    def test_reclaim(self):
        self.take("walk")
        worker=self.camera.worker
        self.assertFalse(self.camera.prepare(lambda:12500))
        self.assertEqual(worker.returncode,0)
        self.take("run")
        self.assertEqual(len(Path("cold").read_text().split()),2)

    def test_crash(self):
        self.take("walk")
        with self.assertRaises(RuntimeError):
            self.take("fail")
        self.camera.release()
        self.take("run")
        self.assertEqual(Path("calls").read_text().split(),["walk","run"])

    def test_bad(self):
        cue=self.cues/"run.json"
        cue.write_text(json.dumps(dict(name="../run",role="pet")))
        for item in [[],[str(cue)],["../out"],["runs/pet/films/no.mov"]]:
            with self.assertRaises(ValueError):
                checked(item)
        self.assertFalse(self.camera.live())


if __name__=="__main__":unittest.main()
