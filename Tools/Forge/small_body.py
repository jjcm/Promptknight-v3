"""Trace hanging forearms below an overhanging head.

A horizontal scan can follow the side of an oversized cheek all the way
to an ear. Reject this interpretation only when *both* sleeves leave the
torso much lower, terminate below the belly, and have measurable interiors.
Measurements use the model's own surface in its neutral A pose.
"""
import numpy as np


def hanging(v,h,hip,shape):
    if (not shape or set(shape).intersection(('case','hinges','breast','wing_mount')) or
        not .19<hip<.36):return
    pit,old,seam,high=[shape[k]/h for k in ('pit','shoulder','seam','cap')]
    if not (.20<seam<.32 and hip+.035<pit<.465 and old-pit>.20 and high>.745):return
    x,y,z=v.T/h
    reach=float(min(np.max(y),np.max(-y)))
    if not seam+.208<reach<.81:return
    # Require a dome extending beyond the side of the torso, and sleeves
    # narrower than the dome. Ignore stray islands far behind the shoulder.
    dome=(z>old+.03)&(z<.93)&(np.abs(x)<.235)
    if any(np.count_nonzero(dome&(s*y>seam-.01))<44 for s in (-1,1)):return
    hands={}
    caps=[]
    for side,s in [('R',1.),('L',-1.)]:
        d=s*y
        active=(np.abs(x)<.176)&(z>hip-.166)&(z<min(old-.046,pit+.171))
        outer=active&(d>.86*reach)
        if outer.sum()<44 or np.quantile(z[outer],.9)>pit+.023:return
        if (d[outer].max()-reach)>.046:return
        # The last 12–16 percent of the lateral span is usually fingertips,
        # outside the usable grip. Slice at the palm, wrist and elbow.
        span=reach-seam
        chain=[]
        for part,rel in [('elbow',.26),('wrist',.47),('palm',.665)]:
            lateral=seam+rel*span
            q=active&(np.abs(d-lateral)<.020)
            if q.sum()<36:return
            field=np.column_stack([x[q],z[q]])
            lo,hi=np.quantile(field,[.05,.95],axis=0)
            if (hi-lo).min()<.026 or (hi-lo).max()>.298:return
            X,Z=.5*(lo+hi)
            # A thumb protruding below the forearm doesn't lower its centre.
            if part!='palm':Z+=.14*(hi[1]-lo[1])
            chain.append([float(X),float(s*lateral),float(Z)])
        e,w,p=chain
        if not (pit-.065<e[2]<pit+.096 and .019<e[2]-p[2]<.198 and
                p[2]-.025<w[2]<e[2]+.02):return
        cap=active&(d>seam+.011)&(d<seam+.055)
        if cap.sum()<54:return
        top=float(np.quantile(z[cap],.947))
        if not .077<top-pit<.192:return
        caps.append(top)
        hands[side]=chain
    if abs(caps[0]-caps[1])>.038:return
    if np.max(np.abs(np.array(hands['R'])[:,[0,2]]-np.array(hands['L'])[:,[0,2]]))>.043:return
    cap=float(np.mean(caps))
    shoulder=pit+.63*(cap-pit)
    if not hip+.163<shoulder<old-.072:return
    # The collar goes under the dome. Require real head mass above it.
    crown=(z>cap+.012)&(z<cap+.121)
    if crown.sum()<150:return
    return dict(shape,shoulder=shoulder*h,socket=(seam-.014)*h,
                cap=cap*h,collar=max(cap-.012,shoulder+.049)*h,
                hanging={side:(h*np.array(row)).tolist() for side,row in hands.items()})

def curl(m,h,spec):
    """Join an isolated pig curl to an existing rump stub with rigid moves.

    A side-view tail can reappear behind an ear as two pieces. Only admit a
    small rear cluster separated from the rest on *both* axes. Preserve UVs
    and face count. A nearby ribbon, backpack, ear or held prop is ineligible.
    """
    import re
    if not re.search(r'\b(?:pig(?:let|gy)?|boar|hog|swine)\b',spec.get('original',''),re.I):return
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    from scipy.spatial import cKDTree
    v=m['v']/h
    if not np.any((v[:,0]<-.377)&(np.abs(v[:,1])>.25)):return
    pts,first,inv=np.unique(v.round(6),axis=0,return_index=True,return_inverse=True)
    inv=inv.ravel()
    t=inv[m['f']]
    g=coo_matrix((np.ones(t.size),(t.ravel(),np.roll(t,1,1).ravel())),shape=(len(pts),)*2)
    _,labels=connected_components(g,directed=False)
    counts=np.bincount(labels)
    ids=counts.argsort()[::-1]
    trunk=pts[labels==ids[0]]
    if len(trunk)<len(pts)*.90:return
    parts=[]
    for ident in ids[1:]:
        if counts[ident]<42:break
        comp=pts[labels==ident]
        x,y,z=comp.T
        if not (x.max()<-.34 and np.abs(y).min()>.20 and z.min()>.42 and z.max()<.69):continue
        if np.min(cKDTree(trunk).query(comp)[0])<.138:return
        parts.append(int(ident))
    if len(parts) not in (1,2):return
    assembly=pts[np.isin(labels,parts)]
    if len(assembly)>.041*len(pts) or np.ptp(assembly,axis=0).max()>.181:return
    rump=trunk[(trunk[:,2]>.164)&(trunk[:,2]<.329)&(np.abs(trunk[:,1])<.044)]
    if len(rump)<50 or not -.394<rump[:,0].min()<-.23:return
    tip=rump[rump[:,0].argmin()]
    shifts=[]
    root=pts[labels==parts[0]]
    shifts.append(tip-root[root[:,0].argmax()]+[.012,0,.004])
    if len(parts)==2:
        other=pts[labels==parts[1]]
        gaps,near=cKDTree(root).query(other)
        k=gaps.argmin()
        if gaps[k]>.05:return
        shifts.append(shifts[0]+1.20*(root[near[k]]-other[k]))
    offsets=[]
    for ident,shift in zip(parts,shifts):
        target=pts[labels==ident]+shift
        if target[:,2].min()<.13 or target[:,2].max()>.419 or np.max(np.abs(target[:,1]))>.142:return
        offsets.append((labels[inv]==ident,shift))
    for mask,shift in offsets:m['v'][mask]+=shift*h
    return dict(pieces=len(parts),vertices=int(len(assembly)))
