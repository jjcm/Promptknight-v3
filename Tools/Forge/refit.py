"""Replay the current Sabin deformation pipeline for a completed test request.

All original cameras, reader weights, source videos, fits and contracts stay
in the capture directory. Create a separate set of exports in a study tree.
"""
from pathlib import Path
import os,sys,re,json,shutil,subprocess,argparse,hashlib

HERE=Path(__file__).resolve().parent
HOME=HERE.parents[2]
PY=Path.home()/"code/TRELLIS.2/.venv/bin/python"
SURFACE=HOME/".surface/bin/python"
os.environ.update(OMP_NUM_THREADS="1",OPENBLAS_NUM_THREADS="1",PYTHONDONTWRITEBYTECODE="1")
def run(script,*args,python=PY):
    subprocess.run([python,"-u",HERE/(script+".py"),*args],check=True)

def refit(key,revision,retarget=False):
    if not re.fullmatch("p[0-9a-f]{32}",key) or not re.fullmatch("[a-z0-9_]{1,40}",revision):
        raise ValueError("Invalid capture or export name")
    base=HOME/"jobs"/key
    original=json.loads((base/"state.json").read_text())
    if original['stage']!='ready':raise ValueError('Complete the original request first')
    study=HOME/"studies"/revision/key
    study.mkdir(mode=0o700,parents=True,exist_ok=True)
    os.chdir(study)
    def copy(sub):
        shutil.copytree(base/sub,study/sub,dirs_exist_ok=True)
    if not (study/"working.json").is_file():
        for sub in ["assets","Art","Binds","Readers","runs/"+key]:copy(sub)
        for item in ["request.json","spec.json","binding.json","timeline.json","choices.json"]:
            shutil.copyfile(base/item,item)
        (study/"working.json").write_text(json.dumps(original,indent=2))
    if json.loads((study/"working.json").read_text())['result']!=original['result']:
        raise RuntimeError("Original capture changed. Choose another destination.")
    run("provenance",key)
    bind=Path('Binds/Local')/key
    import numpy as np
    # Start with a fresh solve only if it keeps the same landmark layout.
    old=json.loads((base/bind/'rig.json').read_text())
    source=bind/'capture.json'
    source.unlink(missing_ok=True)
    for f in ["outer.npz","undercoat.json","coverage.json","coat.jpg","anchors.npz","body.bin","body.version","trim.npy"]:
        (bind/f).unlink(missing_ok=True)
    run("anatomy","Local/"+key)
    new=json.loads((bind/'rig.json').read_text())
    assert old['names']==new['names'] and old['parent']==new['parent']
    if not np.allclose(old['rest'],new['rest'],atol=1e-3):
        assert retarget and old['spec']['rig']==new['spec']['rig']=='biped'
        same=[i for i,k in enumerate(old['names']) if k=='pelvis' or k.startswith(('hip','knee','ankle','toe'))]
        np.testing.assert_allclose(np.array(old['rest'])[same],np.array(new['rest'])[same],atol=1e-3)
        source.write_text(json.dumps(old,indent=2))
        print('Relocating shoulders. Original calibration preserved in',source,flush=True)
    if new['spec']['rig']=='quadruped':
        run("undercoat",bind,"--auto",python=SURFACE)
    if new['spec']['rig']=='biped':
        run("tufts","--bind",bind,python=SURFACE)
    run("stitch","--bind",bind,python=SURFACE)
    run("fitcheck",key)
    run("cut",key,"--force")
    run("stretch",key,"--write")
    run("cut",key,"--force")
    run("fitcheck",key)
    run("inspect_motion",key)
    if new['spec']['rig'] in ('biped','radial'):
        run("test_touch",key)
    run("envelope",key)
    run("portraits",key)
    run("export",key,"--glb")
    out=Path("Export")
    shutil.copyfile(Path("runs")/key/"cut_audit.json",out/(key+".motion.json"))
    shutil.copyfile(bind/"fitcheck.json",out/(key+".surface.json"))
    if (Path("runs")/key/"cut_grips.json").exists():
        shutil.copyfile(Path("runs")/key/"cut_grips.json",out/(key+".grips.json"))
    src=json.loads((base/"Export"/(key+".sources.json")).read_text())
    now=json.loads((out/(key+".sources.json")).read_text())
    assert src["films"]==now["films"] and set(src["library"])==set(now["library"])
    if not retarget:assert src["library"]==now["library"]
    else:
        delta=np.array(new['rest'])-np.array(old['rest'])
        report=dict(raw_sha256=original['result'],actor=key,
                    old_rest=old['rest'],new_rest=new['rest'],bones=old['names'],
                    adjusted_cm={k:float(np.linalg.norm(d)) for k,d in zip(old['names'],delta) if np.linalg.norm(d)>.001},
                    films_identical=True,readers_identical=True,
                    solver='Segment direction transfer, rigid arm projection and contact pass')
        (out/(key+'.retarget.json')).write_text(json.dumps(report,indent=2))
    print("Verified",key,len(now["films"]),"original takes.",now['bundle_sha256'],flush=True)

if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('key')
    ap.add_argument('name')
    ap.add_argument('--retarget',action='store_true')
    a=ap.parse_args()
    refit(a.key,a.name,a.retarget)
