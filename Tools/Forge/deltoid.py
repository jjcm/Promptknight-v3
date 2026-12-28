"""Coordinate the neck and raised sleeves of thick-set bipeds on Sabin.

A rebuilt garment can have its own inner and outer layers, both separated
from the neck by a few millimetres. Graph smoothing alone follows each
piece separately. Use a common, continuous field through the neckline.
"""
import numpy as np
from scipy.spatial import cKDTree
import pose


def strength(a):
    # Hard shells and round characters have different shoulder pivots.
    if a.kind!='biped' or a.aux.get('torso') or a.aux.get('collar'):
        return 0.
    height=a.h
    sh=a.at('shoulderR')
    if sh[2]<height*.692 or sh[1]<height*.104:
        return 0.
    x,y,z=a.surface()['v'].T/height
    core=(np.abs(y)<.119)&(z>a.at('chest')[2]/height-.04)&(z<sh[2]/height+.023)
    if core.sum()<80:
        return 0.
    depth=np.ptp(np.quantile(x[core],[.02,.98]))
    return float(pose.ease((depth-.207)/.029)*pose.ease((sh[1]/height-.105)/.029))


def seam(a,m,amount=None):
    """Smooth across thin overlaid surfaces, retaining four influences.

    Fuse the UV duplicates before sampling the field. Each surface point
    gets one vote, regardless of how many texture charts it is shared by.
    Keep the radius bounded and cap the query size for dense sculpts.
    """
    if amount is None:amount=strength(a)
    if amount<=1.e-5:return 0
    from scipy.sparse import csr_matrix
    sh=a.at('shoulderR')
    p,first,inv=np.unique(np.round(m['v'].astype(float),3),axis=0,
                          return_index=True,return_inverse=True)
    inv=inv.reshape(-1)
    y=np.abs(p[:,1])/abs(sh[1])
    z=(p[:,2]-sh[2])/a.h
    upper=(a.at('head')[2]-sh[2])/a.h
    fade=pose.ease((z+.114)/.077)*(1.-pose.ease((z-upper-.014)/.043))
    gate=amount*fade*(1.-pose.ease((y-.948)/.47))
    select=np.flatnonzero(gate>1.e-5)
    if not len(select):return 0
    w=m['weights'][first].astype('d')
    j=m['joints'][first].copy()
    base=np.zeros((len(p),len(a.names)))
    np.add.at(base,(np.arange(len(p))[:,None],j),w)
    tree=cKDTree(p)
    radius=.0186*a.h
    count=min(232,len(p))
    for k in range(0,len(select),2500):
        rows=select[k:k+2500]
        d,idx=tree.query(p[rows],count,distance_upper_bound=2.43*radius)
        use=np.flatnonzero(idx.ravel()<len(p))
        mass=np.exp(-.5*(d.ravel()[use]/radius)**2)
        G=csr_matrix((mass,(use//count,idx.ravel()[use])),shape=(len(rows),len(p)))
        near=G@base/G.sum(1).A
        # Let the neckline rise with the head while the deltoid rides up
        # around it. Taper the correction before reaching the armpit.
        head=pose.ease((z[rows]-upper+.073)/.088)
        fixed=.297*(1.-pose.ease((y[rows]-.365)/.83))
        near*=1.-fixed[:,None]
        near[:,a.index['chest']]+=fixed*(1.-head)
        near[:,a.index['head']]+=fixed*head
        blend=pose.mix(base[rows],near,gate[rows,None])
        order=np.argsort(-blend,axis=1)[:,:4]
        local=np.take_along_axis(blend,order,axis=1)
        j[rows]=order
        w[rows]=local/local.sum(1,keepdims=True)
    active=gate[inv]>1.e-5
    m['joints'][active]=j[inv[active]]
    m['weights'][active]=w[inv[active]]
    return int(active.sum())


def follow(clip):
    """Share an overhead gesture between clavicle and glenohumeral joint.

    Preserve the recorded positions and orientations of both hands. Follow
    the rising elbow with the shoulder blade. Transport the old elbow plane
    to the new shoulder-wrist line and keep the arm's measured roll.
    """
    if clip.name!='win' or clip.gun>=0:return
    gain=strength(clip.actor)
    if gain>1.e-5:lift(clip,.246*gain)


def lift(clip,amount):
    a=clip.actor
    for sk,side in [('R',1),('L',-1)]:
        sc,sh,el,wr=[n+sk for n in ('clavicle','shoulder','elbow','wrist')]
        for b in clip.poses:
            back=b.rot('chest')
            up=back[:,2]
            S=b.at(sh).copy()
            E=b.at(el).copy()
            W=b.at(wr).copy()
            signal=pose.ease((pose.unit(E-S)@up+.548)/.989)
            swing=(pose.unit(S-b.at(sc))@up)
            theta=amount*signal*(1.-pose.ease((swing-.229)/.20))
            if theta<1.e-6:continue
            center=b.at(sc)
            Q=b.rot(sc).copy()
            arc=back@pose.rx(theta*side)@back.T
            to=center+arc@(S-center)
            old=pose.unit(W-S)
            delta=np.linalg.norm(W-to)
            L=a.length(el)
            L1=a.length(wr)
            margin=min(L+L1-delta,L+L1-np.linalg.norm(W-S),delta-abs(L-L1),
                       np.linalg.norm(W-S)-abs(L-L1))
            enter=pose.ease((margin/a.h-.003)/.052)
            if enter<1.e-5:continue
            arc=back@pose.rx(theta*side*enter)@back.T
            to=center+arc@(S-center)
            new=pose.unit(W-to)
            delta=np.linalg.norm(W-to)
            if delta>=L+L1-.001 or delta<=abs(L-L1)+.001:continue
            projected=(L*L-L1*L1+delta*delta)/(2.*delta)
            pole=pose.unit(E-S-old*(old@(E-S)))
            desired=to+new*projected+pose.axis(old,new)@pole*np.sqrt(max(.0,L*L-projected**2))
            b.r[a.index[sc]]=arc@Q
            b.r[a.index[sh]]=pose.axis(E-S,desired-to)@b.rot(sh)
            b.r[a.index[el]]=pose.axis(W-E,W-desired)@b.rot(el)
            b.fk()
            assert np.linalg.norm(b.at(wr)-W)<1.e-4
