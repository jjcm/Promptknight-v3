"""Recover a lost mallet track from the same performance.

Inputs are calibrated observations from the two cameras and the reader.
These alternatives are considered only after normal strike detection fails.
A camera path never supplies a default timing or invents a missing strike.
"""
import numpy as np
from scipy.ndimage import gaussian_filter1d


class NoArc(ValueError):
    def __init__(self):
        super().__init__('Refilm. No confirmed hammer lift and strike')


def window(signal, index, width=4):
    return signal[max(0,index-width):index+width+1]


def aligned(front, fit):
    """Map the front camera onto the reader's side-view clock."""
    time=np.asarray(fit.get('timeline',[]),dtype=float)
    n=len(front)
    if (time.shape!=(n,) or not np.isfinite(time).all() or np.any(np.diff(time)<0)
            or time[0]>4 or time[-1]<n-5 or np.max(abs(time-np.arange(n)))>12):
        return None
    return np.column_stack([np.interp(np.arange(n),time,x) for x in front.T])


def wrists(fit,n):
    keys=list(fit.get('keys',()))
    needed=('wristR','wristL','chest')
    if not all(keys.count(k)==1 for k in needed):return
    ids=[keys.index(k) for k in needed]
    obs=np.asarray(fit.get('observations',[]))
    weights=np.asarray(fit.get('weights',[]))
    if obs.shape!=(n,len(keys),3) or obs.shape!=weights.shape:return
    pts=obs[:,ids,:].astype(float)
    w=weights[:,ids,:].astype(float)
    if not (np.isfinite(pts).all() and np.isfinite(w).all()):return
    # Do not use the skeletal prior as evidence for its own movement.
    # Interpolate short reader dropouts only to locate extrema. The tests
    # below require original, confident observations around both extrema.
    for joint in range(3):
        for k in range(3):
            valid=w[:,joint,k]>.10
            if valid.sum()<8:return
            pts[:,joint,k]=np.interp(np.arange(n),np.flatnonzero(valid),pts[valid,joint,k])
    return gaussian_filter1d(pts,1.,axis=0,mode='nearest'),w


def effort(grip,beat,scale,strict=False):
    """Check two hands actually raise and strike, relative to the chest."""
    if grip is None:return False
    pts,w=grip
    hi,lo=beat['lift'],beat['low']
    # The high point of the prop can precede the cocking of the wrists.
    start=max(0,min(hi,beat['high'])-2)
    end=min(lo-3,hi+5)
    if start>=end:return False
    z=pts[:,:,2]
    a=start+int(np.argmax(z[start:end,:2].mean(axis=1)))
    left=max(a+4,lo-5)
    if left>=min(len(z),lo+6):return False
    b=left+int(np.argmin(z[left:lo+6,:2].mean(axis=1)))
    if not 4<=b-a<=40:return False
    for i in (a,b):
        section=window(w[:,:,2],i)
        if np.any((section>.15).sum(axis=0)<3):return False
    drop=z[a]-z[b]
    if drop[:2].min()<(19 if strict else 10)*scale:return False
    if drop[:2].mean()-drop[2]<(15 if strict else 7)*scale:return False
    # A tracked wrist crossing the other arm or swapping with a knee can
    # look like a sudden drop. Both wrists must move as a single grip.
    delta=z[a:b+1,0]-z[a:b+1,1]
    if np.ptp(delta)>32*scale or np.max(abs(delta))>36*scale:return False
    if strict:
        hands=w[a:b+1,:2]
        if np.any((hands[:,:,:2]>.09).mean(axis=0)<.38):return False
        if np.any((hands[:,:,2]>.16).mean(axis=0)<.58):return False
        if np.any(np.max(z[b:b+21,:2],axis=0)-z[b,:2]<10*scale):return False
    return True


def corroborates(profile,beat,scale):
    """Require actual second-view support around the top and contact."""
    a=window(profile,beat['high'],5)
    b=window(profile,beat['low'],5)
    top=a[a[:,2]>.28,1]
    bottom=b[b[:,2]>.28,1]
    return len(top)>=2 and len(bottom)>=2 and np.median(top)-np.median(bottom)>17*scale


def confirmed(front,beat,scale):
    if not corroborates(front,beat,scale):return False
    high,low=beat['high'],beat['low']
    if not 5<=low-high<=40:return False
    z=front[high:low+1,1]
    # Motion blur can hide the head at impact. A single jump between two
    # stationary colour patches never counts as a recorded downswing.
    return (np.count_nonzero(np.diff(z)<-1.*scale)>=3 and
            (front[high:low+1,2]>.3).mean()>=.34 and
            np.max(abs(np.diff(z)))<.72*beat['span'])


def fixed(view,scale):
    # A clean view of a stationary tool is evidence against a swing,
    # unlike loss of the coloured marker for most of the take.
    valid=view[:,2]>.60
    return valid.mean()>=.8 and np.ptp(view[valid,1])<6*scale


def bow(fit,beat,scale):
    """Validate the downbeat of a mounted tool against a real body pitch."""
    keys=list(fit.get('keys',()))
    if keys.count('pelvis')!=1 or keys.count('head')!=1:return False
    obs=np.asarray(fit.get('observations',[]))
    w=np.asarray(fit.get('weights',[]))
    if (obs.shape!=(len(fit['timeline']),len(keys),3) or obs.shape!=w.shape or
            not np.isfinite(obs).all() or not np.isfinite(w).all()):return False
    start,end=beat['lift'],beat['low']
    root=keys.index('pelvis')
    def at(i,j):
        height=window(obs[:,j,2],i,5)
        support=window(w[:,j,2],i,5)>.18
        return np.median(height[support]) if support.sum()>=3 else np.nan
    body=at(start,root)-at(end,root)
    if not np.isfinite(body):return False
    falls=[]
    for name in ('head','crest','nose','faceL','faceR','chest'):
        if name not in keys:continue
        j=keys.index(name)
        falls.append(at(start,j)-at(end,j)-body)
    # Whole-body bobbing, camera drift and an isolated marker jump are
    # insufficient. Require head motion plus at least one distant marker.
    return falls[0]>5*scale and any(d>10*scale for d in falls[1:])


def partial(side,front,scale,fit,detect):
    """Permit a smaller measured descent on the last private pass only.

    Missing, stationary and discontinuous traces cannot support a swing.
    The selected time range and all poses still come from this actor's film.
    """
    if (not np.isfinite(scale) or scale<=0 or side.ndim!=2 or side.shape!=front.shape
            or side.shape[1]!=3 or len(side)<40 or not np.isfinite(side).all()
            or not np.isfinite(front).all() or (fixed(side,scale) and fixed(front,scale))):
        raise NoArc()
    view=aligned(front,fit)
    if view is None:raise NoArc()
    options=[]
    for source in (side,view):
        track=side.copy()
        track[:,1:]=source[:,1:]
        try:beats=detect(track,view,scale,partial=True)
        except NoArc:continue
        for beat in beats:
            a,b=beat['high'],beat['low']
            if not 5<=b-a<=40:continue
            down=source[a:b+1]
            fall=-np.diff(down[:,1])
            if ((down[:,2]>.18).mean()<.35 or np.count_nonzero(fall>.45*scale)<3
                    or np.abs(fall).max()>.72*beat['span']):continue
            if any((window(source,k)[:,2]>.15).sum()<2 for k in (a,b)):continue
            options.append((beat['score'],track,beat))
    if not options:raise NoArc()
    _,track,beat=max(options,key=lambda item:item[0])
    return track,front,[beat],'partial'


def resolve(side,front,scale,head,fit,kind,detect,alternate=None,*,right_only=False):
    """Preserve approved performances exactly. Return the source of a rescue."""
    try:
        return side,front,detect(side,front,scale),None
    except NoArc:
        pass
    if (not np.isfinite(scale) or scale<=0 or side.shape!=front.shape or side.ndim!=2
            or side.shape[1]!=3 or len(side)<40 or not np.isfinite(side).all()
            or not np.isfinite(front).all() or not np.isfinite(head).all()):
        raise NoArc()
    n=len(side)
    if fixed(side,scale) and fixed(front,scale):raise NoArc()
    hands=wrists(fit,n) if kind=='biped' else None
    def candidates():
        yield 'front',side,front
        if alternate is not None:
            other,second=alternate()
            if (other.shape==side.shape and second.shape==front.shape
                    and np.isfinite(other).all() and np.isfinite(second).all()):
                yield 'front_independent',other,second
    # When a blue sleeve attracts the profile tracker, try the independent
    # end cap instead. Only take its height, never transpose left and forward.
    for source,profile,frontal in candidates():
        observed=aligned(frontal,fit)
        if observed is None:continue
        candidate=profile.copy()
        candidate[:,1:]=observed[:,1:]
        if hands is not None:
            forward=hands[0][:,0,0] if right_only else hands[0][:,:2,0].mean(axis=1)
            candidate[:,0]=head[0]+forward-forward[0]
        try:
            hits=detect(candidate,observed,scale)
        except NoArc:
            continue
        hits=[b for b in hits if confirmed(observed,b,scale) and
              ((not right_only and effort(hands,b,scale)) or corroborates(side,b,scale)
               or (kind!='biped' and not fixed(side,scale) and bow(fit,b,scale)))]
        if hits:return candidate,frontal,hits,source
    # If the tool disappears behind a human suit, use a measured two-hand
    # grip. The original rest pose supplies the fixed prop offset. The
    # recording supplies all subsequent displacement, time and confidence.
    if hands is not None and not right_only:
        pts,weight=hands
        mid=pts[:,:2].mean(axis=1)
        trace=mid-mid[0]+head
        # Rank strokes conservatively by the less visible wrist. This
        # prevents a small, easy-to-track rebound outranking a larger hit.
        trust=np.min(weight[:,:2,2],axis=1)
        grip_side=np.column_stack([trace[:,0],trace[:,2],trust])
        grip_front=np.column_stack([trace[:,1],trace[:,2],trust])
        clock=aligned(front,fit)
        if clock is not None:
            hits=detect(grip_side,grip_front,scale)
            # Test visibility of the centre with the geometric mean, with
            # independent minimum coverage for each hand in effort().
            evidence=grip_side.copy()
            evidence[:,2]=np.sqrt(np.maximum(weight[:,0,2],0)*np.maximum(weight[:,1,2],0))
            hits=[b for b in hits if effort(hands,b,scale,strict=True) and
                  confirmed(evidence,b,scale)]
            if hits:
                # montage() samples the frontal axis using the inverse of
                # this warp, so put it back onto the original camera clock.
                grip_front=np.column_stack([np.interp(fit['timeline'],np.arange(n),x) for x in grip_front.T])
                return grip_side,grip_front,hits,'two_wrists'
    raise NoArc()
