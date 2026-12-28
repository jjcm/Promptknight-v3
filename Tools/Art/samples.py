"""Release an original Sabin actor as an instant trial with its own house ID.

The archived, private request keeps its original ID. Only the lookup key changes
in the game's copy. Retain the identical vertices, textures and animation data.
"""
from pathlib import Path
import argparse,csv,io,hashlib,json,re,shutil,struct,zlib
from measure import ROOT,ART,PROOF,REPORTS,digest

def prepare(slug):
    """Stage an explicitly selected studio trial from the Sabin receipt directory."""
    assert re.fullmatch("[a-z0-9_]{2,23}",slug)
    trial=ROOT/'Saved/QA/Live'/slug
    source=json.loads((trial/'spec.json').read_text())
    state=json.loads((trial/'state.json').read_text())
    key=source['id']
    assert re.fullmatch('p[0-9a-f]{32}',key)
    assert json.loads((trial/'request.json').read_text())['id']==key
    assert state['stage']=='ready' and state['generator']=='TRELLIS.2'
    assert digest(trial/(key+'.pns'))==state['result']
    assert digest(trial/(key+'.png'))==state['portrait']
    manifest=json.loads((trial/(key+'.json')).read_text())
    assert manifest['sha256']==state['result'] and manifest['id']==key
    dest=REPORTS/'Live'/slug
    dest.mkdir(exist_ok=True,parents=True)
    if (dest/'catalog.json').exists():
        assert json.loads((dest/'catalog.json').read_text())['source']==key
    (ART/'Live').mkdir(exist_ok=True,parents=True)
    for ext in ('.pns','.glb'):
        shutil.copyfile(trial/(key+ext),ART/'Live'/(key+ext))
    # Only studio-selected examples go into the public demo.
    for item in trial.glob('*.json'):
        if item.name in ('request.json','choices.json','rig.json','binding.json','state.json','spec.json','timeline.json'):
            target=item.name
        elif item.name==key+'.json':target='bundle.json'
        elif item.name.startswith(key+'.'):target=item.name[len(key)+1:]
        else:continue
        shutil.copyfile(item,dest/target)
    shutil.copyfile(trial/(key+'.png'),dest/'portrait.png')
    print(key)

def add(slug,kind,description=None):
    assert re.fullmatch("[a-z0-9_]{2,23}",slug)
    root=REPORTS/'Live'/slug
    source=json.loads((root/'bundle.json').read_text())
    key=source['id']
    name='guest_'+slug
    title=source['title']
    assert re.fullmatch('p[0-9a-f]{32}',key)
    form=json.loads((root/'spec.json').read_text())
    assert form['id']==key
    pitch=description or form['original']
    fields=[name,title,kind,pitch]
    assert all('\n' not in q and '\t' not in q and '\r' not in q for q in fields)
    assert len(title)<=24 and len(pitch)<=240 and len(kind)<=27
    assert len(source['tracks'])==51 and not source['fallback']
    origin=ART/'Live'/(key+'.pns')
    assert digest(origin)==source['sha256']
    assert json.loads((root/'surface.json').read_text())['accepted']
    receipts=json.loads((root/'sources.json').read_text())
    assert receipts['takes']==36 and receipts['bundle_sha256']==source['sha256']
    swing=source.get('mallet')
    if swing:
        from night_bundle import bundle
        info={}
        assert bundle(origin,hammer=info)[0]==key
        verified=json.loads((root/'mallet.json').read_text())
        assert verified['final'] and verified['selected']==receipts['mallet']==swing and swing['role']==key
        assert all(swing[k]==info[k] for k in ('anchor','samples','performance'))
        assert info['reps']==len(swing['strikes'])
        assert not (ROOT/'Content/Wardrobe/Swing'/(name+'.pnm')).exists()
    for x in ['Blender','GLB']:assert (REPORTS/x/(key+'.json')).is_file()
    report=json.loads((REPORTS/'GLB'/(key+'.json')).read_text())
    assert report['issues']['numErrors']==0 and report['issues']['numWarnings']==0
    playback=json.loads((REPORTS/'Blender'/(key+'.json')).read_text())['tracks']
    assert len(playback)==51 and all(max(r['joint_error_cm'],r['muzzle_error_cm'])<=.034 for r in playback.values())
    data=origin.read_bytes()
    assert data[:4] in (b'PNS5',b'PNS6',b'PNS7')
    size=lambda n:struct.pack('<I',n)
    raw=zlib.decompress(data[8:])
    old=size(len(key))+key.encode()
    new=size(len(name))+name.encode()
    assert size(len(raw))==data[4:8] and raw.startswith(old)
    fresh=new+raw[len(old):]
    dest=ROOT/'Content/Wardrobe'
    package=dest/(name+'.pns')
    package.write_bytes(data[:4]+size(len(fresh))+zlib.compress(fresh,3))
    assert zlib.decompress(package.read_bytes()[8:])[len(new):]==raw[len(old):]
    shutil.copyfile(root/'portrait.png',ROOT/'Content/Ink'/(name+'.png'))
    library=dest/'Samples.pnt'
    record={}
    if library.exists():
        for line in library.read_text().splitlines():
            if line.strip():record[line.split('\t')[0]]=line
    record[name]='\t'.join(fields)
    library.write_text('\n'.join(record.values())+'\n')
    summary=dict(source=key,bundle=source['sha256'],shipped_as=name,sha256=digest(package),vertices_and_motion_identical=True)
    (root/'catalog.json').write_text(json.dumps(summary,indent=2)+'\n')
    if swing:
        (REPORTS/'Mallet').mkdir(exist_ok=True,parents=True)
        (REPORTS/'Mallet'/(name+'.json')).write_text(json.dumps(swing,indent=2)+'\n')
    archive=REPORTS/'Performances'/name
    archive.mkdir(exist_ok=True,parents=True)
    for field in ('expression','facial','socket','shutter','performance','patches','secondary','digits','roll','undercoat','felt','tension'):
        path=root/(field+'.json')
        target=archive/path.name
        if path.exists():shutil.copyfile(path,target)
        else:target.unlink(missing_ok=True)
    edition=dict(skin=name,source=key,bundle=source['sha256'],installed=digest(package),
                 glb=digest(ART/'Live'/(key+'.glb')),body=len(receipts['films']),
                 face=len(receipts.get('face',{}).get('cameras',{})))
    (archive/'edition.json').write_text(json.dumps(edition,indent=2)+'\n')
    print(name,title,kind,source['bones'],'bones',digest(package)[:14])

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('slug')
    p.add_argument('kind',nargs='?')
    p.add_argument('--prepare',action='store_true')
    p.add_argument('--description')
    args=p.parse_args()
    if args.prepare:prepare(args.slug)
    elif args.kind:add(args.slug,args.kind,args.description)
    else:p.error('Choose the trial label or --prepare')
