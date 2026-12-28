"""Training budgets for local TRELLIS.2 readers on Sabin."""
from dataclasses import dataclass
import math


def floating_landmarks(family,base,current):
    """Only the stiff and soft names of the same lower pivot can transfer."""
    if family!='hover':return False
    # floatrig.install gives both nodes the same rest position, parent
    # and mesh weights. Each target still learns its own motion.
    order=['pelvis','chest','head','crest','motor','finR0','finR1','finR2',
           'finL0','finL1','finL2','tail0','tail1','tail2','nose','faceL','faceR','rim']
    return list(base)==order and list(current)==order[:4]+['keel']+order[5:]


@dataclass(frozen=True)
class Schedule:
    name:str
    batch:int
    main:int
    extra:int
    backbone:float
    head:float
    quality:tuple
    workers:int

    def steps(self,epoch,iteration,length):
        if not (0<=epoch<self.main+self.extra and 0<=iteration<length):raise ValueError('Outside schedule')
        step=length*epoch+iteration+1
        if epoch<self.main:
            warm=31 if self.name=='short' else max(25,int(.65*length))
            gain=min(step/warm,1.)*(.53+.47*math.cos(math.pi*step/(length*self.main)))
        else:
            # A difficult subject gets more observations before publishing.
            # Start with a short recovery and decay to the original floor.
            i=step-length*self.main
            gain=(.06+.37*min(i/22.,1.))*(.57+.43*math.cos(math.pi*i/(length*self.extra)))
        return self.backbone*gain,self.head*gain

    def enough(self,epoch,scores,p95):
        if epoch+1<(2 if self.name=='short' else 5):return False
        return (set(scores)=={'front','side'} and all(math.isfinite(q) and q>=0 for q in (*scores.values(),p95))
                and max(scores.values())<self.quality[0] and p95<self.quality[1])

    def selection(self,epoch,scores,p95):
        # Prefer a checkpoint that cleared BOTH criteria. An earlier miss
        # with a smaller weighted average must never undo the first pass.
        if not all(math.isfinite(v) and v>=0 for v in (*scores.values(),p95)) or set(scores)!={'front','side'}:
            return (True,math.inf)
        return (not self.enough(epoch,scores,p95),max(scores.values())+.21*p95)


def persistent_biped_error(family,policy,plan,history):
    """Switch a badly missed automatic biped to the normal full fit sooner.

    The short recipe never publishes if it misses. If the same view is
    far outside both quality targets on two consecutive passes, skip
    three more short attempts. Keep the full family reader, its schedule
    and its acceptance criteria intact. Other rigs need different curves.
    """
    if (family!='people' or policy!='auto' or len(history)!=2 or
            plan!=choose('people','short')):return False
    mean_limit,tail_limit=plan.quality
    views={'front','side'}
    for i,entry in enumerate(history):
        if not isinstance(entry,dict) or entry.get('epoch')!=i:return False
        means=entry.get('means')
        tail=entry.get('p95')
        if not isinstance(means,dict) or set(means)!={'front','side'}:return False
        if any(type(v) not in (float,int) or not math.isfinite(v) or v<0
               for v in (*means.values(),tail)):return False
        if tail<1.5*tail_limit:return False
        views.intersection_update(k for k,x in means.items() if x>=1.6*mean_limit)
    return bool(views)


def choose(family,mode='reference',epochs=None,batch=None):
    if mode not in ('short','reference','auto'):raise ValueError('Unknown training mode')
    tested={'people':(3,2.25,5.),'coils':(5,3.12,7.4),'serpent':(5,2.83,6.1),
            'legs6':(5,2.25,5.),'legs8':(5,2.25,5.)}
    # A good static landmark score can mask a bad fall in the long-bodied
    # cast. Keep the short serpent recipe opt-in for repeatable experiments.
    # An eight-arm rig can still be improving at the end of the seventh
    # pass. Keep its optimizer state and use a wider recovery window. The
    # primary five passes and the early exit criteria are unchanged.
    extra=5 if mode=='auto' and family=='coils' else 2
    if mode=='auto':mode='short' if family in ('people','coils') else 'reference'
    if mode=='short':
        if family not in tested:raise ValueError('No short schedule for this family')
        if epochs or (batch and batch!=16):raise ValueError('Use the calibrated batch and epoch count')
        main,mean,p95=tested[family]
        return Schedule(mode,16,main,extra,.000018,.00051,(mean,p95),13)
    return Schedule(mode,batch or 32,epochs or 9,0,.000011,.00032,(2.25,5.),8)
