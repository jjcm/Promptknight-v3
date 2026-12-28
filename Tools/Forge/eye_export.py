from pathlib import Path
import argparse,ocular

if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('roles',nargs='+')
    ap.add_argument('--models',action='store_true')
    opt=ap.parse_args()
    for role in opt.roles:
        folder=Path('Expressions')/role
        result=ocular.packet(folder,opt.models)
        if result:
            (folder/'look.pne').write_bytes(result)
            print(role,len(result),flush=True)
