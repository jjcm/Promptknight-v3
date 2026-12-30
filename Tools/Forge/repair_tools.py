"""Local repair operations. No interpolated instructions or direct writes from a model."""
from pathlib import Path

from courier import read
import production_checkpoint as checkpoint

# Two new seeds per operation. These slots never alias the four ordinary
# attempts or the six radial attempts. Retry receipts keep their old IDs.
EXTRA={'new_sculpt':(6,7),'open_pose':(8,9),'clear_face':(10,11)}
LIMIT=12
SWINGS={'swing_side':3,'swing_arc':4}
HOLDS=('forward_hold','low_hold','fold_margin')
VIEW={
 'open_pose':('Model sheet pose for this exact character. Show a single clear silhouette, all tips visible. '
              'Leave clean white gaps between each limb and the body and between each pair of limbs. '
              'Keep the whole head and every foot inside the image.'),
 'clear_face':('Model sheet for this exact character with the face at camera height, unobstructed by props, '
               'even frontal light, crisp eyelids and distinct pupils where the design has eyes. '
               'Keep the full body and all extremities visible.'),
}
HANDS=(' Upper arms angle slightly away from the sides. Lower arms hang clear of the waist. '
       'One relaxed hand per arm in open space. Keep accessories attached away from both hands. '
       'The feet stand apart with the toes visible.')


def caption(profile,kind,text):
    if profile not in VIEW:return text
    return VIEW[profile]+(HANDS if kind=='biped' else '')+' '+text


def not_filmed(job):
    return not any(p.exists() for p in (Path('binding.json'),Path('tracking.json'),Path('fitting.pnf'),
                                         Path('motion-complete.json'),job.runfolder/'films',Path('Fal')/'queue.json'))


def redraw(P,job,profile):
    """Only replace failed concepts before any mesh attempt or film."""
    import studio_frame
    if (profile not in studio_frame.PROFILES or not not_filmed(job) or
        any(Path(p).exists() for p in ('choices.json','declined.json','Attempts')) or
        not Path('Plates/rejected.json').is_file() or not Path('spec.json').is_file()):
        raise ValueError('No verified silhouette rejection')
    work=alternate_book(P,job,profile)
    book=read(work/'choices.json')
    order=book['order']
    if not order or any(type(i)!=int or not 1<=i<=3 for i in order) or len(set(order))!=len(order):
        raise ValueError('Invalid replacement slate')
    for i in order:
        if type(book['plates'][str(i)].get('seed'))!=int:raise ValueError('Invalid drawing seed')
        for suffix in ('.png','.txt','.json'):
            part=Path('Concepts')/(str(i)+suffix)
            P.copy(work/part,part)
            if P.sha(part)!=P.sha(work/part):raise ValueError('Incomplete drawing')
    checkpoint.write(Path('choices.json'),dict(book,redraw=profile))


def alternate_book(P,job,profile):
    work=Path('Repair')/profile
    work.mkdir(parents=True,exist_ok=True,mode=0o700)
    for part in ('request.json','spec.json','reference.jpg','Repair/guide.png','Repair/guide.json'):
        source=Path(part)
        copy=work/part
        if not source.exists():
            if copy.exists() or part in ('request.json','spec.json'):raise ValueError('Missing repair input')
            continue
        if source.is_symlink() or source.parent.is_symlink() or copy.is_symlink():raise ValueError('Invalid repair input')
        if not copy.exists():P.copy(source,copy)
        if P.sha(source)!=P.sha(copy):raise ValueError('Different repair input')
    if not (work/'choices.json').is_file():
        job.draw(work,profile)
    if (work/'declined.json').exists() or read(work/'spec.json')!=read(Path('spec.json')):
        raise ValueError('Unverified alternate')
    return work


def alternatives(P,job,profile):
    """A new plate is a separately seeded rendering of the original approved spec.

    Keep every previous input and build receipt. Resume a partial operation
    in its reserved directory. Never mix the new plates into the first slate.
    """
    if profile not in EXTRA or Path('binding.json').is_file():return
    if not not_filmed(job) or Path('declined.json').exists():raise ValueError('Already bound or declined')
    if profile=='new_sculpt':
        book=job.choices
        offset=0
    else:
        work=alternate_book(P,job,profile)
        book=read(work/'choices.json')
        offset=10 if profile=='open_pose' else 20
    order=book['order']
    if not order or any(type(x)!=int or not 1<=x<=5 for x in order):
        raise ValueError('Invalid alternate drawing')
    job.supplemental={}
    for rank,attempt in enumerate(EXTRA[profile]):
        choice=order[rank%len(order)]
        seed=book['plates'][str(choice)]['seed']
        if offset:
            for suffix in ('.png','.txt'):
                source=work/'Concepts'/(str(choice)+suffix)
                target=Path('Concepts')/(str(choice+offset)+suffix)
                if not target.exists():P.copy(source,target)
                if P.sha(source)!=P.sha(target):raise ValueError('Candidate changed on resume')
            seed+=7963*(rank//len(order))
        else:
            # All four originals may refer to just one usable drawing.
            seed+=7963*attempt
        job.supplemental[attempt]=(choice+offset,seed)


def extra_swing(P,job,operation):
    """Film the missing strike using the same host, lane and reserved video budget."""
    if operation not in SWINGS:return
    number=SWINGS[operation]
    cue=job.runfolder/'cues'/('swing_v%d.json'%number)
    sheet=Path('hammer.list')
    job.update('track','Filming a clearer hammer strike',.915)
    P.run(P.PY,P.HERE/'mallet.py',job.key,'--number',number,'--list',sheet)
    if sheet.read_text().splitlines()!=[str(cue)]:raise ValueError('Unexpected repair list')
    if job.camera_pool is job:
        # Rapid.corrections goes through the same fal ledger as the first
        # wave. Its cumulative shot cap, receipt checks and resume rules
        # still apply to each of these two named tool shots.
        job.corrections(sheet,number)
    else:
        if P.os.environ.get("NIGHT_RAPID")=="1":
            raise RuntimeError("No dedicated camera for rapid repair")
        local=P.Production(job.request)
        local.guard=job.guard
        local.free_worker=job.free_worker
        local.kind=job.kind
        local.update=job.update
        with local.camera_stage():
            local.corrections(sheet,number)
    P.run(P.PY,P.HERE/'hammer_review.py',job.key)
    result=read(job.runfolder/'hammer.json')
    job.note_swing(result)
    if not result.get('count'):job.swing_failure(result)
