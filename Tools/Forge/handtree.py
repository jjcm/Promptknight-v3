"""Find separated fingers on a relaxed, open glove.

Intersect the skin's welded triangle graph with spheres about the wrist.
Five disconnected lobes that persist over several increasing radii give
the thumb, four fingertips and the webs between them. This also locates
the wrist on a wide fan where the farthest lateral point is a fingertip.
"""
from pathlib import Path
import json
import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial.distance import cdist


def unit(x):
    return x/max(1.e-8,np.linalg.norm(x))


def bounds(x,q=.028):
    return np.quantile(x,[q,1.-q],axis=0)


def _separation(graph,coords,distance,reach):
    """Follow a short thumb until the webbing between fingers resolves.

    A thin hollow glove may have two complete mesh shells. Use one only
    when their surfaces genuinely coincide. The rig later paints both.
    """
    ids=np.arange(len(distance))
    total,island=connected_components(graph,directed=False)
    if total>1:
        sizes=np.bincount(island)
        top=np.argsort(-sizes)[:2]
        if sizes[top[1]]>.58*sizes[top[0]] and sizes[top].sum()>.92*len(ids):
            from scipy.spatial import cKDTree
            fronts=[ids[island==t] for t in top]
            def near(a,b):
                d=cKDTree(coords[a]).query(coords[b])[0]/reach
                return np.median(d)<.054 and np.quantile(d,.95)<.094
            if near(*fronts) and near(*fronts[::-1]):ids=fronts[0]
    runs=[]
    thumb=None
    persistent=0
    for ratio in np.linspace(.398,.78,35):
        select=ids[distance[ids]>=reach*ratio]
        if len(select)<61:continue
        count,label=connected_components(graph[select][:,select],directed=False)
        groups=[]
        for lab in range(count):
            part=select[label==lab]
            if len(part)>7 and distance[part].max()>reach*max(.584,ratio+.053):groups.append(part)
        if len(groups)==2 and ratio<.67:
            small,large=sorted(groups,key=len)
            # An early branch whose tip is substantially nearer than the
            # long fingers. Keep a band beginning near its first knuckle.
            extent=distance[small].max()/reach
            if len(large)>2.1*len(small) and .59<extent<.874 and distance[large].max()>.93*reach:
                if thumb is None or not np.isin(small,thumb).all():
                    thumb=small
                    persistent=1
                else:persistent+=1
        if len(groups) in (3,4) and persistent>=4 and not any(np.intersect1d(thumb,p).size for p in groups):
            groups.append(thumb)
        if len(groups) in (4,5):
            runs.append((len(groups),ratio,groups))
    return runs

def analyze(meta,m,k,verbose=False):
    if meta['spec']['rig']!='biped':return
    key='RL'[k]
    idx=meta['names'].index
    e,w,p=[idx(name+key) for name in ('elbow','wrist','palm')]
    rest=np.array(meta['rest'])
    span=np.linalg.norm(rest[w]-rest[e])
    if span<10.:return
    active=(np.isin(m['joints'],[e,w,p])*m['weights']).sum(1)
    ids=np.flatnonzero(active>.49)
    out=unit((rest[w]-rest[e])*[.67,1.,1.])
    side=1.-2.*k
    across=unit(np.cross([1.,0.,0.],out))*side
    basis=np.stack([out,across,np.cross(out,across)*side]).T
    world=m['v'][ids]
    points=(world-rest[w])@basis
    x=points[:,0]/span
    options=[]
    for s in np.linspace(-.51,-.038,40):
        pts=points[np.abs(x-s)<.03]
        if len(pts)<19:continue
        lo,hi=bounds(pts[:,1:])
        diam=hi-lo
        if diam.min()<.136*span or diam.max()>.72*span:continue
        center=(hi+lo)*.5
        value=diam.mean()/span+.052*abs(s+.27)+.114*np.linalg.norm(center)/span
        options.append((value,s,center))
    if not options:return
    _,section,c=min(options,key=lambda a:a[0])
    # Bias just towards the cuff and use the transverse centre across
    # several slices. Embroidery or a seam can have very high density.
    origin=rest[w]+basis@np.r_[span*section,c]
    pts=(world-origin)/span
    choose=pts@out>-.052
    ids=ids[choose]
    pts=pts[choose]
    if len(ids)<211:return
    xyz,ref,rev=np.unique(np.round(pts,4),axis=0,return_index=True,return_inverse=True)
    rev=rev.ravel()
    table=np.full(len(m['v']),-1)
    table[ids]=rev
    tri=table[m['f']]
    i,j=tri.ravel(),np.roll(tri,1,axis=1).ravel()
    ok=(i>=0)&(j>=0)&(i!=j)
    G=coo_matrix((np.ones(ok.sum()),(i[ok],j[ok])),shape=(len(xyz),len(xyz))).tocsr()
    G=G+G.T
    coords=pts[ref]
    distance=np.linalg.norm(coords,axis=1)
    reach=np.quantile(distance,.998)
    if not .433<reach<1.28:return
    if verbose:print(key,'wrist',origin.round(1),'shift',round(section*span,2),'reach',round(reach*span,2))
    runs=_separation(G,coords,distance,reach)
    if not runs:return
    count=max(r[0] for r in runs)
    clear=[r for r in runs if r[0]==count]
    if len(clear)<4:return
    count,floor,branches=clear[min(len(clear)//6,2)]
    if verbose:print('parts',count,len(clear),'gate',round(floor,3),'lengths',
                     np.round([distance[v].max()*span for v in branches],1))
    def end(group):
        top=distance[group].max()
        return coords[group[distance[group]>top-.043*reach]].mean(0)
    tips=np.stack([end(v) for v in branches])
    # An opposable thumb reaches out of the fan. Keep it separate from
    # the distal row even on an open cartoon paw with one fewer finger.
    pair=cdist(tips,tips)+np.eye(count)*9.
    gaps=pair.min(0)
    thumb=np.argmax(gaps)
    others=np.delete(np.arange(count),thumb)
    if gaps[thumb]<max(.239*reach,1.34*np.median(gaps[others])):return
    if np.min(gaps[others])<.074*reach:return
    forward=unit(tips[others].mean(0))
    width=tips[thumb]-tips[others].mean(0)
    thumbward=unit(width-forward*(forward@width))
    normal=unit(np.cross(forward,thumbward))*side
    order=others[np.argsort(-tips[others]@thumbward)]
    fan=tips[order]
    # Refine the plane using the line across the knuckles. The thumb
    # itself can lie forwards and above that plane by several cm.
    width=fan[0]-fan[-1]
    across=unit(width-forward*(forward@width))
    normal=unit(np.cross(forward,across))*side
    hand=np.stack([forward,across,normal]).T
    if verbose:print('axes',hand.round(2),'fan',np.round(tips@hand*span,1))
    if (forward@out<.69 or width@across<.315*reach or width@across>.938*reach or
        np.ptp(fan@normal)>.142*reach or tips[thumb]@forward>.819*reach or
        min(fan@forward)<.458*reach):return
    roots=[];joints=[]
    for digit,index in enumerate([thumb,*order]):
        group=branches[index]
        far=tips[index]
        near=coords[group[distance[group]<distance[group].min()+.054*reach]].mean(0)
        d=unit(far-near)
        if digit and d@forward<.362:return
        # The interdigital web ends just forward of the knuckle.
        # Extrapolate inside the palm, not all the way to the wrist.
        length=np.linalg.norm(far-near)
        if length<.064*reach:return
        target=reach*(.392 if digit==0 else .472)
        root=near-d*np.clip(near@unit(near)-target,.044*reach,.18*reach)
        roots.append(root)
        n=2 if not digit else 3
        part=far-root
        progression=[0.,.524,1.] if n==2 else [0.,.453,.747,1.]
        joints.append((origin+(root+np.outer(progression,part))*span).tolist())
    roots=np.stack(roots)
    palm=origin+roots[1:].mean(0)*span*.724
    if np.linalg.norm(palm-origin)<3.:return
    return dict(wrist=origin.tolist(),palm=palm.tolist(),digits=joints,
                side=key,axes=hand.tolist(),reach=float(reach*span),
                splits=len(clear),section=float(floor))

def ramp(t):
    t=np.clip(t,0.,1.)
    return t*t*(3.-2.*t)


def other_hand(meta,m,template):
    """Recover a hidden web from a verified opposite hand.

    A second surface inside a glove can split every finger in two in the
    connectivity test. Mirror the other fitted hand only if both sleeves
    have a corresponding cuff, skin and individual fingertips. Opposing
    equipment and asymmetric silhouettes must pass independently.
    """
    from scipy.spatial import cKDTree
    side='R' if template['side']=='L' else 'L'
    flip=np.array([1.,-1.,1.])
    center=np.array(template['wrist'])
    axes=np.asarray(template['axes'])
    span=template['reach']
    if span<4.:return
    def local(key,sign):
        arm=[meta['names'].index(j+key) for j in ('elbow','wrist','palm')]
        active=np.sum(m['weights']*np.isin(m['joints'],arm),axis=1)
        v=m['v'][active>.45]*sign
        radius=np.linalg.norm(v-center,axis=1)
        along=(v-center)@axes[:,0]
        keep=(radius<1.134*span)&(along>-.115*span)
        return np.unique(v[keep].round(4),axis=0)
    src=local(template['side'],1.)
    dst=local(side,flip)
    if min(len(src),len(dst))<186:return
    field=cKDTree(dst)
    # Register both directions to avoid bias toward the denser side of
    # the hand. Multiple UV vertices are a single observation.
    offset=np.zeros(3)
    for _ in range(6):
        d,i=field.query(src+offset)
        e,j=cKDTree(src+offset).query(dst)
        if max(np.median(d),np.median(e))>.059*span:return
        shift=np.median(np.vstack([dst[i]-src,dst-src[j]]),axis=0)
        offset=.24*offset+.76*shift
    if np.linalg.norm(offset)>.085*span:return
    d=field.query(src+offset)[0]
    e=cKDTree(src+offset).query(dst)[0]
    error=max(np.quantile(d,.965),np.quantile(e,.965))/span
    if error>.068:return
    tips=np.asarray([row[-1] for row in template['digits']])
    if field.query(tips+offset)[0].max()>.057*span:return
    # A glove may have a solid bridge where the opposite mesh has a web.
    # Test each corresponding exposed finger back to its distal knuckle.
    for branch in template['digits']:
        points=np.array(branch)
        delta=points[-1]-points[-2]
        tangent=unit(delta)
        v=dst-(points[-1]+offset)
        along=v@tangent
        radius=np.linalg.norm(v-along[:,None]*tangent,axis=1)
        tip=(radius<.071*span)&(abs(along)<.069*span)
        pad=(radius<.115*span)&(abs(along+.083*span)<.067*span)
        if tip.sum()<4 or pad.sum()<7:return
    return dict(wrist=((center+offset)*flip).tolist(),palm=((template['palm']+offset)*flip).tolist(),
                digits=[((np.asarray(branch)+offset)*flip).tolist() for branch in template['digits']],
                side=side,axes=(axes*flip[:,None]).tolist(),reach=span,
                matched=template['side'],fraction95=round(float(error),5))


def fit(meta,m,extend=False):
    """Move distal pivots inside the limb before tracking the full body.

    The optical tracker needs only two links in a hand. Finger links are
    evaluated at export, once the moving props have been fitted.
    """
    if meta['spec']['rig']!='biped':return
    old=meta['aux'].get('handFans',{})
    if old and not extend:return old
    result=old.copy()
    rest=np.asarray(meta['rest'],float)
    ids=meta['names'].index
    hands={s:old.get(s) or analyze(meta,m,k) for k,s in enumerate('RL')}
    if bool(hands['R'])!=bool(hands['L']):
        missing='R' if not hands['R'] else 'L'
        hands[missing]=other_hand(meta,m,hands['R'] or hands['L'])
    for side,h in hands.items():
        if not h or side in old:continue
        s,e,w,p=[ids(name+side) for name in ('shoulder','elbow','wrist','palm')]
        start=np.array(h['wrist'])
        span=h['reach']
        ratio=np.linalg.norm(start-rest[s])/np.linalg.norm(rest[w]-rest[s])
        if not .69<ratio<1.04:continue
        elbow=rest[e]+.31*(start-rest[w])
        u=unit(start-rest[s])
        fore=unit(start-elbow)
        if np.linalg.norm(start-elbow)<.32*np.linalg.norm(start-rest[s]):continue
        skin=m['joints']
        weights=m['weights']
        mass=(np.isin(skin,[s,e,w,p])*weights).sum(1)
        exposed=np.flatnonzero((mass>.50)&((m['v']-elbow)@u>-.58*span))
        row=np.arange(len(exposed))[:,None]
        surface=m['v'][exposed]
        # A continuous transition across the sleeve, a firmer cuff and
        # softer flesh at the base of the hand. Keep unrelated weights.
        b=np.zeros((len(row),len(rest)))
        np.add.at(b,(row,skin[exposed]),weights[exposed])
        reach=(surface-start)@unit(fore+np.array(h['axes'])[:,0])/span
        hinge=(surface-elbow)@u/span
        lower=ramp((hinge+.386)/.725)
        gloved=ramp((reach+.161)/.301)
        palm=ramp((reach-.027)/.361)
        target=np.stack([1.-lower,lower*(1.-gloved),lower*gloved*(1.-palm),lower*gloved*palm],1)
        change=ramp((hinge+.57)/.35)[:,None]
        links=[s,e,w,p]
        b[:,links]+=(target*mass[exposed,None]-b[:,links])*change
        chosen=np.argsort(-b,axis=1)[:,:4]
        wt=np.take_along_axis(b,chosen,axis=1)
        wt[wt<.0035]=0.
        skin[exposed]=chosen
        weights[exposed]=wt/wt.sum(1,keepdims=True)
        h['shift_cm']=float(np.linalg.norm(start-rest[w]))
        rest[[e,w,p]]=[elbow,start,h['palm']]
        result[side]=h
    if result:
        meta['rest']=rest.tolist()
        meta['aux']['handFans']=result
        return result


def revise(folder):
    """Rebind a private edition without changing its captured markers."""
    folder=Path(folder)
    ref=folder/'rig.json'
    saved=folder/'hand_capture.json'
    meta=json.loads(ref.read_text())
    if saved.exists() and 'handFans' in meta['aux']:return
    with np.load(folder/'surface.npz') as source:m=dict(source)
    if (folder/'capture.json').exists():
        raise ValueError('Hand fitting requires an original camera bind')
    old=set(meta['aux'].get('handFans',{}))
    report=fit(meta,m,extend=True)
    if not report or not set(report)-old:raise ValueError('No separated fingers to revise')
    saved.write_text(ref.read_text())
    ref.write_text(json.dumps(meta,indent=2))
    np.savez(folder/'surface.npz',**m)
    print('Hand fit',[(s,len(h['digits']),round(h['shift_cm'],3)) for s,h in report.items()],flush=True)
