"""Study right-hand grasp coverage around the handle in weapon space."""
import numpy as np
from scipy.spatial.distance import cdist
from scipy.spatial.transform import Rotation
from scipy.optimize import least_squares
import pose,gauntlet,palmfit

def targets():
    seats=[]
    # Lower, middle and upper sections of the grip. Cover the back
    # and the finger side, leaving the front of the trigger guard free.
    for t in [-5.,-2.,.45]:
        for x,y in [(2.83,-1.94),(2.93,1.82),(.4,2.37),(-2.87,1.7),(-2.88,-1.86),(.33,-2.37)]:
            seats.append(pose.ry(.24)@np.array([x,y,t])+[-.9,0,-1.])
    return np.vstack([seats,[4.16,1.33,3.24]])

TARGET=targets()

def coverage(q,field,area):
    d=field(q)
    hit=area[np.abs(d)<.54].sum()
    near=cdist(TARGET,q).min(1)
    side=near[:-1].reshape(3,-1).min(0)
    contact=q[d<.56]
    return np.array([d.min(),area[d<-.87].sum(),hit,near.mean(),near[-1],*side])

def find(a,g,scale,initial,show=False):
    import grip
    w,p=palmfit.group(a,0)
    idx,area=palmfit.samples(a,0)
    points=a.surface()['v'][idx].astype(float)-a.p[p]
    s=pose.sample(a,.24,g=g,aim=1.,speed=0.)
    grip.human(s,g,s.weapon,s.weaponR,scale,aiming=True,calibrate=False)
    neutral=s.weaponR.T@s.r[w]
    field=palmfit.shell(g)
    pts=points/scale
    center=area@pts/area.sum()
    local=pts-center
    q,weight=gauntlet.reduce(local,area,.87)
    init,angle=initial
    F=Rotation.from_matrix(angle@neutral.T).as_rotvec()
    C=init/scale+angle@center
    def decode(x):
        a=Rotation.from_rotvec(x[3:]).as_matrix()@neutral
        return (x[:3]-a@center)*scale,a
    def cost(x):
        b=Rotation.from_rotvec(x[3:]).as_matrix()@neutral
        v=x[:3]+q@b.T
        d=field(v).astype(float)
        gap=cdist(TARGET,v).min(1)
        low=np.minimum(d+.32,0.)
        support=np.maximum(0.,gap-.53)
        return np.r_[np.minimum(np.sqrt(weight),1.42)*low*.28, np.sort(np.minimum(0.,d+.68))[:7]*.44,
            max(0.,d.min()+.07)*2.,support[:-1]*.088,support[-1]*.19,
            .037*(x[:3]-[-.7,2.05,-3.75]),.46*x[3:],np.maximum(0.,np.abs(x[3:])-.55)*.47]
    sol=[]
    bounds=([-6.,-3.,-9.5,-.85,-.76,-.84],[6.,max(C[1]+1.,12.),.5,.85,.76,.84])
    origins=[np.r_[C,F],np.r_[[-.8,3.5,-3.6],[0.,0.,0.]],np.r_[[.04,4.4,-4.6],F],
             np.r_[[-1.6,.4,-4.1],F],np.r_[[-2.,2.,-5.5],[.44,.26,-.4]],
             np.r_[[-.82,3.62,-6.17],[-.36,.36,.145]],np.r_[[.62,3.5,-3.51],[.22,-.36,.31]],
             np.r_[[-2.58,1.9,-6.7],[-.46,-.39,-.29]],np.r_[[-.6,2.97,-3.55],[.4,-.3,-.58]]]
    for start in origins:
        res=least_squares(cost,np.clip(start,*bounds),bounds=bounds,max_nfev=40,ftol=.0001,diff_step=.0007)
        pos,turn=decode(res.x)
        info=coverage((pos+points@turn.T)/scale,field,area)
        score=res.cost+max(0.,-info[0]-.58)**2*.31+.045*info[1]
        sol.append((score,info,pos,turn,res.x))
    sol.sort(key=lambda r:r[0])
    if show:
        print('old',coverage((init+points@angle.T)/scale,field,area).round(2),np.r_[C,F].round(2))
        for cost,info,p,t,x in sol[:5]:print(round(cost,2),info.round(2),x.round(2))
    winner=sol[0]
    # Full fist shapes can produce a mathematically close fit *inside*
    # a solid mitten. Allow only a well-seated candidate through.
    if winner[1][3]>1.46 or winner[1][0]<-1.39:return initial
    pos,A=winner[2:4]
    return relief(a,g,scale,pos,A,initial,local,center,area,show)


def relief(a,g,scale,pos,A,initial,local,center,area,show):
    import sleeve
    idx,_=palmfit.samples(a,0)
    m=a.surface()
    wr,pa=palmfit.group(a,0)
    fore=sleeve.forecasts(a,g,0,scale,pos,A)
    field=palmfit.shell(g)
    flex=1.-np.sum(m['weights'][idx]*np.isin(m['joints'][idx],[pa,wr]),axis=1)
    C=pos/scale+A@center
    partial=(local+center+a.rel[pa]/scale)*flex[:,None]
    distal=(local-partial)@A.T
    lifted=partial@fore.transpose(0,2,1)
    d=field(C+distal+lifted)
    i=np.flatnonzero(d.min(0)<2.2)
    motion=np.flatnonzero(np.linalg.norm(np.ptp(lifted[:,i],axis=0),axis=1)>.04)
    repeat=np.r_[i,np.tile(i[motion],len(fore)-1)]
    fraction=(1.+(len(fore)-1)*(np.linalg.norm(np.ptp(lifted,axis=0),axis=1)>.04))
    moving=np.vstack((lifted[0,i],lifted[1:,i[motion]].reshape(-1,3)))
    hard=distal[repeat]
    weight=np.sqrt(np.minimum(1.3,area[repeat])/fraction[repeat])
    def apply(x):
        R=Rotation.from_rotvec(x[3:]).as_matrix()
        P=C+x[:3]
        return R,P
    def residual(x):
        R,P=apply(x)
        xyz=P+hard@R.T+moving
        gap=field(xyz).astype(float)*scale
        reach=cdist(TARGET,xyz[:len(i)]).min(1)
        deep=np.sort(np.minimum(0.,gap+.51))[:18]
        return np.r_[.087*weight*np.minimum(0.,gap+.29),deep*.24,deep[:3]*.62,
                     max(0.,gap.min()+.125)*1.45,.13*np.maximum(0.,reach-.55),
                     x[:3]*.105,x[3:]*.78]
    step=np.array([.003,.003,.003,.00035,.00035,.00035])
    def jac(x):
        return np.stack([(residual(x+d)-residual(x-d))/(2.*h) for h,d in zip(step,np.diag(step))],axis=1)
    hi=np.array([1.6,1.21,1.31,.16,.16,.16])
    result=least_squares(residual,np.zeros(6),jac=jac,bounds=(-hi,hi),max_nfev=29,ftol=.0001)
    R,P=apply(result.x)
    turn=R@A
    where=(P-turn@center)*scale
    whole=P+distal@R.T+lifted
    limit=field(whole).min()*scale
    info=coverage(whole[0],field,area)
    if show:print('refined',np.round(limit,3),info.round(2),result.x.round(3))
    if limit<-.92 or info[3]>1.52:return initial
    return where,turn
