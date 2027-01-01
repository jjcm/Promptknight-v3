"""Retry ONE selected technical failure, only if the player queues are empty.

Always inspect first. A server transaction rechecks idleness after the local
handoff. The existing free worker owns generation, leases and delivery. No
checkout, receipt, account, entitlement, ready skin or match is edited here.
"""
import argparse
import ast
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import sqlite3
import subprocess
import sys
import time


def require(ok,why):
    if not ok:raise ValueError(why)


def digest(text):
    return hashlib.sha256(text.encode('utf-8')).hexdigest()


def eligible(db,seq):
    # studio.go stores the current catalog price ID on every job, even free
    # ones. Only a free lane with zero amount and no payment records qualifies.
    row=db.execute("""SELECT id,prompt,finished,attempts,uid FROM skins s
       WHERE s.seq=? AND s.state='failed' AND s.lane='free' AND s.uid IS NOT NULL
       AND s.amount=0 AND s.payment='' AND s.checkout='' AND s.refund=''
       AND s.bundle='' AND s.portrait='' AND s.ownership='trial' AND s.finished>0
       AND length(trim(s.prompt))>0
       AND NOT EXISTS (SELECT 1 FROM skins other WHERE s.uid=other.uid AND s.id<>other.id
          AND lower(trim(s.prompt))=lower(trim(other.prompt)) AND other.state IN ('ready','working','queued'))
       """,(seq,)).fetchone()
    require(row,'Not an eligible, unpaid, unsettled design')
    key,prompt,finished,attempts,uid=row
    saved=db.execute('SELECT report FROM studio_reports WHERE skin=?',(key,)).fetchone()
    if saved:
        report=json.loads(saved[0])
        require(type(report) is dict and not report.get('policy'),'Cannot retry a declined design')
    require(re.fullmatch('p[0-9a-f]{32}',key),'Unexpected key')
    return dict(seq=seq,id=key,prompt=digest(prompt),finished=finished,attempts=attempts,owner=digest(uid))


def available(db,now):
    if db.execute("SELECT EXISTS(SELECT 1 FROM skins WHERE state IN ('queued','working','checkout'))").fetchone()[0]:
        return False
    return bool(db.execute("SELECT 1 FROM workers WHERE lane='free' AND seen>=?",(now-90,)).fetchone())


def admit(db,ticket,now):
    # Never advance past a player in either lane, including a deferred request.
    db.execute('BEGIN IMMEDIATE')
    try:
        if not available(db,now):
            db.rollback()
            return False
        require(eligible(db,ticket['seq'])==ticket,'Original reservation changed')
        res=db.execute("""UPDATE skins SET state='queued',queued=?,began=0,finished=0,
          touched=?,label='Retrying with an improved rig',progress=0,remaining=0,expires=0,lease=''
          WHERE id=? AND seq=? AND state='failed' AND lane='free'""",
          (now,now,ticket['id'],ticket['seq']))
        require(res.rowcount==1,'No matching failed skin')
        db.commit()
        return True
    except BaseException:
        db.rollback()
        raise


def server(data):
    writable=data['op']=='admit'
    db=sqlite3.connect('file:/var/lib/promptknight/game.sqlite?mode='+('rw' if writable else 'ro'),
                       timeout=8,uri=True)
    try:
        now=int(time.time())
        if writable:return dict(queued=admit(db,data['ticket'],now))
        return dict(ticket=eligible(db,data['seq']),idle=available(db,now))
    finally:db.close()


def revision(file):
    tree=ast.parse(file.read_text())
    for n in tree.body:
        if isinstance(n,ast.Assign) and any(isinstance(t,ast.Name) and t.id=='REVISION' for t in n.targets):
            v=ast.literal_eval(n.value)
            if type(v) is int and 0<v<100000:return v
    raise ValueError('Invalid worker release')


def assess(work,ticket,new,r):
    # The server discards reference uploads on settlement. A photo, if
    # present, is reused in place. Never invent a prompt for an image-only job.
    r.folder(work)
    entry=r.read(work/'request.json')
    require(entry==dict(id=work.name,rig='auto',prompt=entry.get('prompt')) and
            work.name==ticket['id'] and digest(entry['prompt'])==ticket['prompt'],
            'Original request mismatch')
    state=r.read(work/'state.json')
    require(state['stage']=='failed' and r.describe(work)==r.read(work/r.RECEIPT),
            'Need an acknowledged failed attempt')
    require(not (work/'declined.json').exists() and not state.get('policy_declined') and
            state.get('failure') not in ('safety','moderation','policy') and
            not str(state.get('message','')).startswith('Please describe an original'),
            'Cannot retry a declined design')
    require(type(state.get('revision')) is int and 0<state['revision']<new,
            'A new generator revision is required')
    return state


def origin(work,state,r):
    """Remember the first technical outcome even after the old assets expire."""
    saved=work/'.first-outcome.json'
    if os.path.lexists(saved):
        first=r.read(saved)
        require(first.get('version')==1 and first.get('key')==work.name and
                first['outcome'].get('stage')=='failed' and
                0<first['outcome']['revision']<state['revision'],'Invalid first outcome')
        return first
    fields=('stage revision rig attempt repair failure failed_step failed_tool '
            'policy_declined intervention fit_checks fit_diagnostics surface_repair '
            'motion_checks weapon_refits swing_checks swing_source swing_attempts '
            'swing_conflicts swing_reach swing_hold swing_strategy').split()
    prior={name:state[name] for name in fields if name in state}
    if state['revision']<76:
        # The historical worker did not have structured motion errors yet.
        messages={
           'No clear hammer swing. Try a less crowded silhouette.':dict(failure='swing'),
           'This shape did not fit the rig. Try clearer, separated limbs or another body type.':dict(failure='rig'),
           'Sabin stopped during concept. Job saved for inspection.':dict(failed_step='concept'),
        }
        prior.update(messages.get(state.get('message'),{}))
    return dict(version=1,key=work.name,outcome=prior)


def copy_source(work,name,dest,r):
    src=work/name
    r.check_tree(src,work.stat().st_dev)
    require(src.resolve()==src and not src.is_symlink() and
            not any(p.is_symlink() for p in src.rglob('*')),'Refusing to follow source links')
    if src.is_dir():shutil.copytree(src,dest/name)
    else:shutil.copyfile(src,dest/name)


# Numbering must agree with the installed forge. Eight keeps its original
# --open-pose stamp for an interrupted handoff prepared by an older client.
REPAIRS = {6:'new_sculpt',7:'new_sculpt',8:'open_pose',9:'open_pose',10:'clear_face',11:'clear_face'}
SAVED_SCULPTS = (0,1,2,3,*(i for i in REPAIRS if i!=8))


def recover_plate(work,dest,forge,r,*,sculpt=None):
    """Preflight a sealed standard or technical repair candidate.

    No unreviewed QA outputs are installed. Re-run the production verifier
    against the original sealed sculpt and approved plate. Never call a model.
    """
    key=work.name
    attempt=8 if sculpt is None else sculpt
    require(type(attempt) is int and attempt in (*SAVED_SCULPTS,8),'Unsupported saved sculpt')
    for name in ('spec.json','choices.json',f'build-{attempt}.json','Concepts'):
        copy_source(work,name,dest,r)
    profile=REPAIRS.get(attempt,'')
    if profile in ('open_pose','clear_face'):
        # Settlement removes uploaded photos from the root. Never recover
        # one from a stale nested copy. We only need the approved plates,
        # receipts and matching request. The forge verifies them again.
        folder='Repair/'+profile
        require(not os.path.lexists(work/folder/'declined.json'),'Declined alternate')
        (dest/folder).mkdir(mode=0o700,parents=True)
        for name in ('request.json','spec.json','choices.json','Concepts'):
            copy_source(work,folder+'/'+name,dest,r)
        if (dest/'reference.jpg').is_file() and os.path.lexists(work/folder/'reference.jpg'):
            copy_source(work,folder+'/reference.jpg',dest,r)
        for name in ('Repair/guide.png','Repair/guide.json'):
            if os.path.lexists(work/name):copy_source(work,name,dest,r)
            if os.path.lexists(work/folder/name):
                (dest/folder/'Repair').mkdir(mode=0o700,exist_ok=True)
                copy_source(work,folder+'/'+name,dest,r)
    program="""from pathlib import Path
import sys,os
sys.path.insert(0,sys.argv[1])
import produce as P,repair_tools
job=P.Production(P.read(Path('request.json')))
def offline(*a,**kw):raise RuntimeError('Need an existing candidate')
job.gpu=job.draw=job.run_sculpt=offline
job.design()
attempt=int(sys.argv[2])
profile=sys.argv[3]
if profile:
    if attempt not in repair_tools.EXTRA.get(profile,()):raise ValueError('Unknown repair receipt')
    repair_tools.alternatives(P,job,profile)
    job.supplemental={attempt:job.supplemental[attempt]}
    job.model()
else:
    # Only replay a pose the ordinary worker would try for this body.
    # sculpt() checks the accepted plate, source and prompt hashes, seed
    # and full model receipt. Missing evidence must not start a fresh GPU job.
    if (attempt,False) not in P.fitting_order(job.kind):raise ValueError('Unexpected attempt')
    job.model(order=lambda kind:[(attempt,False)])
record=P.read(Path('binding.json'))
if not (record['verified'] and record['attempt']==attempt and record['id']==job.key and
        record['bind_sha256']==P.sha(job.bind/'surface.npz') and
        record['mesh_sha256']==P.sha(Path('Art/Local')/(job.key+'.glb'))):
    raise ValueError('Rebound candidate is not the approved plate')
# model() fills in the receipt after its last progress write. Without
# this checkpoint a fresh worker remembers the attempt number but loses
# which repair it actually used on the retained sculpt.
evidence=job.summary.get('fit_diagnostics',[])
if evidence:
    job.update('rig','Verifying the repaired sculpt',.168)
# Resume as a fresh standard worker, without the intervention override.
# Stop at the face gate, which is the first step requiring a live camera GPU.
job=P.Production(P.read(Path('request.json')))
job.gpu=job.draw=job.sculpt=offline
job.design()
if job.summary.get('fit_diagnostics',[])!=evidence:
    raise ValueError('Resumed fit diagnostics changed')
job.face=lambda *,allow_repair: 'bound' if allow_repair else None
if job.fit_before_cameras()!='bound' or P.read(Path('binding.json'))!=record:
    raise ValueError('Plate cannot resume')
"""
    env=dict(os.environ,CUDA_VISIBLE_DEVICES='',OPENBLAS_NUM_THREADS='1',OMP_NUM_THREADS='1')
    with (dest/'work.log').open('ab') as out:
        subprocess.run([sys.executable,'-IBu','-c',program,str(forge),str(attempt),profile],check=True,cwd=dest,
                       env=env,stdin=subprocess.DEVNULL,stdout=out,stderr=out)
    require(r.read(dest/'binding.json')['id']==key,'Preflight ID mismatch')


MOTION_FILES=('spec.json','choices.json','binding.json','tracking.json','session.list',
              'motion-complete.json','surface-complete.json','Readers','assets','Art','Binds','runs')


RECORDING_FILES=tuple(f for f in MOTION_FILES if not f.endswith('-complete.json'))


def recording_source(work,original,r):
    require(original.get('failure') in ('swing','swing_arc') and original.get('generator')=='TRELLIS.2'
            and not (work/r.CLEAN).exists(),'A preserved hammer failure is required')
    require(not any(os.path.lexists(work/f) for f in ('motion-complete.json','surface-complete.json')),
            'Use the completed motion procedure')
    for name in RECORDING_FILES:
        require((work/name).exists() and not (work/name).is_symlink(),'Incomplete recordings')
    binding=r.read(work/'binding.json')
    require(binding.get('verified') is True and binding.get('id')==work.name and
            binding.get('generator')==original['generator'],'Invalid recorded binding')


def recover_recordings(work,dest,forge,r,original):
    """Replay a stopped hammer check without accepting an unreviewed motion slate.

    The free worker will still run the live final review, expression alignment,
    travel fit, surface checks and export. No motion completion receipt is issued.
    """
    recording_source(work,original,r)
    for name in RECORDING_FILES+('Expressions','Concepts','fitting.pnf','Restoration'):
        if name in RECORDING_FILES or os.path.lexists(work/name):copy_source(work,name,dest,r)
    program="""from pathlib import Path
import sys
sys.path.insert(0,sys.argv[1])
import produce as P,production_checkpoint as pc,footage,hammer_review as hammer
job=P.Production(P.read(Path('request.json')))
def offline(*a,**kw):raise RuntimeError('Need an existing shot')
job.gpu=job.draw=job.sculpt=offline
job.design()
record=P.read(Path('binding.json'))
reader=P.read(Path('tracking.json'))
if (record['bind_sha256']!=P.sha(job.bind/'surface.npz') or
        record['mesh_sha256']!=P.sha(Path('Art/Local')/(job.key+'.glb')) or
        reader['binding']!=P.sha(Path('binding.json'))):
    raise ValueError('Original bind or surface changed')
if job.kind=='crawler':job.family=P.family(P.read(job.bind/'rig.json')['spec'])
if not pc.reader_ready(job,Path('Readers')/(job.family+'.pt'),P.GENERATOR):
    raise ValueError('Missing tracker')
slate=footage.unique([Path(line) for line in Path('session.list').read_text().splitlines() if line])
if set(slate)!={job.runfolder/'cues'/(n+'.json') for n in (*P.direct.ACTIONS,'swing',*P.stunts.TAKES)}:
    raise ValueError('Unexpected body slate')
other=[job.runfolder/'cues'/(n+'.json') for n in hammer.TAKES if n!='swing' and
       (job.runfolder/'clips'/n/'fit.json').exists()]
for cue in slate+other:
    fit=P.read(job.runfolder/'clips'/cue.stem/'fit.json')
    if (not P.process.done(cue) or not footage.delivered(cue) or fit['take']!=cue.stem
            or fit['role']!=job.key or fit['reader']!=reader['model']
            or fit['film']!=P.sha(job.runfolder/'films'/(cue.stem+'.mp4'))):
        raise ValueError('Incomplete or changed source')
signature=pc.signature(job)
# Regenerate cue descriptions only in the private staging copy. If they have
# changed, do not silently replace an existing recording or pay for a new one.
faces=job.fit_before_cameras()
if (set(job.body_cues())!=set(slate) or not all(map(footage.delivered,slate+faces)) or
    signature!=pc.signature(job) or P.read(Path('binding.json'))!=record):
    raise ValueError('Current camera or rig does not match recordings')
approval=hammer.review(job.key)
if not approval['count']:raise ValueError('New solver still needs a camera')
pc.write(Path('recording-reuse.json'),dict(**signature,takes=len(slate),faces=len(faces),
         previous=int(sys.argv[2]),alternates=len(other)))
"""
    env=dict(os.environ,CUDA_VISIBLE_DEVICES='-1',OPENBLAS_NUM_THREADS='1',OMP_NUM_THREADS='1')
    for name in ('NIGHT_RAPID','NIGHT_IMPORTED_PLATES','NIGHT_CAMERA_STATIONS','FAL_KEY'):env.pop(name,None)
    with (dest/'work.log').open('ab') as log:
        subprocess.run([sys.executable,'-IBu','-c',program,str(forge),str(original['revision'])],
                       check=True,cwd=dest,env=env,stdin=subprocess.DEVNULL,stdout=log,stderr=log)
    proof=r.read(dest/'recording-reuse.json')
    count=proof['takes']+proof['faces']
    require(proof['id']==work.name and proof['rig']==original['rig'] and
            proof['previous']==original['revision'] and proof['revision']==revision(forge/'produce.py')
            and 0<count<=256,'Recording preflight mismatch')
    fields=('rig','attempt','repair','walking_legs','fit_checks','fit_diagnostics','surface_repair')
    r.write(dest/'state.json',dict(stage='queue',message='Reviewing preserved recordings',fraction=.90,
        revision=proof['revision'],generator=original['generator'],films=count,tracked=proof['takes'],planned=count,
        **{f:original[f] for f in fields if f in original}))


def motion_reference(work,r):
    """Find the same job's private alternate sketch input, if it is still retained."""
    if os.path.lexists(work/'reference.jpg'):return work
    source=None
    for profile in sorted(set(REPAIRS.values())):
        alternate=work/'Repair'/profile
        photo=alternate/'reference.jpg'
        if not os.path.lexists(photo):continue
        # A settled job loses its top-level upload. An alternate book can
        # still contain the exact bytes used to bind the motion receipt.
        for name in ('request.json','spec.json','reference.jpg'):
            p=alternate/name
            require(p.resolve()==p and p.is_file() and not p.is_symlink(),'Unsafe alternate input')
        require(r.read(alternate/'request.json')==r.read(work/'request.json')
                and (alternate/'spec.json').read_bytes()==(work/'spec.json').read_bytes(),
                'Alternate does not match the original request')
        require(0<photo.stat().st_size<=3<<20 and photo.read_bytes().startswith(b'\xff\xd8'),
                'Invalid alternate reference')
        require(source is None or (source/'reference.jpg').read_bytes()==photo.read_bytes(),
                'Alternate references disagree')
        source=alternate
    return source


def motion_source(work,original,r):
    repolish=(original.get('failure')=='tool' and original.get('failed_tool')=='fitcheck'
              and original.get('failed_step')=='finish')
    require((original.get('failure')=='motion' or repolish) and original.get('generator')=='TRELLIS.2'
            and not (work/r.CLEAN).exists(),'A preserved motion failure is required')
    for name in MOTION_FILES:
        src=work/name
        require(src.exists() and not src.is_symlink(),'Incomplete motion records')
    motion=r.read(work/'motion-complete.json')
    weights=r.read(work/'surface-complete.json')
    require(motion['id']==weights['actor']==work.name and motion['rig']==original['rig']
            and motion['revision']==weights['revision']==original['revision'],'Mismatched motion receipts')
    if repolish:
        # Only reopen the late strain gate. Missing geometry, a bad skeleton
        # and arbitrary failed tools must never enter this path.
        bind=work/'Binds'/'Local'/work.name
        report=bind/'fitcheck.json'
        require(report.is_file() and report.resolve()==report and (bind/'anchors.npz').is_file()
                and not (bind/'anchors.npz').is_symlink(),'Missing surface diagnostics')
        fit=r.read(report)
        checks=fit.get('checks',{})
        require(fit.get('key')==work.name and fit.get('kind')==original['rig']
                and fit.get('accepted') is False and checks.get('no widespread stretching') is False
                and all(checks.get(k) is True for k in ('surface','skeleton','weights','finite','seams'))
                and all(v is True for k,v in checks.items() if k!='no widespread stretching'),
                'Expected an isolated surface strain failure')
    return repolish


def motion_python(repolish):
    # The operator uses the system interpreter. Restoring a bind imports
    # pose -> anatomy -> cv2 directly, before any of the usual child tools.
    if not repolish:return sys.executable
    python=Path.home()/'code/TRELLIS.2/.venv/bin/python'
    require(python.is_file() and os.access(python,os.X_OK),'The rigging environment is unavailable')
    return str(python)


def recover_motion(work,dest,forge,r,original):
    """Reuse only verified camera and pose evidence. Rebuild final motion on CPU."""
    repolish=motion_source(work,original,r)
    for name in MOTION_FILES+('Expressions','Stunts','Concepts','fitting.pnf'):
        if name in MOTION_FILES or os.path.lexists(work/name):copy_source(work,name,dest,r)
    program="""from pathlib import Path
import sys
sys.path.insert(0,sys.argv[1])
import produce as P,production_checkpoint as pc
job=P.Production(P.read(Path('request.json')))
def offline(*a,**kw):raise RuntimeError('Need an existing recording')
job.gpu=job.draw=job.sculpt=offline
job.design()
previous=int(sys.argv[2])
if sys.argv[3]=='repolish':
    # A reference is deliberately deleted on settlement. Rebuild from the
    # original binding and recordings instead of transferring an old verdict.
    pc.restore_rehearsal_bind(job,previous)
    P.run(P.PY,P.HERE/'fitcheck.py',job.key)
    P.run(P.PY,P.HERE/'stream_solve.py','session.list','--recut','--report','rehearsal.json')
    report=P.read(Path('rehearsal.json'))
    slate=[Path(v).stem for v in Path('session.list').read_text().splitlines() if v]
    if (not report['recut'] or report['takes']!=len(slate)
        or sorted(row['take'] for row in report['rows'])!=sorted(slate)):
        raise ValueError('Incomplete rehearsal cut')
    job.review_recordings(repolish=True)
    if not pc.complete(job) or pc.surface_ready(job):
        raise ValueError('Missing rehearsal or stale surface')
    pc.write(Path('motion-reuse.json'),dict(**pc.signature(job),previous=previous,
             takes=len(slate),repolish=True))
else:
    pc.reuse_motion(job,previous,generator=P.GENERATOR)
"""
    env=dict(os.environ,CUDA_VISIBLE_DEVICES='-1',OPENBLAS_NUM_THREADS='1',OMP_NUM_THREADS='1')
    for name in ('NIGHT_RAPID','NIGHT_IMPORTED_PLATES','NIGHT_CAMERA_STATIONS','FAL_KEY'):env.pop(name,None)
    with (dest/'work.log').open('ab') as log:
        subprocess.run([motion_python(repolish),'-IBu','-c',program,str(forge),str(original['revision']),
                        'repolish' if repolish else 'recut'],
                       check=True,cwd=dest,env=env,stdin=subprocess.DEVNULL,stdout=log,stderr=log)
    proof=r.read(dest/'motion-reuse.json')
    require((proof.get('repolish') is True)==repolish
            and (dest/'surface-complete.json').exists()!=repolish,'Unexpected surface checkpoint')
    count=proof['takes']
    new=revision(forge/'produce.py')
    require(proof['previous']==original['revision'] and proof['revision']==new and
            0<count<=256 and r.read(dest/'binding.json')['id']==work.name,'Motion preflight mismatch')
    # Report actual reused recordings to the admin view. Do not carry over a
    # terminal state, previous timers, retry instructions or failed verdict.
    fields=('rig','attempt','repair','walking_legs','fit_checks','fit_diagnostics','surface_repair')
    films=original.get('films',count)
    if type(films) is not int or not count<=films<=256:films=count
    r.write(dest/'state.json',dict(stage='queue',message='Reviewing preserved motion',fraction=.915,
        revision=new,generator=original['generator'],films=films,tracked=count,planned=films,
        **{f:original[f] for f in fields if f in original}))


def prepare(root,settings,data,r):
    """Keep the failed generation under Repair until normal 3+3 retirement.

    Prepare on the same filesystem before moving the original. An interrupted
    handoff can finish its second rename on the next operator invocation.
    """
    jobs=root/'jobs'
    ticket=data['ticket']
    key=ticket['id']
    require(r.KEY.fullmatch(key),'Invalid skin ID')
    release=r.read(settings/'free.json')['release']
    require(re.fullmatch(r'forge-[0-9a-f]{20}-trellis[0-9]+',release),'Missing free worker')
    forge=root/release/'Tools/Forge'
    new=revision(forge/'produce.py')
    work=jobs/key
    stage=jobs/('.retry-'+key)
    stamp=dict(ticket=ticket,release=release,plate=data.get('plate',False))
    sculpt=data.get('sculpt')
    require(type(stamp['plate']) is bool,'Bad open-pose option')
    if sculpt is not None:
        require(not stamp['plate'] and type(sculpt) is int and sculpt in SAVED_SCULPTS,'Select one saved sculpt')
        stamp['sculpt']=sculpt
    rebinding=stamp['plate'] or sculpt is not None
    motion=data.get('motion',False)
    require(type(motion) is bool and not (motion and rebinding),'Select motion or a sculpt')
    if motion:stamp['motion']=True
    recordings=data.get('recordings',False)
    require(type(recordings) is bool and not (recordings and (rebinding or motion)),'Select only one retry source')
    if recordings:stamp['recordings']=True
    ready='.retry-prepared.json'
    apply=data['op']=='prepare'
    base=dict(revision=new)
    r.folder(jobs)
    with r.exclusive(jobs,directory=True):
        if apply:
            require(not r.claim_keys(settings),'A worker is busy')
            require(shutil.disk_usage(jobs).free>25<<30,'Not enough disk space')
        if stage.exists() and not work.exists() and apply:
            r.folder(stage)
            require(r.read(stage/ready)==stamp,'Unexpected partial handoff')
            prior=stage/'Repair'/'Previous'/key
            require(r.read(prior/r.RECEIPT)['stage']=='failed' and r.read(prior/'request.json')['id']==key,
                    'Incomplete handoff')
            stage.rename(work)
            r.sync(jobs)
        if (work/ready).exists() and not (work/r.RECEIPT).exists():
            require(r.read(work/ready)==stamp and (work/'binding.json').exists()==(rebinding or motion or recordings)
                    and (work/'recording-reuse.json').exists()==recordings
                    and (work/'motion-reuse.json').exists()==motion,
                    'Prepared request changed')
            require((work/'distribution').read_text()==release,'Wrong prepared release')
            require((work/'.first-outcome.json').is_file(),'Missing original outcome')
            origin(work,dict(revision=new),r)
            return dict(**base,prepared=True)
        original=assess(work,ticket,new,r)
        source=work if (work/'reference.jpg').is_file() else None
        if motion and original.get('failure')=='motion' and not source:
            source=motion_reference(work,r)
        base.update(old=original['revision'],source=not (work/r.CLEAN).exists(),photo=source is not None)
        require(base['photo'] or r.read(work/'request.json')['prompt'].strip()!=
                'Create an original playable character inspired by this reference.',
                'The original reference is required')
        if sculpt is not None:
            require(base['source'] and (work/f'build-{sculpt}.json').is_file(),'No retained sculpt receipt')
            base['sculpt']=sculpt
        if motion:
            motion_source(work,original,r)
            base['motion']=True
        if recordings:
            recording_source(work,original,r)
            base['recordings']=True
        if not apply:return base
        require(not stage.exists(),'Staging area already occupied')
        with r.exclusive(work/'entry.lock'),r.exclusive(work/'run.lock'):
            require(not r.claim_keys(settings),'A worker is busy')
            assess(work,ticket,new,r)
            stage.mkdir(mode=0o700)
            try:
                r.write(stage/'.first-outcome.json',origin(work,original,r))
                copy_source(work,'request.json',stage,r)
                # The old motion signature must match exactly before the
                # existing poller can take ownership of this temporary copy.
                if source is not None:copy_source(source,'reference.jpg',stage,r)
                (stage/'distribution').write_text(release)
                # Keep the original sealed asset receipts visible to the
                # existing retention sweep even if this fresh attempt fails.
                for i,(path,record) in enumerate(r.sculpts(work,root.parent/'sabin-assets').items()):
                    r.write(stage/f'interrupted-{i+1000}-{path.name}.json',record)
                previous=stage/'Repair'/'Previous'
                previous.mkdir(parents=True)
                if motion:
                    recover_motion(work,stage,forge,r,original)
                elif recordings:
                    recover_recordings(work,stage,forge,r,original)
                elif rebinding:
                    recover_plate(work,stage,forge,r,sculpt=sculpt)
                r.write(stage/ready,stamp)
                r.sync(stage)
                require(not r.claim_keys(settings),'A player arrived')
            except BaseException:
                # This is solely a temporary copy created by this invocation.
                shutil.rmtree(stage)
                raise
            work.rename(previous/key)
            r.sync(previous)
            stage.rename(work)
            r.sync(jobs)
    return dict(**base,prepared=True)


def worker(data):
    root=Path.home()/'demoBuild/prompts-night'
    sys.path.insert(0,str(root/'service'))
    import retention
    return prepare(root,Path.home()/'.config/promptknight',data,retention)


def remote(host,role,data):
    # All parameters travel over stdin. No credentials or player text in argv.
    code=Path(__file__).read_text().split('\nif __name__==')[0]
    code+='\nos.umask(0o077)\nprint(json.dumps('+role+'('+repr(data)+')))\n'
    command=('sudo -n -u promptknight ' if role=='server' else '')+'python3 -IB -'
    result=subprocess.run(['ssh','-T','-oBatchMode=yes','-oConnectTimeout=15',host,command],
                          input=code.encode(),stdout=subprocess.PIPE,check=True)
    return json.loads(result.stdout)


def main():
    from cloud import operator
    from workers import target
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('seq',type=int,help='The selected failed request sequence')
    parser.add_argument('--apply',action='store_true',help='Retry if both queues are still idle')
    poses=parser.add_mutually_exclusive_group()
    poses.add_argument('--open-pose',action='store_true',help='First verify and rebind preserved open-pose sculpt 8 on CPU')
    poses.add_argument('--sculpt',type=int,choices=SAVED_SCULPTS,help='Rebind a retained standard or alternate sculpt on CPU. Use --open-pose for 8')
    poses.add_argument('--motion',action='store_true',help='Re-cut a retained motion failure without new cameras')
    poses.add_argument('--recordings',action='store_true',help='Recheck a retained hammer failure on the original actor and films')
    args=parser.parse_args()
    host=operator('PK_DEPLOY_HOST')
    view=remote(host,'server',dict(op='inspect',seq=args.seq))
    if args.apply and not view['idle']:
        print('Studio busy. No change.')
        return
    ticket=view['ticket']
    outcome=remote(target('free'),'worker',dict(op='prepare' if args.apply else 'inspect',
                                                  ticket=ticket,plate=args.open_pose,sculpt=args.sculpt,motion=args.motion,
                                                  recordings=args.recordings))
    print('Studio idle',view['idle'],'revision checks',outcome)
    if args.apply and outcome.get('prepared'):
        reply=remote(host,'server',dict(op='admit',ticket=ticket))
        print('Queued for recovery' if reply['queued'] else 'A player arrived. Ready for a later idle window.')


if __name__=='__main__':main()
