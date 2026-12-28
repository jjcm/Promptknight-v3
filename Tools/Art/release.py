"""Check a Sabin edition in two independent readers, then install its assets.

Only measurements produced by the current run are accepted. The imported
GLB and PNS file are siblings. A new house ID changes only the key in the
PNS header. Saved player requests and shelves are never touched.
"""
import argparse,hashlib,json,os,re,shutil,subprocess,sys,tempfile
from pathlib import Path
from measure import ROOT,ART,PROOF,REPORTS,digest
import samples

def check(ok,message):
    if not ok:raise ValueError(message)

def read(path):
    return json.loads(path.read_text())

def put(src,dst):
    dst.parent.mkdir(exist_ok=True,parents=True)
    with tempfile.NamedTemporaryFile(dir=dst.parent,delete=False) as f:
        with src.open('rb') as g:shutil.copyfileobj(g,f)
        shutil.copymode(src,f.name)
    Path(f.name).replace(dst)

def fetch(root,edition,actor,host,studio='cast01'):
    dest=root/actor
    dest.mkdir(parents=True,exist_ok=True)
    check(re.fullmatch(r'[a-z0-9_-]{1,42}',studio),'Unknown studio')
    remote='demoBuild/prompts-night/'+studio+'/Tests/Editions/'+edition+'/'+actor+'/'
    allow=['/Export/***','/Portraits/***','/Binds/','/Binds/*/','/Binds/*/*/',
           '/Binds/*/*/rig.json','/Binds/*/*/landmarks.jpg','/Binds/*/*/posture.jpg','/*.json']
    subprocess.run(['rsync','-art','--checksum',*['--include='+p for p in allow],'--exclude=*',
                    host+':'+remote,dest],check=True)
    return dest

def source(dest):
    sets=list((dest/'Export').glob('*.pns'))
    check(len(sets)==1,'Expected one skin at '+str(dest))
    key=sets[0].stem
    check(re.fullmatch('[a-z0-9_]{2,56}',key),'Bad key')
    f=lambda ext:dest/'Export'/(key+'.'+ext)
    source=read(f('sources.json'))
    info=read(f('json'))
    check(info['id']==key==source['key'] and not info['fallback'],'Unexpected dependency for '+key)
    check(info['sha256']==source['bundle_sha256']==digest(f('pns')),'Content mismatch '+key)
    check(source['takes']==36 and source['tracks']==51 and len({v['film'] for v in source['films'].values()})==36,'Missing videos '+key)
    check(len(set(info['tracks'])&set(source['library'])&set(read(f('motion.json'))))==51,'Missing solve '+key)
    check(read(f('surface.json'))['accepted'],'Rejected rig '+key)
    check((dest/'Portraits'/(key+'.png')).is_file(),'Missing portrait '+key)
    check(f('glb').stat().st_size>128000,'Missing glTF '+key)
    orig=read(dest/'working.json')
    check(source['films']==orig['films'] and source['library']==orig['library'],'Changed reference takes '+key)
    print(key,info['title'],info['bones'],'joints',len(source.get('face',{}).get('cameras',{})),'portrait takes',info['sha256'][:12],flush=True)
    return key,info['sha256']

def test(root,items):
    paths=[str(dest/'Export'/(key+'.glb')) for dest,key,sha in items]
    hist={}
    executable=os.environ.get('NIGHT_BLENDER','/Applications/Blender.app/Contents/MacOS/Blender')
    for path,cmd in [('GLB',['node','Tools/validate-rigs.cjs']),('Blender',[executable,'--factory-startup','-b','-t','3','-noaudio','--python-exit-code','1','--python','Tools/verify-rigs.py','--'])]:
        out=root/path
        out.mkdir(parents=True,exist_ok=True)
        subprocess.run(cmd+paths,check=True,cwd=ROOT,env=dict(os.environ,NIGHT_RIG_REPORT=str(out)))
        for dest,key,sha in items:
            result=read(out/(key+'.json'))
            if path=='GLB':
                check(not(result['issues']['numWarnings'] or result['issues']['numErrors']),'Validator issues '+key)
            else:
                check(len(result['tracks'])==51,'Blender replay '+key)
                check(max(max(t['joint_error_cm'],t['muzzle_error_cm']) for t in result['tracks'].values())<.034,'FK mismatch '+key)
                check(len(result['mechanisms']['tracks'])==10 and result['mechanisms']['maximum_error_cm']<.008,'Mechanism '+key)
                check(result.get('facial',{}).get('maximum_normalized_error',0.)<.0023,'Gaze '+key)
            hist[key,path]=digest(out/(key+'.json'))
    for dest,key,sha in items:
        log=dict(actor=dest.name,key=key,pns=sha,glb=digest(dest/'Export'/(key+'.glb')),
                 GLB=hist[key,'GLB'],Blender=hist[key,'Blender'])
        (dest/'validated.json').write_text(json.dumps(log,indent=2)+'\n')

def release(root,dest,key,sha,new_form=None):
    f=lambda ext:dest/'Export'/(key+'.'+ext)
    verify=read(dest/'validated.json')
    check(verify['actor']==dest.name and key==verify['key'] and verify['pns']==sha and verify['glb']==digest(f('glb')),'Unverified '+key)
    for folder in ('GLB','Blender'):
        file=root/folder/(key+'.json')
        check(verify[folder]==digest(file),'Report changed')
        put(file,REPORTS/folder/file.name)
    archive=REPORTS/'Performances'
    source=read(f('sources.json'))
    live=re.fullmatch('p[a-f0-9]{32}',key)
    if live:
        label=dest.name.removeprefix('guest_')
        ledger=REPORTS/'Live'/label
        check((ledger/'bundle.json').is_file() and read(ledger/'bundle.json')['id']==key,'Use samples.py for first registration')
        record=next((s.split('\t') for s in (ROOT/'Content/Wardrobe/Samples.pnt').read_text().splitlines() if s.startswith('guest_'+label+'\t')),None)
        if record is None and new_form:
            check(re.fullmatch(r'[a-z0-9_]{2,23}',label) and re.fullmatch(r'[a-zA-Z0-9 -]{1,27}',new_form),'Invalid new sample')
            check(read(ledger/'sources.json')['films']==source['films'],'The trial takes changed')
            record=['guest_'+label,read(f('json'))['title'],new_form,read(ledger/'spec.json')['original']]
        check(record is not None and len(record)==4,'No existing house record')
        for ext in ['pns','glb']:put(f(ext),ART/'Live'/f(ext).name)
        for x in (dest/'Export').glob('*.json'):
            put(x,ledger/('bundle.json' if x==f('json') else x.name.removeprefix(key+'.')))
        put(dest/'Portraits'/(key+'.png'),ledger/'portrait.png')
        put(dest/'Binds/Local'/key/'rig.json',ledger/'rig.json')
        if f('felt.json').exists():
            for stale in ('undercoat.json','patches.json','stitch.json'):
                (ledger/stale).unlink(missing_ok=True)
        samples.add(label,record[2],record[3])
        house='guest_'+label
    else:
        house=key
        check(dest.name==key,'Unknown actor')
        put(f('glb'),ART/'Rigs'/f('glb').name)
        put(f('pns'),ROOT/'Content/Wardrobe'/f('pns').name)
        put(dest/'Portraits'/(key+'.png'),ROOT/'Content/Ink'/(key+'.png'))
        for folder,ext in [('Bundles','json'),('Clips','sources.json'),('Surface','surface.json'),('Motion','motion.json'),('Grips','grips.json')]:
            if f(ext).exists():put(f(ext),REPORTS/folder/(key+'.json'))
        put(f('bounds.json'),REPORTS/'Bounds'/f('bounds.json').name)
    if f('felt.json').exists():
        for stale in ('undercoat.json','patches.json','stitch.json'):(archive/house/stale).unlink(missing_ok=True)
    for x in ('expression','facial','socket','shutter','performance','patches','secondary','digits','roll','undercoat','felt','coupling','heel','tension'):
        if f(x+'.json').is_file():put(f(x+'.json'),archive/house/(x+'.json'))
    status=dict(skin=house,source=key,bundle=sha,installed=digest(ROOT/'Content/Wardrobe'/(house+'.pns')),
                glb=verify['glb'],body=len(source['films']),face=len(source.get('face',{}).get('cameras',{})))
    folder=archive/house
    folder.mkdir(parents=True,exist_ok=True)
    (folder/'edition.json').write_text(json.dumps(status,indent=2)+'\n')
    print(house,'installed',status['installed'][:15],flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('edition')
    p.add_argument('actors',nargs='+')
    p.add_argument('--host',default=os.environ.get('SABIN_HOST','sabin'))
    p.add_argument('--studio',default='cast01')
    p.add_argument('--new-form',help='Register a new fit of a verified original trial with this frame description')
    p.add_argument('--step',choices=('fetch','test','stage','install','all'),default='stage')
    cfg=p.parse_args()
    check(re.fullmatch(r'([a-zA-Z0-9][\w.-]*@)?[a-zA-Z0-9][\w.-]*',cfg.host),'Unknown host')
    for part in [cfg.edition,*cfg.actors]:check(re.fullmatch('[a-z0-9_]{1,56}',part),'Invalid ID')
    root=ROOT/'Saved/Editions'/cfg.edition
    items=[]
    for name in cfg.actors:
        dest=root/name
        if cfg.step in ('stage','all','fetch'):dest=fetch(root,cfg.edition,name,cfg.host,cfg.studio)
        items.append((dest,*source(dest)))
    if cfg.step in ('stage','all','test'):test(root,items)
    if cfg.step in ('install','all'):
        for item in items:release(root,*item,new_form=cfg.new_form)
