"""Bounded pre-camera recovery of a damaged character face.

Only for NEW requests in Sabin's locked studio. The original is preserved.
A restart can finish the verified replacement before any action cameras,
tracking labels or gesture cues are generated.
"""
from pathlib import Path
import re,shutil,subprocess
from courier import read,save

RETRY_KINDS=('biped','quadruped','hover')


def torn_eyes(cover,rig,eyes,socket):
    """A broken shell across two visible eyes is unsafe for a floating creature.

    Do not require eyes on mechanical lights, opaque helmets or eyeless
    creatures. A large number of seam edges by itself is insufficient.
    """
    if (rig['spec']['rig']!='hover' or eyes.get('type') not in ('creature','animal') or
            socket.get('enabled') or str(socket.get('reason','')).count('open depth')<2):
        return False
    pair=eyes.get('eyes')
    if not isinstance(pair,list) or len(pair)!=2:return False
    for box in pair:
        if (not isinstance(box,list) or len(box)!=4 or
                not all(type(v) in (int,float) and 0<=v<=1000 for v in box)):return False
    if pair[0][2]>=pair[1][0] or min(r[3] for r in pair)<=max(r[1] for r in pair):return False
    score=cover.get('stitch',{})
    damaged=dict(zip(rig['names'],score.get('affected',[])))
    return (score.get('remaining',0)>=1000 and score.get('open_edges',0)>=2000
            and damaged.get('head',0)>=250)

def eligible(original,eyes,rig):
    kind=rig['spec']['rig']
    damaged=original.get('stitch',{}).get('affected',[])
    if kind=='quadruped':
        # Counts are a cheap early gate only. Never reject an intentional
        # opening or an eyeless design based on labels or vertex counts.
        return sum(count for k,count in zip(rig['names'],damaged)
                   if k in ('head','earL','earR'))>=72
    if kind!='biped' or eyes.get('type')!='human':return False
    head=rig['names'].index('head')
    return len(damaged)>head and damaged[head]>=12

def restore_material(P,job,master,photo,source,stage):
    """Read the pre-simplification field when the camera can still use it.

    Isolate inference from atlas sampling to give the peak allocations
    disjoint lifetimes. Keep the previous projection intact if replay or
    material registration fails. Neither pass edits a sculptor job.
    """
    job.update('rig','Sampling the original sculpt colors',.173)
    import material_plate
    captured=material_plate.lookup(master,photo)
    field=captured or stage/'material.npz'
    env=dict(PYTHONPATH=str(P.HOME/'code/TRELLIS.2'),CUDA_HOME='/usr/local/cuda-13.1')
    try:
        if not field.is_file():
            job.gpu(65000)
            P.run(P.PY,'-u',P.HERE/'pigment.py','extract',master,photo,field,env=env)
        job.gpu(15500)
        P.run(P.PY,'-u',P.HERE/'pigment.py','bake',master,photo,field,
              '--actor',stage/'Contour','--source',source,'--dest',stage/'Ink',env=env)
        save(stage/'colors.json',dict(origin='source_volume' if captured else 'verified_replay',
                                       concept=P.sha(photo),master=P.sha(master),field=P.sha(field)))
        return 'Ink'
    except (subprocess.CalledProcessError,ValueError,FileNotFoundError) as exc:
        print('Keeping projected materials',str(exc)[:250],flush=True)
        return 'Contour'

def photograph(P,job,photo,stage,choice):
    """Keep a usable projection available if the color pass lost contrast."""
    def detect(name):
        job.gpu(26500)
        P.run(P.IDEA,'-u',P.HERE/'findeyes.py',stage/name,'--device','cuda')
    def process(atlas):
        def step(action):
            P.run(P.PY,'-u',P.HERE/'reprint.py',action,job.bind,photo,stage,'--atlas',atlas)
        if (stage/'coverage.json').is_file() and read(stage/'coverage.json').get('severe'):
            step('reference')
            detect('Landmark')
        step('prepare')
        detect('Calibration')
        job.update('rig','Fitting the eye and eyelid shapes',.176)
        step('apply')
        detect('Portrait')
        step('verify')
        return atlas
    if choice!='Ink':return process('Contour')
    try:return process('Ink')
    except (subprocess.CalledProcessError,ValueError) as exc:
        save(stage/'ink-rejected.json',dict(reason=str(exc)[:246]))
        # Check the two cameras independently again. Neither method can
        # bypass the full coverage/deformation checks on the chosen skin.
        print('Repeating portrait checks on the projected atlas',flush=True)
        return process('Contour')

def candidate(P,job,data,stage):
    key=job.key
    if data['id']!=key or data.get('generator')!=P.GENERATOR or not data.get('verified'):
        raise ValueError('Unverified local bind')
    job_id=data['job']
    if not re.fullmatch('[a-f0-9]{16}',job_id):raise ValueError('Invalid asset record')
    worker=P.HOME/'demoBuild/sabin-assets'/job_id
    master=worker/'Master'/(key+'.pt')
    photo=Path('Concepts')/(str(int(data['index']))+'.png')
    source=Path('Art/Local')/(key+'.glb')
    receipt=read(worker/'job.json')
    if (receipt['id']!=job_id or receipt['action']!='prop' or receipt['name']!=key or
        receipt['inputs']['source.png']!=P.sha(photo) or data['mesh_sha256']!=P.sha(source) or
        data['bind_sha256']!=P.sha(job.bind/'surface.npz') or not master.is_file()):
        raise ValueError('Master and concept have different sources')
    animal=job.kind=='quadruped'
    if animal:
        home=Path('Expressions')/key
        def check(mode):
            P.run(P.PY,'-u',P.HERE/'cranial.py',mode,job.bind,source,master,home,stage,'--drawing',photo)
        check('inspect')
        if not read(stage/'skull.json')['severe']:return
    job.update('rig','Restoring the face from the sculpt',.171)
    job.gpu(17500)
    P.run(P.PY,'-u',P.HERE/'renew.py',job.bind,source,master,stage/'Contour',
          env=dict(PYTHONPATH=str(P.HOME/'code/TRELLIS.2'),CUDA_HOME='/usr/local/cuda-13.1'))
    atlas=restore_material(P,job,master,photo,source,stage)
    if animal:
        # A four-legged body may be side-on to the concept with the head
        # looking straight out. Sample material in 3D without assuming the
        # concept is aligned to either the torso or the eyes.
        shutil.copytree(stage/atlas,stage/'Skin',dirs_exist_ok=True)
        check('pose')
        job.gpu(26500)
        P.run(P.IDEA,'-u',P.HERE/'findeyes.py',stage/'Portrait',stage/'Calibration','--device','cuda')
        check('confirm')
    else:
        atlas=photograph(P,job,photo,stage,atlas)
    return dict(master=job_id,atlas=atlas,concept=P.sha(photo),original=data['bind_sha256'],
                bind=P.sha(stage/'Skin/surface.npz'),verified=True)

def apply(P,job,home,stage):
    # The new surface is authoritative only once all four validation
    # passes have succeeded. Replacing the same copies on retry is safe.
    ready=read(stage/'accepted.json')
    skin,face=stage/'Skin',stage/'Portrait'
    if (not ready.get('verified') or ready['bind']!=P.sha(skin/'surface.npz') or
        not read(face/'socket.json').get('enabled')):
        raise ValueError('Unverified portrait fit')
    for name in ('surface.npz','felt.json','felt.npy','fitcheck.json'):
        P.copy(skin/name,job.bind/name)
    for name in ('anchors.npz','patches.json','patches.npz','undercoat.json','trim.npy','body.bin','body.version'):
        (job.bind/name).unlink(missing_ok=True)
    for name in ('portrait.png','portrait.json','boxes.json','sockets.npz','socket.json'):
        P.copy(face/name,home/name)
    P.run(P.PY,P.HERE/'camera.py','ref',job.bind)
    P.run(P.PY,P.HERE/'portraits.py',job.key)
    P.copy(Path('Portraits')/(job.key+'.png'),Path('preview.png'))
    info=read(Path('binding.json'))
    info.update(bind_sha256=ready['bind'],portrait_repair=ready)
    save(Path('binding.json'),info)
    save(stage/'done.json',ready)

class Resculpt(Exception):
    """The concept has visible eyes that the fitted surface lost."""


def editable(job,home):
    for path in (Path('working.json'), Path('tracking.json'), Path('fitting.pnf'),
                 job.runfolder/'films', Path('runs')/('eyes_'+job.key)/'films'):
        if path.exists() or path.is_symlink():return False
    for path in (job.runfolder,home,job.bind,Path('Restoration'),Path('Art/Local'),
                 Path('assets')/job.key,Path('PortraitRetries')):
        if path.is_symlink() or any(p.is_symlink() for p in path.parents):return False
    return True


def missing(stage,home):
    socket=read(home/'socket.json')
    if read(stage/'done.json').get('verified') or socket.get('enabled'):return False
    skull=stage/'skull.json'
    if skull.exists():return bool(read(skull).get('severe'))
    raw=read(home/'boxes.json')
    if raw.get('type')!='human':return False
    # A visor can legitimately obscure the eyes. Two proposed boxes
    # alone cannot certify a surface with missing or separated layers.
    calibration=stage/'Calibration/boxes.json'
    if calibration.is_file():
        source=read(calibration)
        if source.get('type')!='human':return False
        if len(source.get('eyes') or [])==2:return True
    faults=('depth','rim','socket','detached','geometry','coverage','damaged')
    # Eye boxes alone are detections in a portrait. If a damaged human
    # head entered restoration and every iris fit failed for contrast,
    # two boxes do not make either eye usable. Keep visors and single
    # ambiguous highlights eligible under the existing rules above.
    reason=str(socket.get('reason','')).lower()
    low_contrast=reason.count('no contrast')>=2
    return len(raw.get('eyes') or [])!=2 or low_contrast or any(f in reason for f in faults)


def resume_archive(job):
    """Finish only a started, pre-camera rejection, even after interruption."""
    path=Path('PortraitRetries/pending.json')
    if not path.is_file():return
    entry=read(path)
    n=entry['attempt']
    home=Path('Expressions')/job.key
    if (job.kind not in RETRY_KINDS or entry['id']!=job.key or type(n) is not int or not 0<=n<12 or
            not editable(job,home)):
        raise ValueError('Invalid portrait retry')
    folder=path.parent/str(n)
    if folder.is_symlink():raise ValueError('Invalid portrait archive')
    folder.mkdir(exist_ok=True)
    receipt=Path('binding.json')
    for item in (receipt,folder/receipt):
        if item.is_file() and read(item)!=entry:raise ValueError('Bind changed during retry')
    if not receipt.is_file() and not (folder/receipt).is_file():raise ValueError('Missing portrait bind')
    for item in [Path('Restoration'),home,job.bind,Path('Art/Local'),job.runfolder/'ref',
                 Path('assets')/job.key,Path('Portraits')/(job.key+'.png'),receipt]:
        target=folder/item
        if item.is_symlink() or target.is_symlink():raise ValueError('Unexpected portrait link')
        if not item.exists():continue
        if target.exists():raise ValueError('A different portrait exists in the archive')
        target.parent.mkdir(parents=True,exist_ok=True)
        item.rename(target)
    path.replace(folder/'rejected.json')


def retire(job):
    stage=Path('Restoration')
    home=Path('Expressions')/job.key
    entry=read(Path('binding.json'))
    if not editable(job,home) or not missing(stage,home) or not entry['verified']:
        raise ValueError('Only an unresolved pre-camera portrait can be retried')
    where=Path('PortraitRetries')
    where.mkdir(exist_ok=True)
    pending=where/'pending.json'
    if pending.exists() or (where/str(entry['attempt'])).exists():
        raise ValueError('This portrait already has a retry')
    save(pending,entry)
    resume_archive(job)


def rejected(job):
    if job.kind not in RETRY_KINDS:return set()
    out=set()
    for n in range(12):
        p=Path('PortraitRetries')/str(n)/'rejected.json'
        if not p.is_file():continue
        info=read(p)
        if info.get('id')!=job.key or info.get('attempt')!=n:raise ValueError('Mismatched portrait retry')
        out.add(n)
    return out


def attempt(P,job,home):
    # Never change input geometry under an existing performance or a
    # partially trained tracker. Editions use a separate camera pickup.
    if job.kind not in RETRY_KINDS or not editable(job,home):return
    stage=Path('Restoration')
    if (stage/'done.json').exists():
        if missing(stage,home):raise Resculpt()
        return
    if (stage/'accepted.json').exists():
        apply(P,job,home,stage)
        return
    cover=job.bind/'undercoat.json'
    if job.kind=='hover':
        if (cover.is_file() and torn_eyes(read(cover),read(job.bind/'rig.json'),
                                          read(home/'boxes.json'),read(home/'socket.json'))):
            # No skull-specific reprojection for a jellyfish or balloon.
            # Reuse the next drawn view before spending any camera time.
            stage.mkdir(exist_ok=True)
            save(stage/'skull.json',dict(severe=True,reason='visible eyes on fragmented shell'))
            save(stage/'done.json',dict(verified=False,reason='unresolved depth on both eyes'))
            raise Resculpt()
        return
    if not cover.is_file() or not eligible(read(cover),read(home/'boxes.json'),read(job.bind/'rig.json')):return
    stage.mkdir(exist_ok=True)
    if read(home/'socket.json').get('enabled'):
        if job.kind=='quadruped':return
        # Do not alter a working face unless the first contour repair is
        # visible over a substantial part of the eyes, lips or cheeks.
        try:
            index=int(read(Path('binding.json'))['index'])
            photo=Path('Concepts')/(str(index)+'.png')
            P.run(P.PY,'-u',P.HERE/'reprint.py','coverage',job.bind,photo,stage)
            if not read(stage/'coverage.json').get('severe'):return
        except (subprocess.CalledProcessError,ValueError,FileNotFoundError):
            return
    try:
        ready=candidate(P,job,read(Path('binding.json')),stage)
        if ready is None:
            save(stage/'done.json',dict(verified=False,reason='original contours intact'))
            return
    except (subprocess.CalledProcessError,ValueError,FileNotFoundError) as exc:
        # Preserve the exact evidence that made this attempt ineligible.
        print('Portrait restoration unavailable',str(exc)[:246],flush=True)
        save(stage/'done.json',dict(verified=False,reason=str(exc)[:246]))
        if missing(stage,home):raise Resculpt() from exc
        return
    shutil.copytree(job.bind,stage/'Previous',dirs_exist_ok=True)
    shutil.copytree(home,stage/'PreviousFace',dirs_exist_ok=True)
    save(stage/'accepted.json',ready)
    apply(P,job,home,stage)
