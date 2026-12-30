"""Refit a rigid cabinet with hanging sleeves before the first camera pass.

Below each armpit a hand may almost touch the cabinet. It can be closer to
the door than to its own elbow. Separate the three pieces by walking along
the surface. Use position to measure the chain only after checking the gap.
All measurements are fractions of the height of the standing character.
"""
from types import SimpleNamespace

import numpy as np
from scipy.sparse import csr_matrix
from scipy.sparse.csgraph import connected_components,dijkstra


def curve(t):
    s=np.clip(t,0.,1.)
    return s*s*(3.-2.*s)


def measure(points,side):
    x,y,z=points.T
    chains=[]
    for sign in (1.,-1.):
        u=y*sign
        band=u>side+.046
        if band.sum()<750:return
        bottom,top=np.quantile(z[band],[.006,.996])
        length=top-bottom
        if not (.365<length<.554 and .21<bottom<.425 and .64<top<.849):return
        if not .146<np.quantile(u[band],.989)-side<.28:return
        locations=[]
        # From top to bottom, locate the socket, rear of the bent elbow,
        # wrist and front of the glove. The last two share a cross section.
        for fraction,across,inout in ((.854,.63,.04),(.49,.57,-.22),(.19,.59,-.165),(.202,.49,.21)):
            level=bottom+length*fraction
            region=(np.abs(z-level)<.017)&(u>side+.006)
            if np.count_nonzero(region)<95:return
            low,high=np.quantile(x[region],[.045,.955])
            far=np.quantile(u[region],.968)
            if not .079<high-low<.271:return
            locations.append([.5*(low+high)+(high-low)*inout,side+across*(far-side),level])
        chains.append(np.array(locations))
    if np.max(abs(chains[0]-chains[1]))>.016:return
    arm=np.mean(chains,axis=0)
    upper,lower,hand=np.linalg.norm(np.diff(arm,axis=0),axis=1)
    if (.11<upper<.23 and .09<lower<.23 and .03<hand<.111 and .64<lower/upper<1.47):
        return arm


def graph(m,height):
    # Use the same position identity as the seam check. All splits of one
    # vertex will receive identical joint indices and weights at export.
    _,first,ids=np.unique(np.round(m['v']*500.),axis=0,return_index=True,return_inverse=True)
    ids=ids.ravel()
    faces=ids[m['f']]
    pairs=np.c_[faces.ravel(),np.roll(faces,1,axis=1).ravel()]
    edges=np.unique(np.sort(pairs,axis=1),axis=0)
    left,right=edges[edges[:,0]!=edges[:,1]].T
    v=(m['v'][first]/height).astype('d')
    lengths=np.linalg.norm(v[left]-v[right],axis=1)
    net=csr_matrix((lengths,(left,right)),shape=(len(v),len(v)))
    return v,ids,net+net.T


def sleeves(v,net,side,top):
    if connected_components(net,return_labels=False)!=1:return
    _,y,z=v.T
    low=z<top-.133
    count,label=connected_components(net[low][:,low])
    if count!=3:return
    ids=np.flatnonzero(low)
    parts=sorted((ids[label==i] for i in range(3)),key=lambda p:y[p].mean())
    left,core,right=parts
    if (min(len(left),len(right))<140 or not .65<len(left)/len(right)<1.54
            or len(core)<2*(len(left)+len(right)) or z[core].min()>.02
            or not .21<z[left].min()<.425 or abs(z[left].min()-z[right].min())>.033
            or min(-y[left].max(),y[right].min())<side-.028
            or np.abs(y[core]).max()>side+.047):return
    glove=np.zeros(len(v),bool)
    glove[left]=glove[right]=True
    # Below the open gap each component has a clear owner. At the shared
    # shoulder, compare distance along the mesh to unambiguous seeds.
    outside=np.abs(y)-side
    cuff=glove&(z<top-.21)
    face=(outside<-.016)&(z>=top-.21)
    if not cuff.any() or not face.any():return
    def distance(mask):
        return dijkstra(net,indices=np.flatnonzero(mask),min_only=True)
    to_arm=distance(cuff|((outside>.097)&(z<top-.058)))
    to_door=distance(face|((z<top-.21)&low&~glove))
    shoulder=curve((to_door-to_arm+.205)/.66)
    fixed=curve((top-.125-z)/.185)
    return shoulder*(1.-fixed)+fixed*glove


def propose(a):
    import torso
    if a.kind!='biped' or a.spec.get('landmarks') or a.spec.get('winged'):return
    if set(a.aux)-{'torso','shoulderZ','crotch','hipZ','headZ','grip','stature','crouch_space'}:return
    d=a.aux.get('torso') or {}
    if 'case' not in d or set(d)-{'case','width','depth','socket','seam','cap','collar','pit','shoulder'}:return
    side=d['width']/a.h
    if not (.218<side<.33 and .27<a.aux['hipZ']/a.h<.35):return
    # The original solution placed the elbow too low and left almost no
    # forearm. Long straight sleeves already have a different assignment.
    if any(not 0<a.length('wrist'+s)<.62*a.length('elbow'+s) for s in 'RL'):return
    m=a.surface()
    if 'bind_vital' in m:return
    arm=measure(torso.silhouette(m['v'],m['f'])/a.h,side)
    if arm is None:return
    v,ids,net=graph(m,a.h)
    gain=sleeves(v,net,side,arm[0,2])
    if gain is not None:return arm,v,ids,net,gain


def paint(a,arm,v,ids,net,gain):
    x,y,z=v.T
    socket,node,wrist,palm=arm
    hip=a.aux['hipZ']/a.h
    top=socket[2]
    # Blend across the pelvis into each short boot. The deep crouch
    # otherwise folds the lower corners of the door into the ankles.
    body=curve((z-.08)/(hip-.08-.022))
    chest=curve((z-hip-.047)/.209)
    head=curve((z-top+.11)/.222)
    w=np.zeros((len(v),len(a.names)))
    shell=(1.-gain)*body
    w[:,a.index['pelvis']]=shell*(1.-chest)
    w[:,a.index['chest']]=shell*chest*(1.-head)
    w[:,a.index['head']]=shell*chest*head
    def unit(u):
        n=np.linalg.norm(u)
        if n<1.e-6:raise ValueError('zero arm axis')
        return u/n
    fore=unit(wrist-node)
    joint=unit(unit(node-socket)+fore)
    for s,sign in (('R',1),('L',-1)):
        # Shoulder and wrist spans overlap slightly at the inside elbow.
        local=v*[1.,sign,1.]
        bend=curve((local-node)@joint/.154+.54)
        tip=curve((local-wrist)@fore/.135+.54)
        amount=gain*(sign*y>0)
        w[:,a.index['shoulder'+s]]=amount*(1.-bend)
        w[:,a.index['elbow'+s]]=amount*bend*(1.-tip)
        w[:,a.index['wrist'+s]]=amount*bend*tip*.41
        w[:,a.index['palm'+s]]=amount*bend*tip*.59
        boot=(1.-gain)*(1.-body)*curve((sign*y+.064)/.128)
        shin=curve((a.at('knee'+s)[2]/a.h+.087-z)/.17)
        foot=curve((a.at('ankle'+s)[2]/a.h+.083-z)/.109)
        toe=curve((x-a.at('toe'+s)[0]/a.h+.074)/.086)
        w[:,a.index['hip'+s]]=boot*(1.-shin)
        w[:,a.index['knee'+s]]=boot*shin*(1.-foot)
        w[:,a.index['ankle'+s]]=boot*shin*foot*(1.-toe)
        w[:,a.index['toe'+s]]=boot*shin*foot*toe
    neighbors=net.copy()
    neighbors.data.fill(1.)
    neighbors=neighbors.multiply(1./neighbors.sum(1)).tocsr()
    band=(curve((z-hip+.084)/.05)*curve((top+.24-z)/.10))[:,None]
    for _ in range(10):w+=.68*band*(neighbors@w-w)
    for _ in range(5):w=.4*w+.6*(neighbors@w)
    best=np.argsort(-w,axis=1,kind='stable')[:,:4]
    weights=np.take_along_axis(w,best,axis=1)
    mass=weights.sum(1,keepdims=True)
    if not np.all(mass>.8):raise ValueError('ambiguous sleeve weights')
    return best[ids].astype('u1'),(weights/mass)[ids].astype('f')


def rebuild(a,fit,target):
    import anatomy,crouch_space
    arm=fit[0]
    shoulder=arm[0]
    h=a.h
    collar=shoulder.copy()
    collar[1]=.038
    collar[2]+=.004
    for s,sign in (('R',1.),('L',-1.)):
        for joint,loc in zip(('clavicle','shoulder','elbow','wrist','palm'),(collar,*arm)):
            a.p[a.index[joint+s]]=loc*[1.,sign,1.]*h
    a.meta['rest']=a.p.tolist()
    a.aux['shoulderZ']=float(shoulder[2]*h)
    a.aux['grip']=[float(np.linalg.norm(arm[3]-arm[2])*h)]*2
    d=a.aux['torso']
    d.update(socket=float(shoulder[1]*h),shoulder=a.aux['shoulderZ'],elbow_turn=.76,
             case=float(np.clip(d['case']-.08*h,.295*h,.334*h)))
    joints,weights=paint(a,*fit)
    with np.load(a.folder/'surface.npz',allow_pickle=False) as original:
        m=dict(dict(original),joints=joints,weights=weights)
    a.aux.pop('crouch_space',None)
    room=crouch_space.room(a.names,a.p,a.aux,h,m)
    if not room:return False
    a.aux['crouch_space']=room
    rig=SimpleNamespace(info=lambda:a.meta,bind=a.p,parent=a.parent,size=a.size,names=a.names)
    anatomy.save(m,rig,target)
    return True
