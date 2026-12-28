"""Run bounded alternate takes on Sabin, with the same reader, actor and prop."""
from pathlib import Path
import subprocess,os,json,sys,re,shutil,time,fcntl,argparse
import process,direct
HERE=Path(__file__).resolve().parent
CAST=HERE.parents[1]

def read(path):return json.loads(path.read_text())

def plan(dest,keys,settings):
    root=CAST/'Tests'/dest
    root.mkdir(mode=0o700,exist_ok=True,parents=True)
    for source in ['assets','Binds','Readers']:
        path=root/source
        if not path.exists():path.symlink_to(CAST/source)
        assert path.resolve()==CAST/source
    os.chdir(root)
    todo=[]
    for arg in keys:
        actor,motion=arg.split('/')
        assert re.fullmatch('[a-z0-9_]+',actor) and motion in direct.ACTIONS
        cfg=read(Path('assets')/actor/'creature.json')
        obj=read(Path(cfg['bind'])/'rig.json')
        old=CAST/'runs'/actor
        folder=Path("runs")/actor
        (folder/"cues").mkdir(parents=True,exist_ok=True)
        if not (folder/"ref").exists():shutil.copytree(old/"ref",folder/"ref")
        for number in settings:
            take=direct.cue(actor,obj,motion,number)
            path=folder/'cues'/(take['name']+'.json')
            base=read(old/'cues'/(motion+'.json'))
            assert take['ref']==base['ref'] and take['seed']!=base['seed']
            if path.exists():assert take==read(path)
            else:path.write_text(json.dumps(take,indent=2))
            todo.append(path)
    menu=Path('takes.list')
    menu.write_text(''.join(str(k)+'\n' for k in todo))
    return menu,todo

def shoot(name,sources,versions,submit):
    assert re.fullmatch('[a-zA-Z0-9_]{3,36}',name)
    menu,takes=plan(name,sources,versions)
    if not submit:return
    print(len(takes),'planned for',name,flush=True)
    with (CAST.parent/'jobs/production.lock').open('a') as lease:
        fcntl.flock(lease,fcntl.LOCK_EX)
        pending=[p for p in takes if not process.ready(p)]
        if pending:
            while process.free_vram()<71000:time.sleep(18)
            short=Path('pending.list')
            short.write_text(''.join(str(k)+'\n' for k in pending))
            with Path('film.log').open('ab') as out:
                subprocess.run(['bash',HERE/'film.sh',short],check=True,stdout=out,stderr=out)
        assert all(process.ready(f) for f in takes)
        with Path('solve.log').open('ab') as out:
            subprocess.run([process.PY,HERE/'process.py',menu,'--batch','36','--steps','470','--overlay'],check=True,stdout=out,stderr=out)
    print(len(takes),'ready',flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('name')
    p.add_argument('sources',nargs='+')
    p.add_argument('--versions',nargs='+',type=int,default=[11,12])
    p.add_argument('--shoot',action='store_true')
    q=p.parse_args()
    shoot(q.name,q.sources,q.versions,q.shoot)
