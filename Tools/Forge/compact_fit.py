"""An alternative *initial* surface bind for short, broad bipeds.

Find the hands and feet on a welded copy. Grow along connected sleeves and
trousers. A cuff, tail or belly several millimetres from a hand does not get
to move with the hand just because it is nearby in the rest pose.
"""
import numpy as np
from scipy import sparse
from scipy.sparse.csgraph import connected_components,dijkstra


def low_tail(v,spec):
    """Find a level pair of outstretched hands above an asymmetric tail.

    Use only a calibrated front-facing sculpt. A rear appendage can reach
    past a glove and share the boot's height. Require evidence for both
    real soles and one lateral sweep before replacing the whole-body yaw.
    """
    import silhouette_cue
    if not silhouette_cue.one_tail(spec) or 'yaw' in spec or spec.get('landmarks'):return
    h=np.ptp(v[:,2])
    if not h>0:return
    rows=v/h
    rows[:,2]-=rows[:,2].min()
    x,y,z=rows.T
    band=rows[(z>.324)&(z<.70)]
    if len(band)<160:return
    def middle(points,cut=.04):
        return np.quantile(points,[cut,1.-cut],axis=0).mean(axis=0)
    left=band[band[:,1]<band[:,1].min()+.083]
    right=band[band[:,1]>band[:,1].max()-.083]
    if min(len(left),len(right))<32:return
    lo,hi=middle(left),middle(right)
    if (not .76<hi[1]-lo[1]<1.45 or abs(hi[0]-lo[0])>.021 or
            abs(hi[2]-lo[2])>.038):return
    cx,cy,_=.5*(hi+lo)
    feet=(z<.126)&(abs(y-cy)<.192)&(abs(x-cx)<.19)
    if any((feet&(z<.084)&(s*(y-cy)>.02)).sum()<32 for s in (-1,1)):return
    foot=middle(rows[feet],.078)
    if abs(foot[0]-cx)>.088 or abs(foot[1]-cy)>.042:return
    rear=(x<foot[0]-.186)&(z<.312)
    if rear.sum()<64 or not np.any(rear&(x<foot[0]-.32)):return
    sides=sorted(np.count_nonzero(rear&(s*(y-cy)>.22)) for s in (-1,1))
    if sides[1]<64 or sides[0]>.09*sides[1]:return
    return h*np.array([foot[0],cy])


def landmark_view(m,h):
    """Index torso triangles in a temporary view. Keep the full render mesh."""
    v=m['v']
    keep=(v[:,2]>.312*h)|(v[:,0]>-.186*h)
    f=m['f']
    sub=(np.cumsum(keep)-1)[f[keep[f].all(axis=1)]]
    return v[keep],sub


def ramp(x):
    x=np.clip(x,0.,1.)
    return x*x*(3-2*x)


def chain(a,out,mass,names,along,levels):
    # Adjacent cross-fades. The transitions on either side of an elbow
    # share the elbow rather than mixing in a third arm segment.
    remaining=mass
    for name,(center,width) in zip(names,levels):
        nxt=mass*ramp((along-center)/width+.5)
        out[:,a.index[name]]+=np.maximum(0.,remaining-nxt)
        remaining=nxt
    out[:,a.index[names[-1]]]+=remaining


def proportions(aux,h):
    d=aux.get('torso')
    if (not d or 'wing_mount' in d or 'case' in d or
            'hinges' in d or 'breast' in d):return
    hip=aux['hipZ']/h
    sh=d['shoulder']/h
    pit=d['pit']/h
    seam=d['seam']/h
    if not (.20<hip<.38 and hip+.16<sh<.72 and .197<seam<.322 and
            .277<d['depth']/h<.63 and hip<pit<sh):return
    return hip,sh,pit,seam


def shoulder_reach(rig):
    """Both forearms together must span the chest to grip a common rail."""
    h=rig.size[2]
    if not proportions(rig.aux,h):return
    lengths=[]
    for side in 'RL':
        chain=np.array([rig.p[key+side] for key in ('shoulder','elbow','wrist','palm')])
        lengths.append(np.linalg.norm(np.diff(chain,axis=0),axis=1).sum())
    span=np.linalg.norm(rig.p['shoulderR']-rig.p['shoulderL'])
    if min(lengths)<=0. or min(lengths)<max(lengths)*.84:return
    body=rig.aux['torso']
    # The far hand has to cross the chest *and* travel down the rail.
    # A suit can block the stock well before it is as wide as both arms.
    # Limit this earlier trigger to a deep, broad torso with short arms.
    broad=(body['seam']>.212*h and body['depth']>.34*h and
           span>.51*h and max(lengths)<.43*h)
    ratio=.737 if broad else (.845 if rig.aux.get('low_tail') else 1.04)
    if not span>sum(lengths)*ratio:return
    x,y,z=rig.v.T
    center=(np.abs(y)<.105*h)&(z>rig.aux['hipZ'])&(z<rig.aux['shoulderZ'])
    if np.count_nonzero(center)<80:return
    front=np.quantile(x[center],.98)-rig.p['chest'][0]
    if not (.106 if broad else .138)*h<front<.345*h:return
    rig.aux['torso']['close_hold']=float(np.clip(front+.108*h,.338*h,.410*h))


def dropped_arms(a):
    """Recognize low palms separated by air from a narrow trunk on BOTH sides.

    Only the weight retry calls this. Do not infer a new arm length, change
    the existing joints or widen the scope of the weapon reach correction.
    """
    d=a.aux.get('torso')
    if (not d or a.kind!='biped' or a.spec.get('landmarks') or a.spec.get('winged') or
            set(d)&{'wing_mount','hinges','case','hanging','breast','sleeve_front'} or
            set(a.aux)&{'low_tail','rear_mount','drape','collar','centaur','claws'}):return
    h=a.h
    hip,sh,pit,seam=(v/h for v in (a.aux['hipZ'],d['shoulder'],d['pit'],d['seam']))
    if not (.135<seam<=.197 and .20<hip<.38 and hip+.16<sh<.74
            and .27<d['depth']/h<.6 and hip+.12<pit<sh):return
    v=np.unique((a.surface()['v']/h).round(6),axis=0)
    y,z=v[:,1],v[:,2]
    hands=[]
    for side,sign in [('L',-1),('R',1)]:
        k=sign*y
        palm=a.at('palm'+side)*np.array([1.,sign,1.])/h
        if not (hip-.105<palm[2]<min(hip+.12,pit-.065) and
                seam+.146<palm[1]<seam+.336):return
        # Require the same separation in adjacent cuts. An isolated spike,
        # a gap between UV charts or a single stray hole is insufficient.
        gaps=[]
        for level in palm[2]+np.array([-.028,0.,.028]):
            band=np.sort(k[(k>0)&(np.abs(z-level)<.014)])
            if len(band)<48:continue
            idx=np.flatnonzero((np.diff(band)>.035)&(band[:-1]>seam-.07)&
                              (band[:-1]<seam+.065)&(band[1:]<palm[1]+.012))
            if any(16<=i<len(band)-17 for i in idx):gaps.append(level)
        if len(gaps)<2 or min(np.diff(gaps))>.04:return
        hands.append(palm)
    if np.max(np.abs(hands[0]-hands[1]))>.06:return
    return hip,sh,pit,seam


def predict(a):
    h=a.h
    if a.kind!='biped':return
    bounds=proportions(a.aux,h)
    dropped=bounds is None
    if dropped:
        bounds=dropped_arms(a)
        if bounds is None:return
    hip,sh,pit,seam=bounds
    low_tail=a.aux.get('low_tail')
    hanging=dropped or 'hanging' in a.aux['torso']
    deep=(not hanging and not low_tail and seam>.21 and a.aux['torso']['depth']>.4*h)
    m=a.surface()
    v,inv=np.unique((m['v']/h).round(6),axis=0,return_inverse=True)
    inv=inv.ravel()
    t=inv[m['f']]
    x,y,z=v.T
    edges=np.column_stack([t.ravel(),np.roll(t,-1,axis=1).ravel()])
    edges=np.unique(np.sort(edges,axis=1),axis=0)
    edges=edges[edges[:,1]!=edges[:,0]]
    edges=np.vstack((edges,edges[:,::-1]))
    lengths=np.linalg.norm(v[edges[:,0]]-v[edges[:,1]],axis=1)
    n=len(v)
    g=sparse.csr_matrix((lengths,edges.T),shape=(n,n))
    def region(active,key):
        if not active.any():return
        _,groups=connected_components(g[active][:,active],directed=False)
        close=np.linalg.norm(v[active]-a.at(key)/h,axis=1)<.068
        if close.sum()<16:return
        count=np.bincount(groups[close])
        if count.max()<.78*close.sum():return
        touched=active.copy()
        touched[active]=groups==count.argmax()
        if touched.sum()<.009*n:return
        return touched
    def distance(start):
        return dijkstra(g,directed=True,indices=np.flatnonzero(start),min_only=True,limit=1.2)
    def sleeve(side,s):
        # Pass a plane between the sleeve and the hip. Require a
        # connected wrist projecting beyond it on each side.
        k=s*y
        outside=k>seam+.023
        if low_tail:outside&=(z>hip-.075)&(x>-.209)
        distal=region(outside,'palm'+side)
        finger_floor=max(hip-.182,.113) if hanging else hip-.12
        if distal is None or z[distal].min()<finger_floor:return
        hand=a.at('palm'+side)/h
        if hand[1]*s<seam+.146:return
        outer=distal&(k>seam+.074)
        if outer.sum()<44:return
        anchor=(k<seam-.077)|(z<pit-.082)|(x<-.15)
        if low_tail:anchor=(k<seam-.077)|(z<min(hip-.082,pit-.142))|(x<-.22)
        if hanging:
            # A dropped hand may extend lower than the hips. Only use low
            # points on the torso side of the split as body seeds.
            anchor=(k<seam-.079)|((z<pit-.076)&(k<seam+.01))|(x<-.177)|(z>sh+.075)
        if (outer&anchor).any():return
        away=distance(outer)
        core=distance(anchor)
        reach=np.clip(away,0,1)
        leave=np.clip(core,0,1)
        gate=ramp(.5+(leave-reach-.031)/.373)
        gate[~np.isfinite(away)]=0
        floor=min(pit-.158,hip-.139) if low_tail else pit-.158
        if hanging:floor=.09
        gate*=ramp((z-floor)/.136)
        if deep:
            # A low cuff can be below the pit yet well outside the body.
            # Only trust the surface island which reaches the measured palm.
            # This prevents a fifth, spinal influence from tearing the wrist.
            gate=np.maximum(gate,ramp((k-seam-.010)/.126)*distal*ramp((z-floor+.045)/.082))
        # Keep the cuff of a disconnected glove with its hand.
        if np.mean(gate[outer])<.86:return
        return gate
    def trouser(side,s):
        # Segment the boot below the pelvis. This avoids assigning a
        # wide tail, a saddlebag or the jacket hem to the hip.
        bottom=(s*y>.002)&(z<hip*.44)
        if low_tail:bottom&=(s*y>.015)&(x>-.125)&(s*y<.22)
        if hanging:bottom=(s*y>.014)&(z<hip*.41)&(x>-.145)&(s*y<.209)
        boot=region(bottom,'ankle'+side)
        if boot is None or z[boot].min()>.04:return
        root=a.at('hip'+side)/h
        pelvis=(z>hip+.037)|(s*y<-.022)|(x<root[0]-.158)
        if np.any(pelvis&boot):return
        foot=distance(boot)
        trunk=distance(pelvis)
        diff=np.minimum(trunk,1.)-np.minimum(foot,1.)
        gate=ramp(.5+(diff+.043)/.30)
        gate[~np.isfinite(foot)]=0
        gate*=ramp((hip+.065-z)/.14)
        gate*=ramp((x-root[0]+.215)/.163)
        gate*=ramp((s*y+.025)/.067)
        if deep:
            # Keep the underside projecting beyond the boots on the pelvis.
            # The ankle, sole and toes keep their support even on a big shoe.
            toe=a.at('toe'+side)[0]/h
            front=max(.033,toe-.025)
            gate*=1.-ramp((x-front)/.132)*ramp((z-.061)/.066)
        if low_tail:
            # The lips of a boot and loose fur islands at the toe need to
            # stay with the foot. Do not let the swept tail own a sole.
            from scipy.spatial import cKDTree
            close=(s*y>.03)&(s*y<.228)&(x>-.155)&(z<.112)
            dist=cKDTree(v[boot]).query(v[close])[0]
            gate[close]=np.maximum(gate[close],ramp((.043-dist)/.025))
        return gate
    w=np.zeros((n,len(a.names)),dtype=float)
    for side,s in [('L',-1),('R',1)]:
        arm=sleeve(side,s)
        leg=trouser(side,s)
        if arm is None or leg is None:return
        elbow=s*a.at('elbow'+side)[1]/h
        wrist=s*a.at('wrist'+side)[1]/h
        palm=s*a.at('palm'+side)[1]/h
        if not seam+.042<elbow<wrist-.04 or palm<=wrist+.005:return
        chain(a,w,arm,['shoulder'+side,'elbow'+side,'wrist'+side,'palm'+side],y*s,
              [(elbow,.162),(wrist-.018,.081),(palm-.009,.052)])
        knee=a.at('knee'+side)/h
        ankle=a.at('ankle'+side)/h
        flex=ramp((knee[2]-z)/.153+.5)
        low=ramp((ankle[2]-z)/.093+.56)
        end=ramp((x-ankle[0]-.009)/.083)
        for key,factor in [('hip',1-flex),('knee',flex*(1-low)),
                           ('ankle',flex*low*(1-end)),('toe',flex*low*end)]:
            w[:,a.index[key+side]]=leg*factor
    remain=np.maximum(0.,1.-w.sum(1))
    # Use the length of this torso to make *non-overlapping* transitions.
    neck=a.aux['torso']['collar']/h
    collar=[(neck-.041,.12),(neck+.036,.095)] if hanging else [(neck-.066,.118),(neck+.006,.09)]
    chain(a,w,remain,['pelvis','waist','chest','neck','head'],z,
          [(hip+.012,.17),(hip+.134,.158),*collar])
    # Clipped nearest-neighbour diffusion on the *surface*, never through
    # a hollow cuff. Keep chart copies tied all the way to quantization.
    w/=np.maximum(w.sum(1,keepdims=True),1.e-9)
    g.data=1./np.maximum(g.data,.002)
    N=sparse.diags(1./np.maximum(g@np.ones(n),.01))@g
    first=w.copy()
    for _ in range(13):w=.18*first+.82*(N@w)
    return w[inv]


def rebind(a):
    weights=predict(a)
    if weights is None or not np.isfinite(weights).all():return False
    j=np.argsort(-weights,axis=1,kind='stable')[:,:4]
    w=np.take_along_axis(weights,j,axis=1)
    if np.min(w.sum(1))<.88:return False
    m=a.surface()
    m['joints'][:]=j
    m['weights'][:]=w/w.sum(1,keepdims=True)
    return True
