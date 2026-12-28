"""Fit the second glove around both lower rails on long equipment."""
import numpy as np
from scipy.optimize import least_squares
from scipy.spatial.transform import Rotation
from scipy.spatial.distance import cdist
import pose,palmfit,sleeve,gauntlet


def sites(g):
    lo=1.34 if g==3 else 2.96
    w=3.86 if g==3 else 3.47
    return np.array([(pose.SUPPORT[g,0]+x,y,z+lo) for x in [-2.6,.5,3.6] for y,z in [
        (-w,2.45),(-w,.73),(-w+.73,0.),(0.,0.),(w-.73,0.),(w,.73),(w,2.45)]])


def profile(v,targets,f,area):
    dist=f(v)
    d=cdist(targets,v).min(1)
    return np.array([d.mean(),d[6::7].mean(),d[::7].mean(),dist.min(),area[dist<-.85].sum(),
                     area[np.abs(dist)<.59].sum()])


def find(a,g,scale,initial,show=False):
    if g<2:return initial
    import grip
    w,p=palmfit.group(a,1)
    idx,area=palmfit.samples(a,1)
    points=a.surface()['v'][idx].astype(float)-a.p[p]
    s=pose.sample(a,.24,g=g,aim=1.,speed=0.)
    grip.human(s,g,s.weapon,s.weaponR,scale,aiming=True,calibrate=False)
    neutral=s.weaponR.T@s.r[w]
    field=sleeve.swept(g)
    shell=palmfit.shell(g)
    pts=points/scale
    center=area@pts/area.sum()
    local=pts-center
    q,weight=gauntlet.reduce(local,area,1.18)
    init,angle=initial
    F=Rotation.from_matrix(angle@neutral.T).as_rotvec()
    C=init/scale+angle@center
    sites0=sites(g)
    import digits
    shape=digits.inspect(a,1)
    if shape is None:return initial
    pad=[]
    for j in range(4):
        zone=shape.influence[:,j]**2*area
        use=points*[1.,-1.,1.]/shape.reach
        zone*=pose.ease((-.154-use[:,2])/.29)*pose.ease((.08-use[:,1])/.328)
        if zone.sum()<.1:return initial
        pad.append(zone@local/zone.sum())
    pad=np.stack(pad)
    rim=1.34 if g==3 else 2.96
    aim=np.array([[6.,-5.3,rim+1.54],[7.8,1.,rim-1.05],[3.8,3.2,rim-1.09],[.1,5.7,rim-1.12]])
    aim[:,0]+=pose.SUPPORT[g,0]
    wrist=(init-angle@a.rel[p])/scale
    lever=a.rel[p]/scale+center
    goal=pose.SUPPORT[g]+[1.,-1.2,-6.35]
    lo=sleeve.RETRACT[g]
    def decode(x):
        R=Rotation.from_rotvec(x[3:]).as_matrix()@neutral
        return (x[:3]-R@center)*scale,R
    def cost(x):
        b=Rotation.from_rotvec(x[3:]).as_matrix()@neutral
        v=x[:3]+q@b.T
        d=field(v).astype(float)
        gap=cdist(sites0,v).min(1)
        support=np.maximum(0.,gap-.51)
        ww=x[:3]-b@lever
        marks=x[:3]+pad@b.T
        follow=(marks-aim)*np.array([.034,.128,.114])
        return np.r_[np.minimum(np.sqrt(weight),1.42)*np.minimum(d+.27,0.)*.24,
            np.sort(np.minimum(0.,d+.6))[:6]*.36,
            max(0.,shell(v).min()+.09)*1.2,
            max(0.,shell(v-[lo,0.,0.]).min()+.09)*.7,support*.092,
            .028*(x[:3]-goal),.143*x[3:],np.maximum(0.,np.abs(x[3:])-1.32)*.24,
            1.26*(b[:,0]-[.807,-.46,-.193]),1.*(b[:,2]-[-.40,-.40,-.789]),
            .036*(ww-wrist),.245*max(0.,ww[0]-wrist[0]-.86),.171*max(0.,ww[1]+4.),
             .092*(x[1]+.34),.145*max(0.,-ww[2]-12.),.127*max(0.,ww[2]+6.6),follow.ravel()]
    sol=[]
    bounds=(np.r_[goal+[-9.,-12.,-9.],[-1.63,-1.6,-1.53]],
            np.r_[goal+[8.,8.,6.],[1.59,1.65,1.95]])
    angles=[]
    for align in [np.array([-.94,-.27,.35]),np.array([-.82,-.61,.35]),np.array([.71,-.56,.46])]:
        for roll in [.62,0.,-.73]:
            rot=Rotation.from_rotvec(align*roll).as_matrix()@pose.axis(neutral[:,0],align)
            angles.append(Rotation.from_matrix(rot).as_rotvec())
    for forward in ([.84,-.42,-.3],[.86,-.48,.12],[.91,-.15,-.38]):
        for roll in [.35,-.33]:
            R=pose.axis([1.,0.,0.],forward)@pose.rx(np.pi+roll)
            angles.append(Rotation.from_matrix(R@neutral.T).as_rotvec())
    angles.extend(([.88,.55,.94],[1.27,.04,1.27],[.48,.34,1.6],[.91,.45,1.23]))
    origins=[np.r_[C,F],np.r_[goal,F],np.r_[goal+[-1.,.44,-1.],[0.,.1,.1]]]+[np.r_[goal,x] for x in angles]
    old=profile((init+points@angle.T)/scale,sites0,field,area)
    for start in origins:
        res=least_squares(cost,np.clip(start,*bounds),bounds=bounds,max_nfev=32,ftol=.0004,diff_step=.00065)
        pos,turn=decode(res.x)
        info=profile((pos+points@turn.T)/scale,sites0,field,area)
        score=res.cost+.16*info[0]+max(0.,-info[3]-.59)**2*.31+.028*info[4]
        sol.append((score,info,pos,turn,res.x))
    sol.sort(key=lambda r:r[0])
    if show:
        print('old',old.round(2),np.r_[C,F].round(2))
        for cost,info,p,t,x in sol[:4]:print(round(cost,2),info.round(2),x.round(2),'arm',((p-t@a.rel[palmfit.group(a,1)[1]])/scale).round(1))
    # A broad opening alone is insufficient. Use the new pose only
    # when it brings the fingers around both edges of the handguard.
    best=sol[0][1]
    if best[0]>min(2.57,.945*old[0]) or max(best[1:3])>4.9:return initial
    return sol[0][2:4]
