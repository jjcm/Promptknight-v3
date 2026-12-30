"""Install the operator-selected Azure repair connection outside any game or job folder."""
from pathlib import Path
import argparse,json,os,sys,tempfile
from workers import ROOT,ssh,upload,env

sys.path.insert(0,str(ROOT/'Tools'/'Forge'))
import astra_repair


def install():
    data=env(Path.home()/'.env')
    endpoint=data.get('PK_REPAIR_ENDPOINT',data.get('AZURE_ENDPOINT',''))
    key=data.get('PK_REPAIR_KEY',data.get('AZURE_API_KEY',''))
    with tempfile.TemporaryDirectory() as private:
        path=Path(private)/'repair.json'
        path.write_text(json.dumps(dict(endpoint=endpoint,key=key)))
        astra_repair.credentials(path)
        # Verify the expected deployment before replacing working settings.
        report=dict(stage='finish',category='motion',rig='biped',
                    blockers=[dict(track='aim_rifle',metric='gun_face_cm',value=-9.,limit=-3.)])
        decision=astra_repair.decide([report],['low_hold','forward_hold'],path=path)
        if decision['operation'] not in ('low_hold','forward_hold'):raise ValueError('Invalid repair tool')
        target='.config/promptknight'
        ssh(f'test -d {target}; test ! -L {target}; chmod 700 {target}')
        upload(target+'/azure-repair.json',path.read_bytes())
    print('Azure repair deployment verified. Sabin configuration installed privately.')


if __name__=='__main__':
    os.umask(0o077)
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--install',action='store_true',required=True)
    parser.parse_args()
    install()
