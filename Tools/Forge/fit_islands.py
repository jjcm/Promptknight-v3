"""Local rebind for a broad-headed or outfitted biped with a failed stretch test.

A flared crown can be outside the shoulder line. A belt ornament can be
closer to the palm than the pelvis. Recover these two ownership errors only
when the surface gives us two distinct hands and a separate lower trunk.
There is no prompt matching or per-skin configuration here.
"""
import numpy as np


def ease(t):
    u=np.clip(t,0.,1.)
    return u*u*(3.-2.*u)


def region(actor,v,w,graph):
    """Propose a sparse correction in seam-welded vertex space."""
    from scipy.sparse.csgraph import connected_components,dijkstra
    from scipy.spatial import cKDTree
    torso=actor.aux['torso']
    h=actor.h
    _,y,z=v.T
    hip=actor.aux['hipZ']
    shoulder=actor.aux['shoulderZ']
    collar=torso['collar']
    if not .23*h<hip<shoulder-.115*h or not shoulder<collar<.94*h:return
    # A horizontal slice below the armpits must disconnect BOTH hands
    # from the pelvis. A fused wrist or a bag mistaken for a hand is unsafe.
    cut=hip+(shoulder-hip)*.57
    below=z<cut
    if not below.any():return
    n,groups=connected_components(graph[below][:,below],directed=False)
    if n<3:return
    labels=np.full(len(v),-1)
    labels[below]=groups
    body=int(np.argmax(np.bincount(groups)))
    if (groups==body).sum()<.4*len(groups):return
    for part in ('pelvis','kneeL','kneeR'):
        mass=w[:,actor.index[part]]
        if mass.sum()<8. or mass[labels==body].sum()<.62*mass.sum():return
    wrists=[]
    for side in 'LR':
        hand='palm'+side
        near=np.linalg.norm(v-actor.at(hand),axis=1)<.074*h
        anchor=below & near & (w[:,actor.index[hand]]>.21)
        if anchor.sum()<9:return
        counts=np.bincount(labels[anchor])
        group=int(counts.argmax())
        if counts[group]<.72*anchor.sum() or group==body or group in wrists:return
        wrists.append(group)
    arms=[actor.index[j+s] for s in 'LR' for j in ('shoulder','elbow','wrist','palm')]
    sleeve=w[:,arms].sum(1)
    new=w.copy()

    # Above a clean collar, shoulder motion has no place in a head tuft.
    # Keep the neck blend and the left and right shoulder bells untouched.
    skull=actor.index['head']
    half=min(abs(actor.at('shoulder'+s)[1]) for s in 'LR')
    crown=(np.abs(y)<.91*half) & (w[:,skull]>.1) & (z>max(shoulder+.04*h,collar+.015*h))
    if (crown & (sleeve>.08)).sum()>=12:
        t=ease((z-collar-.015*h)/(.036*h))*crown
        new[:,skull]+=t*sleeve
        new[:,arms]*=1.-t[:,None]

    # A stranded arm weight on the *trunk* side of the cut is evidence.
    # Detached pieces can follow only if they are next to that evidence,
    # wholly below the cut and out of reach of either hand. Never pull an
    # orphan finger or a separate bracelet off a hand.
    trunk=labels==body
    issue=trunk & (sleeve>.07) & (z<cut-.064*h) & (z>hip-.112*h)
    if 12<=issue.sum()<=.022*len(v):
        candidates=below & ~trunk & ~np.isin(labels,wrists)
        if candidates.any():
            groups=np.unique(labels[candidates & (sleeve>.07)])
            allowed=(z<cut-.046*h) & (z>hip-.128*h) & (np.abs(y)<.28*h)
            for side in 'LR':
                allowed&=np.linalg.norm(v-actor.at('palm'+side),axis=1)>.08*h
            # Qualify complete components, never part of a detached piece.
            veto=np.unique(labels[candidates & ~allowed])
            groups=np.setdiff1d(groups,veto)
            idx=np.flatnonzero(np.isin(labels,groups))
            if len(idx):
                distance=cKDTree(v[issue]).query(v[idx])[0]
                nearby=np.unique(labels[idx[distance<.035*h]])
                attached=np.isin(labels,nearby)
                issue|=attached & (sleeve>.07)
                trunk|=attached

        distances=dijkstra(graph,directed=False,indices=np.flatnonzero(issue),
                           min_only=True,limit=.105*h)
        t=ease((.103*h-np.minimum(distances,h))/(.069*h))*trunk
        t*=ease((cut-z)/(.045*h))
        # Match the fitted coat's three trunk influences. The gradient
        # travels along the mesh, including the return side of a strap.
        rise=ease((z-hip+.040*h)/(.198*h))
        new*=1.-t[:,None]
        new[:,actor.index['pelvis']]+=t*.74*(1.-rise)
        new[:,actor.index['waist']]+=t*(.26-.13*rise)
        new[:,actor.index['chest']]+=t*.87*rise

    delta=np.abs(new-w).sum(1)
    if not np.isfinite(new).all() or not (delta>1.e-5).any():return
    if (delta>1.e-5).sum()>.12*len(v) or (delta>.70).sum()>.045*len(v):return
    # The two wrist components and all primary hand anchors must be identical.
    if np.any(delta[np.isin(labels,wrists)]>1.e-5):return
    return new


def rebind(actor,weights,assign):
    torso=actor.aux.get('torso')
    if actor.kind!='biped' or not torso or any(k in torso for k in ('case','hinges','wing_mount','breast')):return False
    from scipy.sparse import coo_matrix
    m=actor.surface()
    v,first,inv=np.unique(m['v'].astype('d').round(4),axis=0,return_index=True,return_inverse=True)
    inv=inv.reshape(-1)
    if len(v)<1000:return False
    faces=inv[m['f']]
    u=faces.ravel()
    r=np.roll(faces,1,axis=1).ravel()
    raw=coo_matrix((np.ones(len(u)),(u,r)),shape=(len(v),len(v))).tocsr()
    graph=raw+raw.T
    i,j=graph.nonzero()
    graph.data=np.linalg.norm(v[i]-v[j],axis=1)
    new=region(actor,v,weights[first],graph)
    if new is None:return False
    # Copy every UV duplicate together, with the same four slots and the
    # same normalization as the normal skin export. Leave other rows alone.
    touched=np.abs(new-weights[first]).sum(1)>1.e-5
    idx=np.flatnonzero(touched[inv])
    rows=new[inv[idx]]
    order=np.argsort(-rows,axis=1,kind='stable')
    np.put_along_axis(rows,order[:,4:],0.,axis=1)
    sums=rows.sum(1,keepdims=True)
    if np.any(sums<.84):return False
    assign(m,idx,rows/sums)
    return True
