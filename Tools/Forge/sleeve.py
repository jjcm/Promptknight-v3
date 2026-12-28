"""Sweep a hand along the reachable rail while posing the proximal cuff.

The grip itself is rigid. Vertices shared with the lower arm turn with two
bones. Their contact is checked at representative forearm rotations. During
high aim the support palm can travel backwards, so we also fit against the
continuous envelope of all possible positions of the magazine and sight.
"""
from functools import lru_cache
import copy,os
import numpy as np
from scipy.ndimage import minimum_filter1d
from scipy.optimize import least_squares
from scipy.spatial.transform import Rotation
import pose,palmfit

RETRACT=(0.,5.,9.,12.,12.)

@lru_cache(5)
def swept(g):
    shell=palmfit.shell(g)
    if not g:return shell
    field=copy.copy(shell)
    # Positive origin takes samples behind the point along local x.
    size=1+int(np.ceil(RETRACT[g]/field.step))
    field.field=minimum_filter1d(shell.field,size,axis=0,mode='nearest',origin=(size-1)//2)
    return field

def forecasts(a,g,k,scale,seat,rotation):
    """Keep the forearm meeting the wrist while pitching the barrel."""
    import grip,clearance
    side='RL'[k]
    s=1.-2.*k
    sh,el,wr,pa=(i+side for i in ('shoulder','elbow','wrist','palm'))
    span=(a.length(el)+a.length(wr))*.975
    wrist=seat-rotation@a.bone(pa)
    answers=[]
    for turn,tilt,travel in [(0.,0.,0.),(.41,-.66,1.),(-.36,.415,.23),(.11,.743,.06)]:
        p=pose.sample(a,.24,g=g,aim=1.,speed=0.)
        rotate=pose.rz(turn)@pose.ry(tilt)
        R=rotate@p.weaponR
        base=p.at('shoulderR').copy()
        center=base+rotate@(p.weapon-base)
        here=center+R@(wrist-np.array([k*travel*RETRACT[g]*scale,0.,0.]))
        start=clearance.protract(p,sh,here,span)
        v=pose.unit(here-start)
        distance=np.linalg.norm(here-start)
        target=start+v*min(distance,span)
        observed=p.at(el)-start
        swivel=pose.unit(observed-v*(v@observed))
        neutral=pose.unit(np.array([-.26,s*.63,-.92]))
        blend=.59*pose.ease((swivel@neutral+.3)*1.45)
        pole=pose.unit(pose.mix(neutral,swivel,blend))
        pre=pose.blendrot(pose.rz(-s*.16),p.rot(sh),.40)
        p.ik(sh,el,wr,target,pole,pre)
        answers.append(R.T@p.rot(el))
    return np.array(answers)

def protect(a,g,k,scale,pos,turn,nominal,mid,aim,pad):
    shell=palmfit.shell(g)
    field=swept(g) if k else shell
    wrist,palm=palmfit.group(a,k)
    m=a.surface()
    ids,area=palmfit.samples(a,k)
    v=m['v'][ids].astype(float)-a.p[wrist]
    bend=1.-(np.isin(m['joints'][ids],[palm,wrist])*m['weights'][ids]).sum(1)
    distal=(1.-bend[:,None])*v-a.rel[palm]-mid
    fore=forecasts(a,g,k,scale,pos,turn)
    proximal=(v*bend[:,None])@fore.transpose(0,2,1)
    c=pos+turn@mid
    allpts=c+distal@turn.T+proximal
    gap=field(allpts/scale).astype(float)*scale
    if gap.min()>-.463:return pos,turn
    active=np.flatnonzero(gap.min(0)<4.15)
    if len(active)>1350:active=active[np.argsort(gap.min(0)[active])[:1350]]
    # Only sample elbow motion when it changes the sleeve appreciably.
    delta=np.ptp(proximal[:,active],axis=0)
    test=np.linalg.norm(delta,axis=1)>.079
    moving=np.flatnonzero(test)
    prox=np.vstack([proximal[0,active],proximal[1:,active[moving]].reshape(-1,3)])
    ix=np.r_[active,np.tile(active[moving],len(fore)-1)]
    local=distal[ix]@turn.T
    count=len(active)
    weights=area[active]
    repeats=np.r_[np.arange(count),np.tile(moving,len(fore)-1)]
    strong=np.sqrt(np.minimum(2.,area[ix])/(1+test[repeats]*(len(fore)-1)))
    phases=[t*scale*RETRACT[g] for t in ([0.,.5,1.] if k and g else [0.])]
    xoffset=np.array([[x,0.,0.] for x in phases])[:,None]
    region=np.exp(-.5*np.sum(((allpts[0,active]-aim)/pad)**2,axis=1))
    near0=shell(allpts[0,active]/scale).astype(float)*scale
    score=weights@(region*np.exp(-((near0+.08)/.71)**2))
    target=min(7.1*scale,max(1.65*scale,score*.71))
    def eval_at(x,data=False):
        M=Rotation.from_rotvec(x[3:]).as_matrix()
        T=M@turn
        center=c+x[:3]
        out=center-T@mid
        if data:return out,T
        pts=center+local@M.T+prox
        gap=field(pts/scale).astype(float)*scale
        soft=np.minimum(0.,gap+.304)
        hard=np.minimum(0.,np.sort(gap)[:min(11,len(gap))]+.421)
        actual=shell((pts[None,:count]-xoffset)/scale).astype(float)*scale
        tight=np.exp(-((actual+.078)/.651)**2)
        return np.r_[strong*soft*.235,hard*.522,
                     np.maximum(0.,actual.min(1)+.117)*1.44,
                     np.maximum(0.,np.array([10.6]+[3.8]*(len(phases)-1))*scale-tight@weights)*.052,
                     .108*max(0.,target-weights@(region*tight[0])),
                     max(0.,np.linalg.norm(out-nominal)-18.59*scale)*1.35,
                     x[:3]*.066,x[3:]*.666,(out-pos)*.043]
    bounds=np.array([2.73,3.37,3.38,.306,.296,.264])
    step=np.array([.003,.003,.003,.00041,.00041,.00041])
    def jac(x):
        v=eval_at(x)
        return np.stack([(eval_at(x+d)-v)/h for d,h in zip(np.diag(step),step)],axis=1)
    def optimize(start):
        return least_squares(eval_at,start,bounds=(-bounds,bounds),jac=jac,ftol=.0007,max_nfev=19)
    best=optimize(np.zeros(6))
    if best.cost>.072:
        # Multiple basins around a vertical magazine. Start outside the
        # nearest obstruction before finding contact again.
        s=1.-2.*k
        for start in [[.23,s*1.97,-.35,.04,-.019,.018],[1.45,s*.87,-.63,.01,-.14,s*.06],
                      [-.22,s*2.48,-1.72,-s*.21,.099,s*.077]]:
            sol=optimize(start)
            if sol.cost<best.cost:best=sol
            if best.cost<.048:break
    if best.cost>.093 and k:
        # Wide mitts can surround the projecting lip of a short fore-end.
        # Roll about the thumb rather than forcing its cuff over that lip.
        bounds=np.array([5.35,6.22,6.19,.53,.61,.61])
        for start in [[3.15,-2.6,2.15,-.22,-.28,-.43],
                      [1.3,-3.45,.21,.365,.232,-.35],
                      [2.3,-.1,-3.42,-.121,-.33,.41],
                      [-2.1,-3.48,2.26,-.34,.493,.273],
                      [-1.71,-4.5,-2.32,.29,-.26,-.281]]:
            sol=optimize(start)
            if sol.cost<best.cost:best=sol
            if best.cost<.05:break
    if best.cost>.09 and not k:
        # The guard can lie inside a clenched fist. Cross the narrow band
        # around the handle to test contact from the exposed fingertip side.
        bounds=np.array([4.,6.41,4.57,.476,.448,.391])
        for start in [[.18,4.58,-.38,.13,-.08,.01],[-1.,3.59,2.33,-.24,-.074,.09],
                      [1.79,5.38,-2.15,.061,-.225,.16],[.15,1.32,1.4,.323,.385,.064],
                      [1.12,1.15,-1.14,-.274,.239,.32]]:
            sol=optimize(start)
            if sol.cost<best.cost:best=sol
            if best.cost<.05:break
    P,T=eval_at(best.x,True)
    after=P+T@mid+distal@T.T+proximal
    near=field(after/scale).min()*scale
    new=shell(after[0]/scale)*scale
    if 'NIGHT_GRIP_AUDIT' in os.environ:
        print(g,k,'pad',*[round(float(x),3) for x in (gap.min(),near,new.min(),best.cost)],
              np.round(best.x,2),np.round([np.linalg.norm(P-nominal)/scale,np.linalg.norm(pos-nominal)/scale],2),flush=True)
    if new.min()>.116 or near>0. or near<=gap.min()+.034:return pos,turn
    return P,T
