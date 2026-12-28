"""Run the isolated facial motion studies on Sabin under the same GPU lease."""
import argparse,sys,os,subprocess,fcntl,time
from pathlib import Path
import process

if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('roles',nargs='+')
    ap.add_argument('--list',default='eyes.list')
    ap.add_argument('--alternates',action='store_true')
    ap.add_argument('--acting',action='store_true')
    ap.add_argument('--wide',action='store_true')
    args=ap.parse_args()
    code=Path(__file__).resolve().parent
    root=code.parents[2]
    print("Waiting for the motion stage",flush=True)
    with (root/'jobs/production.lock').open('a') as lease:
        fcntl.flock(lease,fcntl.LOCK_EX)
        if not all((Path('Expressions')/x/'boxes.json').is_file() for x in args.roles):
            raise ValueError('Portrait pass missing')
        if args.acting:
            args.list='acting.list'
            subprocess.run([sys.executable,code/'acting.py',*args.roles],check=True)
        else:
            subprocess.run([sys.executable,code/'facecues.py',*args.roles,'--list',args.list]+
                           (['--alternates'] if args.alternates else [])+(['--wide'] if args.wide else []),check=True)
        out=Path('Expressions')
        sources=[Path(n) for n in (out/args.list).read_text().splitlines() if n]
        if not sources:raise ValueError('No usable eye cameras')
        while process.free_vram()<71000:time.sleep(30)
        with (out/'lenses.log').open('ab') as f:
            subprocess.run(['bash',code/'film.sh',args.list],cwd=out,stdout=f,stderr=f,check=True)
        assert all(process.ready(out/x) for x in sources)
        print('Completed',len(sources),'facial takes',flush=True)
