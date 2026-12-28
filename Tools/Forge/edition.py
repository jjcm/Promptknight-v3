"""Stage and verify a new edition of an existing take library on Sabin.

Original films, solves and library are read-only. Each actor gets independent
working data. The same exporter builds new player requests and these studies.
"""
import os,json,sys,shutil,argparse,re,subprocess
from pathlib import Path
import numpy as np
from provenance import digest,read,require

CODE=Path(__file__).resolve().parent
STAGE=CODE.parents[1]
LAB=STAGE/'Tests'
def run(name,*args):
    subprocess.run([sys.executable,'-u',CODE/(name+'.py'),*map(str,args)],check=True)
def copy(src,dst):
    dst.parent.mkdir(exist_ok=True,parents=True)
    shutil.copyfile(src,dst)
def link(src,dst):
    require(src.exists(),'Missing source '+str(src))
    dst.parent.mkdir(exist_ok=True,parents=True)
    if dst.exists():
        require(src.samefile(dst),'Source changed '+str(dst))
        return
    dst.symlink_to(src.resolve())

def stage(target,token,base,key,clips,edition,new_camera=False):
    out=target/'Export'
    bind=Path('Binds')/('Meshy' if key.endswith('_meshy') else 'Local')/key.removesuffix('_meshy')
    config=Path('assets')/key/'creature.json'
    root=Path('runs')/key
    expressions=Path('Expressions')/key
    live=(base.parent==STAGE.parent/'jobs' or
          base.parent.parent.name=='Editions' or base.parent.parent==STAGE.parent/'studies')
    take=base/expressions if live else LAB/'face01'/'Expressions'/token
    setup=read(base/config)
    require((base/setup['bind']).samefile(base/bind),'Bind does not belong to '+key)
    original=read(base/'Export'/(key+'.sources.json'))
    original_dir=base/root
    if (target/'working.json').exists():
        require(read(target/'working.json')['bundle_sha256']==original['bundle_sha256'],'Reference changed')
    os.chdir(target)
    Path('working.json').write_text(json.dumps(original,indent=2))
    link(base/'Art',Path('Art'))
    link(base/'Readers',Path('Readers'))
    if not bind.exists():
        shutil.copytree(base/bind,bind,ignore=shutil.ignore_patterns('body.bin','body.version','anchors.npz'))
    setup['bind']=str(bind)
    config.parent.mkdir(exist_ok=True,parents=True)
    config.write_text(json.dumps(setup,indent=2))
    prepared_root=LAB/'wool' if edition and (LAB/'wool'/edition/'surface.npz').is_file() else take
    if edition:require((prepared_root/edition/'surface.npz').is_file(),'No such fitting')
    if edition:
        old=read(bind/'rig.json')
        prepared=read(prepared_root/edition/'rig.json')
        require(prepared['names']==old['names'] and prepared['parent']==old['parent'],'Edited topology')
        np.testing.assert_allclose(old['rest'],prepared['rest'],atol=1.e-4)
        if (prepared_root/edition/'felt.npy').is_file():
            # A rebuilt shell replaces the underlayer and all stitch indices.
            # Clear only copies inside this edition's private working folder.
            for filename in ('undercoat.json','patches.json','patches.npz','anchors.npz','trim.npy'):
                (bind/filename).unlink(missing_ok=True)
        for f in (prepared_root/edition).glob('*'):
            if f.name in ('patches.npz','patches.json','surface.npz','undercoat.json','trim.npy','felt.npy','felt.json','neck.json'):
                copy(f,bind/f.name)
    root.mkdir(exist_ok=True,parents=True)
    for item in original_dir.iterdir():
        # The mallet review writes its reseated strike beside the fit. Keep
        # all of its outputs in this edition, never in the original job.
        if item.name=='clips' and (original_dir/'hammer.json').exists():
            target_clips=root/item.name
            if target_clips.is_symlink():target_clips.unlink()
            if not target_clips.exists():shutil.copytree(item,target_clips)
            continue
        if item.name in ('ref','cues','films','clips'):link(item,root/item.name)
        if item.is_file() and item.suffix=='.json':copy(item,root/item.name)
    for name in ['request.json','spec.json','binding.json','timeline.json','tracking.json','choices.json']:
        if (base/name).is_file():copy(base/name,Path(name))
    if not (root/'cut').exists():shutil.copytree(original_dir/clips,root/'cut')
    if new_camera:
        # Reuse the original body takes. An old eye-camera film of a
        # torn surface would drive the wrong eyelids on the recovered skin.
        require(live and edition,'A new camera needs a live, repaired surface')
        approval=read(prepared_root/edition/'accepted.json')
        # The archived surface also carries the later motion-dependent
        # weight fit. Match against the bind recorded before that pass.
        parent=read(base/'binding.json')
        drawing=base/'Concepts'/(str(int(parent['index']))+'.png')
        require(approval.get('verified') and approval['bind']==digest(bind/'surface.npz') and
                approval['original']==parent['bind_sha256'] and approval['master']==parent['job'] and
                approval['concept']==digest(drawing) and parent['mesh_sha256']==digest(base/'Art'/'Local'/(key+'.glb')),
                'Unverified camera change')
        cameras=Path('runs')/('eyes_'+key)
        require(not expressions.is_symlink() and not cameras.is_symlink(),'Needs an independent portrait bank')
        require(not cameras.exists() or (expressions/'portrait_session').exists(),'Existing face footage in this edition')
        expressions.mkdir(parents=True,exist_ok=True)
        prior=expressions/'prior'
        for name in ('socket.json','portrait.json','boxes.json','portrait.png'):
            if (take/name).is_file():copy(take/name,prior/name)
        copy(prepared_root/edition/'accepted.json',prior/'repair.json')
        if approval.get('portrait'):
            # A remeshed animal may already have two validated eyelids on
            # the new surface. Re-solving from the ears can rotate the
            # camera back towards the torso, or reject folded ears.
            files=('portrait.json','portrait.png','boxes.json','socket.json','sockets.npz')
            prepared_face=prepared_root/edition/'Portrait'
            session=expressions/'portrait_session'
            require(old['spec']['rig']=='quadruped' and
                    approval.get('archived')==digest(base/bind/'surface.npz') and
                    read(prepared_face/'socket.json').get('enabled') and
                    approval['portrait']=={p:digest(prepared_face/p) for p in files},
                    'Mismatched portrait evidence')
            if session.exists():
                require(session.read_text()==digest(prior/'repair.json'),'Portrait changed after filming')
            else:
                for p in files:copy(prepared_face/p,expressions/p)
                session.write_text(digest(prior/'repair.json'))
        return original,bind,root,expressions,False,out
    if live and (expressions/'portrait_session').is_file() and not (take/'portrait_session').is_file():
        # The corrected edition has its own camera, boxes and receipts.
        # Keep them together across a retry, including partial film sets.
        require(not (take/'sockets.npz').exists(),'Conflicting source performance')
        return original,bind,root,expressions,False,out
    if (take/'socket.json').exists():
        for name in ['socket.json','portrait.json','boxes.json']:
            copy(take/name,expressions/name)
    enabled=(take/'sockets.npz').is_file()
    if live:
        if take.is_dir():
            shutil.copytree(take,expressions,dirs_exist_ok=True)
        cameras=Path('runs')/('eyes_'+key)
        if (base/cameras).exists():link(base/cameras,cameras)
        return original,bind,root,expressions,enabled,out
    portrait=LAB/'acting2'/'Expressions'/token
    if enabled:
        action=LAB/'testview2'/'Expressions'/token
        link(action/'evidence',expressions/'evidence')
        for name in ('sockets.npz','performance.json','performance.npy','wide.json','crop.json'):
            if (take/name).is_file():copy(take/name,expressions/name)
        if (portrait/'marks.json').is_file():
            for name in ('acting.png','acting.json','marks.json','acting.npz','facial.json'):
                if (portrait/name).is_file():copy(portrait/name,expressions/name)
            link(portrait/'actions',expressions/'actions')
        for src in (take,portrait):
            photos=src.parent/'runs'/token
            if not photos.exists():continue
            for folder in ('ref','cues','films'):
                for record in (photos/folder).glob('*'):
                    link(record,Path('runs')/('eyes_'+key)/folder/record.name)
    return original,bind,root,expressions,enabled,out

def assemble(options):
    token=options.actor
    key=options.id or token
    version=options.version
    require(not options.base_name or options.base_edition,'Specify the edition with --base-name')
    for s in [token,key,options.name,options.bank,version or 'source',options.surface or 'original',
              options.base_edition or 'original',options.base_name or token]:
        require(re.fullmatch('[a-z0-9_]{1,49}',s),'Invalid name')
    base=STAGE if not version else STAGE.parent/'jobs'/key if version=='live' else STAGE.parent/'studies'/version/key
    if options.base_edition:
        root=STAGE.parent/'cast01'
        book=Path('Tests/Editions')/options.base_edition/(options.base_name or token)
        if not (root/book).exists():root=STAGE.parent/('check-'+options.base_edition)
        base=root/book
    target=LAB/'Editions'/options.name/token
    require(base.resolve()!=target.resolve(),'Choose another destination for the new edition')
    target.mkdir(exist_ok=True,parents=True)
    if options.retake:
        require(version=='live' and options.surface and options.portrait,'Retakes need --portrait, --version live and --surface')
    original,bind,root,face,enabled,out=stage(target,token,base,key,options.bank,options.surface,options.retake)
    print('Working on',key,'at',target,flush=True)
    run('provenance',key)
    if options.hands:
        require(options.recut and not options.surface,'Hand refitting requires a recut of the existing surface')
        import handtree
        handtree.revise(bind)
    if options.tail:
        require(options.recut and not options.surface,'Tail refitting requires a recut of the existing surface')
        import flight_tail
        flight_tail.revise(bind)
    if options.relax:
        run('stretch',key,'--write')
    if options.recut:
        run('cut',key,'--force')
        run('stretch',key,'--write')
        run('cut',key,'--force')
    if not options.recut and read(bind/'rig.json')['spec']['rig'] not in ('biped','radial'):
        run('mount',key,'--write')
    if options.polish:
        require(not options.recut,'A full recut already includes gesture polish')
        import handpose
        handpose.upgrade(bind,root/'cut')
    if options.stabilize:
        import steady
        steady.upgrade(bind,root/'cut')
    if options.mantle:
        require(not options.recut and read(bind/'rig.json')['spec']['rig']=='radial','Use the original radial camera edits')
        import export,pose,mantle,distal,openhook
        actor=pose.Actor(bind)
        m=actor.surface()
        repair=distal.follow(actor,m)
        if repair:
            print("Distal curl",repair,flush=True)
            np.savez(bind/'surface.npz',**m)
            (bind/'body.bin').unlink(missing_ok=True)
        for name in original['library']:
            clip=export.load_clip(actor,root/'cut',name)
            mantle.lean(clip)
            openhook.open_arms(clip)
            clip.store(root/'cut')
    if options.pivot:
        require(not options.recut and read(bind/'rig.json')['spec']['rig']=='biped','Need a biped turn for this pass')
        import export,pose,timing
        actor=pose.Actor(bind)
        replace=['turn']
        for action in ['down','glide','swap','crouch','heal','hit','win']:
            clip=export.load_clip(actor,root/'cut',action)
            _,r=clip.matrices()
            view=r[:,actor.index['chest']].swapaxes(-2,-1)@r[:,actor.index['head']]
            if np.max(np.linalg.norm(timing.vectors(view),axis=1))>np.radians(70.):
                replace.append(action)
        run('cut',key,'--force','--actions',*replace)
    if options.crown:
        require(not options.recut and read(bind/'rig.json')['spec']['rig']=='biped','Need an existing biped film')
        run('cut',key,'--force','--actions',*options.crown,'--crown')
    if options.squat:
        require(not options.recut and read(bind/'rig.json')['spec']['rig']=='biped','Need an existing biped squat')
        run('cut',key,'--force','--actions','crouch')
    if options.landings:
        require(not options.recut and read(bind/'rig.json')['spec']['rig']=='biped','Need an existing biped edit')
        import transient
        run('cut',key,'--force','--actions',*transient.ACTIONS,'jump','glide','fall','down')
    if options.brace:
        require(not options.recut,'Recutting already includes the stock solve')
        run('bracing',key)
    if options.portrait:
        require(version=='live' and not enabled,'Requires a live archive without existing expression films')
        require(not face.is_symlink(),'Needs a private working directory')
        run('pickup',key)
        enabled=True
    if options.mouth:
        require(options.base_edition and enabled and not options.pinnae,'Requires a fitted facial camera')
        require(not face.is_symlink() and not (face/'acting.npz').is_symlink(),'Needs an independent camera bank')
        run('facesolve',key,'--mouth')
    if options.pinnae:
        require(enabled and (version=='live' or options.base_edition) and (face/'marks.json').exists(),
                'Ear fit requires a live portrait camera')
        require(not face.is_symlink() and not (face/'actions').is_symlink(),'Needs an independent camera bank')
        run('muscles',key)
        run('facesolve',key,'--shared')
        run('liveface',key,'--shots',*'idle win hit heal jump landing down turn glide crouch swap'.split())
    if enabled:
        if (bind/'felt.npy').exists():
            run('ocular',key)
            require(read(face/'socket.json')['enabled'],'Unable to seat the eyes on this surface')
        run('merge_eyes',key)
    run('fitcheck',key)
    run('inspect_motion',key)
    run('envelope',key)
    kind=read(bind/'rig.json')['spec']['rig']
    if kind in ('biped','radial'):
        run('test_touch',key)
        copy(root/'cut_grips.json',out/(key+'.grips.json'))
    run('portraits',key)
    if (root/'hammer.json').exists():
        require(not (root/'clips').is_symlink(),'Requires a private hammer take')
        run('hammer_review',key,'--final')
    run('export',key,'--glb')
    new=read(out/(key+'.sources.json'))
    require(original['films']==new['films'],'Changed original motion')
    require(new['library']==original['library'],'Changed time edit')
    for src,name in ((root/'cut_audit.json','motion'),(bind/'fitcheck.json','surface'),
                     (base/'Export'/(key+'.retarget.json'),'retarget')):
        if src.is_file():copy(src,out/(key+'.'+name+'.json'))
    for folder,notes in [(face,['performance','socket','shutter','facial','controls']),
                         (bind,['undercoat','stitch','felt','ears','neck'])]:
        for note in notes:
            src=folder/(note+'.json')
            if src.is_file():copy(src,out/(key+'.'+note+'.json'))
    print(token,'verified',new['takes'],'body',len(new.get('face',{}).get('cameras',{})),
          'face',new['bundle_sha256'][:16],flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('name')
    p.add_argument('actor')
    p.add_argument('--id')
    origin=p.add_mutually_exclusive_group()
    origin.add_argument('--version')
    origin.add_argument('--base-edition',help='Reopen an existing fitted edition with its exact surface, facial camera and films')
    p.add_argument('--base-name')
    p.add_argument('--bank',default='cut')
    p.add_argument('--surface')
    p.add_argument('--recut',action='store_true')
    p.add_argument('--pivot',action='store_true')
    p.add_argument('--mantle',action='store_true',help='Rebalance the mantle while retaining the recorded curls')
    p.add_argument('--squat',action='store_true',help='Transfer the observed knee swivel onto the grounded leg')
    p.add_argument('--crown',nargs='+',help='Refine head turns against both original cameras')
    p.add_argument('--polish',action='store_true',help='Revise free gestures and the landing without recutting held props')
    p.add_argument('--stabilize',action='store_true',help='Smooth cheek and neck motion around the existing held props')
    p.add_argument('--landings',action='store_true',help='Update filmed transitions and falls from the original camera tracks')
    p.add_argument('--brace',action='store_true',help='Refit the rear pad on the recorded shots')
    p.add_argument('--pinnae',action='store_true',help='Track the long ear controls on the existing portrait and action films')
    p.add_argument('--mouth',action='store_true',help='Fit new smile channels to the original portrait footage')
    p.add_argument('--hands',action='store_true',help='Refit open hands using the existing camera motion')
    p.add_argument('--tail',action='store_true',help='Fit a swept low tail and reuse its original camera rotations')
    p.add_argument('--relax',action='store_true',help='Resolve deformation against the unchanged recorded tracks')
    p.add_argument('--portrait',action='store_true')
    p.add_argument('--retake',action='store_true',help='Record new face cameras over a proven repair, keeping prior footage independent')
    assemble(p.parse_args())
