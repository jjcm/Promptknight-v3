"""Stage two-view action films in a private, resumable Sabin lighting study."""
from pathlib import Path
import json,shutil,subprocess,os,sys,hashlib

def cast():
    root=Path(__file__).resolve().parents[2]
    order='sol sumi dash kiko kite guest_viper guest_cabinet guest_scarab'.split()
    p=root/'Proof/Validation/Mallet'
    for name in order+sorted(i.stem for i in p.glob('*.json') if i.stem not in order):
        spec=json.loads((p/(name+'.json')).read_text())
        stamp=hashlib.sha256((root/'Content/Wardrobe'/(name+'.pns')).read_bytes()).hexdigest()
        print(name,spec['role'],spec['rig'],stamp)

def prepare():
    import stunts,readers
    cues=[]
    for line in Path('roles.txt').read_text().splitlines():
        name,role,kind,stamp=line.split()
        origin=Path('../../jobs')/role if role.startswith('p') and len(role)==33 else Path('../../cast01')
        cfg=Path('assets')/role/'creature.json'
        body=json.loads((origin/cfg).read_text())
        binding=Path(body['bind'])/'rig.json'
        rig=json.loads((origin/binding).read_text())
        assert kind==rig['spec']['rig'] and not binding.is_absolute() and '..' not in binding.parts and binding.parts[0]=='Binds'
        reader=origin/'Readers'/(readers.family(rig['spec'])+'.pt')
        assert reader.is_file(),reader
        for item in (cfg,binding,Path('runs')/role/'ref/ref.png'):
            item.parent.mkdir(exist_ok=True,parents=True)
            if item.exists():
                if item.read_bytes()!=(origin/item).read_bytes():raise ValueError('Source changed '+str(item))
            else:shutil.copyfile(origin/item,item)
        views=stunts.prepare(role)
        cues.extend(str(v) for v in views if not (v.parent.parent/'films'/(v.stem+'.mp4')).exists())
        (cfg.parent/'reader').write_text(str(reader))
    for i in range(0,len(cues),24):
        Path('reel%02d.list'%(i//24)).write_text('\n'.join(cues[i:i+24])+'\n')
    print(len(cues),'takes left')

def read():
    import stunts,process
    tools=Path(os.environ['FORGE'])
    for line in Path('roles.txt').read_text().splitlines():
        name,role,kind,stamp=line.split()
        if len(sys.argv)>2 and name not in sys.argv[2:]:continue
        src=Path('runs')/role
        reader=Path('assets')/role/'reader'
        if any(not (src/'films'/(n+'.mp4')).exists() for n in stunts.TAKES):continue
        if all((src/'clips'/n/'det.npz').is_file() for n in stunts.TAKES):continue
        if process.free_vram()<18432:raise RuntimeError('Reader requires 18GiB free')
        print('Reading',name,flush=True)
        env=dict(process.ENV,PYTHONPATH=str(process.CAP))
        subprocess.run([process.AM,'-u',tools/'track.py',role,'--actions',*stunts.TAKES,
                        '--reader',reader.read_text(),'--overlay'],check=True,env=env)

def install():
    from struct import unpack_from
    root=Path(__file__).resolve().parents[2]
    cast=root/'Content/Wardrobe'
    target=cast/'Travel'
    target.mkdir(exist_ok=True)
    receipt=root/'Proof/Validation/Travel'
    receipt.mkdir(exist_ok=True,parents=True)
    stamp={name:bytes.fromhex(key.split('-')[-1])for name,key,*_
        in (line.split(',')for line in (cast/'Exposure.pnt').read_text().splitlines())}
    source=Path(sys.argv[2])/'Stunts'
    def digest(p):return hashlib.sha256(p.read_bytes()).hexdigest()
    count=0
    for p in sorted(source.glob('*.pnv')):
        role=p.stem
        record=json.loads(p.with_suffix('.json').read_text())
        assert record['skin']==role and role in stamp and len(stamp[role])==32
        assert digest(cast/(role+'.pns'))==record['source'] and digest(p)==record['sha256']
        assert record['role']==json.loads((root/'Proof/Validation/Mallet'/(role+'.json')).read_text())['role']
        assert set(record['takes'])=={'steer','clamber','skid'}
        assert all(q['frames']==124 and q['maxStep']<=.32 and q['energy']>.014 and q['support']>.175 for q in record['takes'].values()),role
        raw=p.read_bytes()
        tag,joints,n=unpack_from('<4sii',raw)
        assert tag==b'MOV1' and 1<=joints<257 and n==61 and len(raw)==record['bytes']
        out=target/p.name
        out.write_bytes(b'DRV1'+stamp[role]+raw)
        record['installed']=digest(out)
        (receipt/(role+'.json')).write_text(json.dumps(record,indent=2)+'\n')
        count+=1
    print(count,'performers',3*count,'takes installed')

if __name__=='__main__':
    {'cast':cast,'prepare':prepare,'read':read,'install':install}[sys.argv[1]]()
