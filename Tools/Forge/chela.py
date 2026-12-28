"""Fit paired pincers independently of the supporting legs.

An elevated branch may only stand in for a pincer if both sides agree,
it lies inside the spread of the feet and the remaining pairs have
their own floor contacts. Reject ambiguous results before filming.
"""
import numpy as np
from crawler_brief import requested


def names(side):
    return ['clawBase'+side,'clawElbow'+side,'claw'+side]


def choose(chains):
    # Each joint is expressed in units of total model height.
    if len(chains) not in (8,10,12):raise ValueError('Expected six, eight or ten feet plus a pair of claws')
    pairs=len(chains)//2
    ends=np.asarray([arm[-1] for arm in chains],float).reshape(pairs,2,3)
    if not np.isfinite(ends).all():raise ValueError('Non-finite tips')
    selected=[]
    for i,pair in enumerate(ends):
        support=np.delete(ends,i,axis=0)
        if np.max(support[:,:,2])>=.16:continue
        clearance=pair[:,2]-np.max(support[:,:,2],axis=0)
        inside=np.median(abs(support[:,:,1]),axis=0)-abs(pair[:,1])
        forward=pair[:,0]-np.median(support[:,:,0],axis=0)
        high=pair[:,2].min()>.485 and pair[:,2].max()<=.935
        if high and (inside.min()<.10 or forward.min()<.107):continue
        if (clearance.min()<.048 or inside.min()<.061 or forward.min()<.058 or
            pair[:,2].min()<.134 or (pair[:,2].max()>.485 and not high) or np.ptp(pair[:,2])>.087 or
            abs(pair[0,0]-pair[1,0])>.15 or abs(pair[0,1]+pair[1,1])>.154):continue
        selected.append(i)
    if len(selected)!=1:raise ValueError('Expected two distinct raised pincers ahead of the feet')
    index=selected[0]
    order=[i for i in range(pairs) if i!=index]+[index]
    return index,[chains[i*2+j] for i in order for j in range(2)]


def add(rig,pair):
    h=rig.size[2]
    for s,arm in zip('RL',pair):
        group=names(s)
        for i,name in enumerate(group):
            tint='C' if rig.aux['pairs']>=4 else 'H'
            rig.add(name,arm[i]*h,group[i-1] if i else 'pelvis',group[0],tint+s,i>0)
        # Follow the actual forearm through the distal bulb. This is a
        # grip end, not a point down on a tarsus.
        d=arm[-1]-arm[-2]
        rig.tip(group[-1],(arm[-1]+d*.56)*h)


def stalks(points,edges,body,fore):
    """Find a matched pair of short projections on the central shell.

    Units are fractions of standing height. Identify the projections by
    connectivity before the skin weights are smoothed. A centre ornament
    or one high claw must never establish a pair. These landmarks guide
    the camera only. The eye reader must confirm both visible irises.
    """
    from scipy.sparse.csgraph import connected_components
    x,y,z=points.T
    region=(body>.81)&(np.abs(y)<.352)&(x>fore-.29)&(x<fore+.17)
    if region.sum()<72:return
    top=np.quantile(z[region],.998)
    if top<.57:return
    # Try the broad base of each projection first. Sections higher on
    # the stalk can separate it from a tall hat or from the shell itself.
    for floor in top-np.array([.14,.115,.093,.076,.059,.047]):
        rows=np.flatnonzero(region&(z>floor))
        if len(rows)<48:continue
        n,idx=connected_components(edges[rows][:,rows],directed=False)
        group=[]
        for part in np.flatnonzero(np.bincount(idx)>=16):
            cap=points[rows[idx==part]]
            lo=cap.min(0)
            hi=cap.max(0)
            span=hi-lo
            if min(span)<.021 or max(span)>.177 or span[2]<.033:continue
            if hi[2]<top-.046 or lo[2]>floor+.03:continue
            if min(abs(cap[:,1]))<.041:continue
            tip=cap[cap[:,2]>hi[2]-.044]
            mid=(tip.max(0)+tip.min(0))*.5
            if min(np.ptp(tip[:,:2],axis=0))<.019:continue
            if abs(mid[1])<.07 or abs(mid[1])>.276:continue
            group.append((mid,span))
        if len(group)!=2:continue
        (left,s),(right,t)=sorted(group,key=lambda v:v[0][1])
        if left[1]*right[1]>=0 or np.linalg.norm(left*[1,-1,1]-right)>.051:continue
        if np.any(np.maximum(s,t)>1.68*np.minimum(s,t)):continue
        return np.array([left,right]),float(floor)


def channels(base,current):
    # Initialize extra feet from the adjacent rear row and each claw
    # from the front one. The filmed actor has distinct supervision and
    # output channels for every joint, including all ten walking pads.
    if len(base) not in (24,30) or len(set(base))!=len(base):
        raise ValueError('Unexpected crawler base reader')
    initial={}
    if len(base)==30 and 'pad4R' in current:
        initial={name+'4'+s:name+'3'+s for s in 'RL' for name in ('coxa','knee','pad')}
    if 'clawR' in current:
        initial.update({name:k+'0'+s for s in 'RL' for name,k in zip(names(s),('coxa','knee','pad'))})
    if (not initial or len(current)!=len(base)+len(initial) or
            [k for k in current if k not in initial]!=list(base) or set(current)!=set(base)|set(initial)):
        raise ValueError('Unexpected extended crawler reader layout')
    return [list(base).index(initial.get(k,k)) for k in current]


def reference(p,phase,walk,idle,air,crouch,pitch,kick):
    """Articulation examples for the camera training set only."""
    from pose import ry,rz,rx
    for s,sign in zip('RL',(1,-1)):
        shoulder,elbow,tip=names(s)
        u=np.cos(phase+.57*sign)
        raise_arm=.086*idle+.14*air+.21*crouch+.069*walk*u-.08*kick
        out=.079*walk*np.sin(phase)+.059*idle
        p.point(shoulder,p.r[0]@ry(-raise_arm)@rz(sign*out))
        p.point(elbow,p.rot(shoulder)@ry(-.19*air-.102*idle+.16*pitch-.068*walk*u))
        p.point(tip,p.rot(elbow)@rx(.088*sign*u)@ry(.058*idle))
