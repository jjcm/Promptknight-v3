"""Take load through the gloves on filmed two-knee landings."""
import numpy as np
from scipy.spatial.transform import Rotation
from pose import ease,unit,axis
from timing import gaussian,interp,matrices,vectors


def bottom(a,p,r,ids):
    from inspect_motion import vertices
    rows=np.flatnonzero(np.isin(a.surface()['joints'][:,0],ids))
    if not len(rows):return p[:,ids,2].min(1)
    return np.concatenate([vertices(a,p[t:t+18],r[t:t+18],rows)[:,:,2].min(axis=1)
                           for t in range(0,len(p),18)])


def reach(shoulders,z,goal,length):
    """Prefer one mark within reach of every shoulder in the hold."""
    from scipy.optimize import minimize
    def cost(x):
        offsets=x-shoulders[:,:2]
        distance=np.maximum(.01,np.sqrt(np.sum(offsets**2,axis=1)+(z-shoulders[:,2])**2))
        over=(distance-length*.966).clip(min=0.)
        return (np.sum((x-goal)**2)+59.*(over@over),
                2.*(x-goal)+118.*(over/distance)@offsets)
    return minimize(cost,goal,jac=True,method='BFGS').x


def support(a,rot,elbows,k):
    """Rigid cuffs land on the observed edge. Spread articulated hands."""
    import phalanges,palmfit
    w,h=palmfit.group(a,k)
    avg=Rotation.from_matrix(rot).mean().as_matrix()
    fan=phalanges.basis(a,k)
    if fan:
        sign=(1.-2.*k)
        along=unit(np.array([1.,.036*sign,0.]))
        press=np.array([0.,0.,-1.])
        toward=sign*np.cross(press,along)
        # A slight negative pitch lets the soft pads touch first.
        from pose import ry
        return ry(.091)@np.column_stack((along,toward,press))@fan.hand.T
    # Find a stable patch on a closed glove near the measured direction.
    ids,area=palmfit.samples(a,k)
    if len(ids)<12:return avg
    v=a.surface()['v'][ids]-a.p[w]
    mass=area/np.sum(area)
    theta=np.linspace(0.,np.pi*2.,31,endpoint=False)
    radii=np.linspace(.046,.639,9)
    x,y=(radii[:,None]*f(theta)[None,:] for f in [np.cos,np.sin])
    tilt=np.vstack([np.zeros(3),np.column_stack([x.ravel(),y.ravel(),np.zeros(x.size)])])
    candidates=Rotation.from_rotvec(tilt).as_matrix()@avg
    normal=candidates[:,2]
    values=v@normal.T
    z=values.min(0)
    band=max(.39,a.h*.0042)
    near=np.maximum(1.-(values-z)/band,0.)*mass[:,None]
    centre=(near.T@v)/np.maximum(near.sum(0)[:,None],1.e-8)
    arm=centre-z[:,None]*normal
    # Flat fingertips can receive pressure through a larger patch. On a
    # closed glove favor a straight wrist even if that costs some area.
    heading=elbows@unit(a.rel[w])
    flex=np.arccos((heading@(candidates@unit(a.rel[h])).T).clip(-1.,1.))
    strain=np.mean(np.maximum(0.,flex-.585)**2,axis=0)
    score=np.log(near.sum(0)+.003)-2.55*np.sum(tilt**2,axis=1)-.0046*np.sum(arm**2,axis=1)
    score-=strain*15.
    return candidates[np.argmax(score)]


def pressure(a,h,mark,required):
    """Fit a spread hand to the load plane in centimetres.

    The thumb on a relaxed open hand can stick out by several centimetres
    below the palm. Let it oppose the other fingers instead of supporting
    the entire fall. Work on the painted individual pads of this hand.
    """
    from scipy.optimize import least_squares
    from pose import ry,rx
    local=h.hand.T@a.rel[h.palm]
    size=h.length
    fingers=h.count-1
    weights=h.influence.reshape(-1,h.count,3).sum(2)
    part=np.argmax(np.c_[1.-weights.sum(1),weights],axis=1)
    groups=[np.flatnonzero(part==i) for i in range(h.count+1)]
    if min(map(len,groups))<5:return mark,None
    # Let the fingertips take the first impact before the palm sinks.
    # Keep enough height to avoid straightening the elbow at full reach.
    target=max(size*.268,min(size*.464,required))
    low=np.r_[-.112,-.48, [-.59]*3, np.full(fingers,-.32),np.zeros(fingers)]
    high=np.r_[.585,.48, [.368]*3,np.full(fingers,.56),np.full(fingers,.49)]
    reg=np.r_[3.,3.,[1.4]*3,np.full(fingers,2.1),np.full(fingers,2.7)]
    def frames(x):
        R=ry(x[0])@rx(x[1])@mark
        q=h.straight.copy()
        q[1:6:2]+=x[2:5]
        q[7::4]+=x[5:5+fingers]
        q[8::4]+=x[5+fingers:]
        q[9::4]+=.34*x[5+fingers:]
        return R,q
    def residual(x):
        R,q=frames(x)
        depth=(h.place(h.rotations(q))+local)@(-R[2]@h.hand)
        reaches=np.array([np.partition(depth[g],-3)[-3:] for g in groups])
        # A palm heel can hover while the wrist is steep. No fingertip
        # should pierce the floor or be left entirely without pressure.
        gaps=(reaches[:,1:].mean(1)-target)/(.0098*size)
        gaps[0]=max(gaps[0],.11*gaps[0])
        return np.r_[gaps,.79*np.maximum(0.,(reaches[:,-1]-target)/(.006*size)),reg*x]
    start=np.zeros(len(low))
    start[0]=.158
    start[2:5]=-.22
    start[5+fingers:]=.093
    fit=least_squares(residual,start,bounds=(low,high),diff_step=.00023,ftol=1.e-5,max_nfev=37)
    return frames(fit.x)


def contact_shift(a,h,R,angles,ids):
    """Changes in skin height at the final splayed pose."""
    m=a.surface()
    deform=h.place(h.rotations(angles))-h.rest
    delta=np.zeros(len(m['v']))
    total=(np.isin(m['joints'][h.ids],[h.wrist,h.palm])*m['weights'][h.ids]).sum(1)
    delta[h.ids]=(deform@(R[2]@h.hand))*total
    return delta[ids]


def settle(wrist,mark,weight):
    """Turn into a fixed hand plant without flipping axes at a half turn."""
    fixed=interp(wrist,mark,weight)
    blending=np.flatnonzero((weight>0.)&(weight<1.))
    if len(blending)<2:return fixed
    source=wrist[blending]
    delta=vectors(mark@source.swapaxes(-2,-1))
    # Independent shortest paths can disagree by nearly a full turn. At
    # half weight that snaps the hand 180 degrees between adjacent frames.
    cuts=np.linalg.norm(np.diff(delta,axis=0),axis=1)>np.pi
    if not cuts.any():return fixed
    angle=np.linalg.norm(delta,axis=1,keepdims=True)
    opposite=delta*(1.-2.*np.pi/np.maximum(1.e-8,angle))
    branch=np.r_[0,cuts.cumsum()]%2
    window=slice(max(0,blending[0]-1),blending[-1]+2)
    def peak(frames):
        r=frames[window]
        return np.linalg.norm(vectors(r[1:]@r[:-1].swapaxes(1,2)),axis=1).max()
    # Compare both directions over the entire transition, including
    # the joins. Preserve the filmed lead-in and the exact supported pose.
    best=peak(fixed)
    for direction in (0,1):
        step=np.where((branch==direction)[:,None],delta,opposite)
        candidate=fixed.copy()
        candidate[blending]=matrices(step*weight[blending,None])@source
        score=peak(candidate)
        if score<best:fixed,best=candidate,score
    return fixed


def rest(clip,before,hz):
    """Anchor the palms in world space. Bend the elbow to take the weight."""
    from feet import two_links
    if clip.name!='down' or clip.meta.get('foot_roll')!='supported forward landing':return
    a=clip.actor
    p0,r0=before
    base=[a.index[name+s] for name in ['knee','ankle','toe'] for s in 'RL']
    floor=bottom(a,p0,r0,base)
    n=len(p0)
    for k,s in enumerate('RL'):
        sh,el,wr,pa=[name+s for name in ('shoulder','elbow','wrist','palm')]
        u,e,w,h=[a.index[name] for name in (sh,el,wr,pa)]
        gap=bottom(a,p0,r0,[w,h])-floor
        low=gaussian((gap<.0105*a.h).astype('d'),.043*hz)
        onset=np.flatnonzero(low>.72)
        if len(onset)<5:continue
        start=max(5,onset[0])
        weight=ease(1.+(np.arange(n)-start)/(.196*hz))
        weight_r=ease(1.+(np.arange(n)-start)/(.277*hz))
        p,r=clip.matrices()
        mark=support(a,r[start:,w],r[max(0,start-7):,e],k)
        vertices=a.surface()
        ids=np.flatnonzero(np.isin(vertices['joints'][:,0],[w,h]))
        if len(ids)==0:continue
        hands=vertices['v'][ids]-a.p[w]
        length=a.length(el)+a.length(wr)
        from phalanges import basis
        fan=basis(a,k)
        shift=None
        if fan:
            deep=(p[start:,u,2]-floor[start:]).max()-.918*length
            mark,angles=pressure(a,fan,mark,deep)
            if angles is not None:
                shift=contact_shift(a,fan,mark,angles,ids)
                clip.meta['hand_edit'][s]['press']=angles.round(6).tolist()
        fixed=settle(r[:,w],mark,weight_r)
        def height_of(pp,rr):
            if shift is None:return bottom(a,pp,rr,[w,h])
            from inspect_motion import vertices
            z=vertices(a,pp,rr,ids)[:,:,2]
            return np.min(z+weight_r[:,None]*shift,axis=1)
        height=max(1.,-(hands@mark[2]+(shift if shift is not None else 0.)).min())
        rise=np.maximum(gap-.19,0.)
        rise[start:]=0.
        rise=gaussian(rise,.016*hz)*ease((start-np.arange(n))/(hz*.040))
        level=floor+.19+height+rise
        target=reach(p[start:,u],level[start:],np.median(p[start:,w,:2],axis=0),length)
        direction=p[:,w]-p[:,u]
        direction/=np.maximum(1.e-6,np.linalg.norm(direction,axis=1,keepdims=True))
        upper=p[:,e]-p[:,u]
        pole=upper-direction*np.sum(upper*direction,axis=1,keepdims=True)
        pole=gaussian(pole,.044*hz)
        def plant(z):
            for i,row in enumerate(clip.poses):
                if weight_r[i]<=0.:continue
                point=p[i,w].copy()
                point[:2]+=weight[i]*(target-point[:2])
                point[2]+=weight[i]*(z[i]-point[2])
                if weight[i]>0.:
                    two_links(row,sh,el,wr,point,unit(pole[i]),r[i,u],.028)
                    row.point(el,axis(r[i,e]@a.rel[w],row.rot(el)@a.rel[w])@r[i,e])
                row.point(wr,fixed[i])
                row.point(pa,fixed[i])
        plant(level)
        for _ in range(3):
            pp,rr=clip.matrices()
            residual=height_of(pp,rr)-floor-.19-rise
            fix=gaussian(np.clip(residual,-2.7,2.7),.018*hz)
            level-=weight*fix
            plant(level)
        pp,rr=clip.matrices()
        error=height_of(pp,rr)-floor-.19
        move=pp[start:,w,:2]-target
        clip.meta['hand_edit'][s].update(plant=int(start),settle=weight_r.round(5).tolist(),
            error_cm=round(float(np.max(abs(error[start:]))),3),
            slide_cm=round(float(np.max(np.linalg.norm(move,axis=1))),3))

def seat_fingers(a,clips):
    """Resolve real contact after the spread finger chains have been baked."""
    if a.kind!='biped' or 'down' not in clips:return
    track=clips['down']
    hands=track.get('edit',{}).get('hand_edit',{})
    if not any('press' in hand for hand in hands.values()):return
    import cut
    from timing import Motion
    clip=Motion(a,'down',track['poses'],track['length'],False,track['edit'])
    cut.pin_surface(clip)
