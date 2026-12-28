"""Shape-aware placement of fingertips, mittens and gauntlets.

Fit in the visible volume of the glove. An off-centre wrist pivot on a
robot or a glove with a large cuff can be far from its contact surface.
"""
import numpy as np
from scipy.spatial.transform import Rotation
from scipy.optimize import least_squares

def reduce(q,area,cell):
    indices=np.round(q/cell).astype('i')
    group=np.unique(indices,axis=0,return_inverse=True)[1].reshape(-1)
    weights=np.bincount(group,weights=area)
    means=np.column_stack([np.bincount(group,weights=area*x)/weights for x in q.T])
    return means,weights

def seat(a,g,k,scale,magazine=False):
    import pose,grip,palmfit
    cache=a.__dict__.setdefault('_shaped',{})
    key=(int(g),k,round(float(scale),4),bool(magazine))
    if key in cache:return cache[key]
    if 'RL'[k] in a.aux.get('handFans',{}):
        import grasp
        cache[key]=grasp.seating(a,g,k,scale,magazine)[:2]
        return cache[key]
    m=a.surface()
    ids,area=palmfit.samples(a,k)
    wrist,palm=palmfit.group(a,k)
    points=m['v'][ids].astype(float)-a.p[palm]
    reach=np.linalg.norm(a.rel[palm])
    # Exclude the sleeve behind the bend. Its final position also depends
    # on elbow flexion, which is audited in the finished animation.
    axis=pose.unit(a.rel[palm])
    active=(points@axis>-.90*reach)
    if active.sum()<20:active=np.ones_like(active)
    q,area=reduce(points[active],area[active],max(.31,.078*reach))
    sample=pose.sample(a,.24,g=g,aim=1.,speed=0.)
    grip.human(sample,g,sample.weapon,sample.weaponR,scale,aiming=True,calibrate=False)
    neutral=sample.weaponR.T@sample.r[wrist]
    field=palmfit.shell(g)
    # Parameterize around the centre of the distal contact region. This
    # prevents a large glove from rolling over the sights to escape the bore.
    wt=area*(.21+.79*pose.ease((q@axis/reach+.89)/.96))
    mid=wt@q/wt.sum()
    q-=mid
    r=np.linalg.norm(q,axis=1)
    volume=np.sqrt(area@(r*r)/area.sum())
    width=np.clip(volume*.73,2.*scale,9.4*scale)
    if magazine:
        carrier=palmfit.part(g,1)
        aim=np.array([-2.17,-2.12,-8.92] if not g else
                     [18.,-2.67,1.46] if g==3 else
                     [12.04,-2.1,-7.81])*scale
        center=aim+np.array([.04,-.57,-.80])*width
        play=np.array([3.2,4.2,3.4])*scale+.20*volume
        spin=np.array([.82,.47,.63])
        pad=np.array([3.96,2.33,2.54])*scale
        nominal=aim
    elif k:
        aim=np.array(([3.9,-1.85,-3.] if g==0 else [17.8,-1.8,-.92] if g==1 else
                      [grip.support_point(g)[0],-1.4,2.95 if g!=3 else 1.38]))*scale
        # Bias the volume below the rail. Leave the left fingertips free
        # to hook around the right side of the stock.
        center=aim+np.array([.29,-.45 if g else -.78,-.72 if g else -.28])*width
        play=np.array([4.1,4.,4.4])*scale+.29*volume
        spin=np.array([.91,.51,.57])
        pad=np.array([4.6,2.75,3.5])*scale
        nominal=(grip.support_point(g) if g else np.array([2.5,-4.2,-3]))*scale
    else:
        aim=np.array([-.24,1.86,-2.81])*scale
        center=aim+np.array([-.15,.64,-.16])*width
        play=np.array([2.5,4.07,3.7])*scale+.24*volume
        spin=np.array([.61,.58,.45])
        pad=np.array([3.92,2.45,4.9])*scale
        nominal=np.array([0,1.75,-1.25])*scale
    def apply(x):
        A=Rotation.from_rotvec(x[3:]).as_matrix()@neutral
        c=center+x[:3]
        return c-A@mid,A,c
    norm=np.sqrt(np.minimum(area,1.8))
    factor=3.47/(np.linalg.norm(norm)+1.e-7)
    span=14.3*scale
    # Soft padding for contact near the grip. The slide, sight and sides
    # of the barrel stay outside the glove, including on broad knuckles.
    def cost(x):
        pos,A,c=apply(x)
        pts=c+q@A.T
        d=field(pts/scale)*scale
        region=np.exp(-.5*np.sum(((pts-aim)/pad)**2,axis=1))
        md=carrier(pts/scale)*scale if magazine else d
        close=np.exp(-((md+.14)/.72)**2)
        patch=area@close
        target=area@(close*region)
        pad_depth=(.24+.35*region)*scale
        return np.r_[norm*factor*np.minimum(0.,d+pad_depth),
            .14*min(0.,float(d.min())+.85),.14*max(0.,np.linalg.norm(pos-nominal)-span),
            .073*max(0.,15.8*scale-patch),.092*max(0.,6.6*scale-target),
            .62*max(0.,md.min()+.087) if magazine else .48*max(0.,d.min()+.087),.032*np.linalg.norm(pos-nominal)/scale,
            min(0.,-.05*scale-c[1] if k else c[1]-.72*scale)*.28,
            max(0.,c[2]-(.05 if k else -1.2)*scale)*.21,
            x[:3]/play*.18,x[3:]*.28]
    bound=np.r_[play,spin]
    seeds=[[.018,-.012,.018,.03,.02,.01],[.22,-.64,-.21,-.37,.33,.36],
           [.46,-.22,-.73,-.46,-.41,.23],[-.56,.18,-.58,.73,-.03,.22]] if k else [
           [.012,.02,-.013,.03,-.01,.03],[-.29,.68,-.08,-.23,.17,.35],
           [.41,.37,.27,.62,-.32,-.28],[.17,-.36,-.63,.16,.54,.33]]
    fits=[]
    for seed in seeds:
        res=least_squares(cost,bound*seed,bounds=(-bound,bound),diff_step=.00079,
                          max_nfev=31,ftol=.00017)
        fits.append(res)
        if res.cost<.009:break
    best=min(fits,key=lambda x:x.cost)
    pos,A,c=apply(best.x)
    # A large hard cuff can hide a thin knuckle inside one of the coarse
    # bins. Refit just the active patch at original vertex density. Keep
    # the same grip and let it roll a few degrees to unload the hot spot.
    whole=points[active]-mid
    d=field((c+whole@A.T)/scale)*scale
    if d.min()<-.815:
        active_patch=whole[d<2.9]
        if len(active_patch)>4200:
            active_patch=active_patch[np.argsort(d[d<2.9])[:4200]]
        def fine(x):
            u=best.x+x
            P,R,C=apply(u)
            verts=(C+active_patch@R.T)/scale
            gap=field(verts)*scale
            target=carrier(verts)*scale if magazine else gap
            deepest=np.minimum(0.,gap+.445)
            return np.r_[np.partition(deepest,min(12,len(gap)-1))[:12]*.18,
                        np.minimum(0.,np.sort(deepest)[:3]+.171)*.56,
                        .67*max(0.,target.min()+.108),x[:3]*.16,x[3:]*1.43,
                        cost(u)*.69]
        limit=np.array([1.72,1.96,1.76,.123,.117,.119])
        fit=least_squares(fine,np.zeros(6),bounds=(-limit,limit),ftol=.00025,
                          max_nfev=23,jac='3-point',diff_step=.002)
        if fit.cost<.491*(fine(np.zeros(6))@fine(np.zeros(6))):
            pos,A,c=apply(best.x+fit.x)
    if not magazine:
        # The coarse fit locks the character's grasp. Refine against the
        # unreduced surface. Resolve hard glove corners while retaining an
        # area of very near contact on the intended support.
        initial=pos.copy()
        touched=c+whole@A.T
        near=field(touched/scale)*scale
        high=near<5.5
        if near.min()<-.43 and high.any():
            qq=whole[high]
            wgt=palmfit.samples(a,k)[1][active][high]
            spanw=np.sqrt(np.minimum(wgt,1.8))
            region0=np.exp(-.5*np.sum(((touched[high]-aim)/pad)**2,axis=1))
            target=np.sum(wgt*region0*np.exp(-((near[high]+.111)/.72)**2))
            def grip_adjust(x,coords=False):
                B=Rotation.from_rotvec(x[3:]).as_matrix()@A
                center2=c+x[:3]
                newpos=center2-B@mid
                if coords:return newpos,B
                dist=field((center2+qq@B.T)/scale).astype(float)*scale
                short=np.minimum(0.,dist+.26)
                highpoint=np.sort(short)[:min(18,len(short))]
                deep=np.minimum(0.,highpoint+.14)
                tight=np.exp(-((dist+.086)/.616)**2)
                score=wgt@(tight*region0)
                touch=wgt@tight
                return np.r_[highpoint*.183,deep*.417,spanw*short*.173,
                    max(0.,dist.min()+.111)*1.84,
                    max(0.,min(11.2*scale,.628*target)-score)*.17,
                    max(0.,11.2*scale-touch)*.14,
                    1.56*max(0.,np.linalg.norm(newpos-nominal)-18.63*scale),
                    x[:3]*.087,x[3:]*.95,(newpos-initial)*.073]
            def delta(x):
                step=np.array([.0028,.0028,.0028,.00031,.00031,.00031])
                return np.stack([(grip_adjust(x+d)-grip_adjust(x-d))/(2*h)
                     for d,h in zip(np.diag(step),step)],axis=1)
            low,high=-np.array([2.64,3.21,3.43,.273,.252,.254]),np.array([2.64,3.21,3.43,.273,.252,.254])
            start=np.zeros(6)
            answer=least_squares(grip_adjust,start,bounds=(low,high),ftol=.0005,max_nfev=20,jac=delta)
            if near.min()<-.68:
                # A clasped gauntlet can settle around the wrong side of
                # the magazine. Test small separations before closing it.
                outward=np.array([0.,-1. if k else 1.,-.21 if k else .07])
                tangents=[outward*1.27, np.array([-.37,.73*outward[1],-1.44]),
                          np.array([.77,1.18*outward[1],.71]),
                          np.array([-.27,2.91*outward[1],-1.22]),
                          np.array([1.12,.64*outward[1],-3.07])]
                for jump in tangents:
                    start=np.r_[jump,[.013,-.012,.014]]
                    test=least_squares(grip_adjust,start,bounds=(low,high),ftol=.0005,max_nfev=22,jac=delta)
                    if test.cost<answer.cost:answer=test
            proposed,B=grip_adjust(answer.x,True)
            clearance=field((proposed+points[active]@B.T)/scale)*scale
            if clearance.min()<.03 and clearance.min()>near.min()+.025:
                pos,A=proposed,B
    if not magazine:
        import sleeve
        pos,A=sleeve.protect(a,g,k,scale,pos,A,nominal,mid,aim,pad)
    if not magazine:
        import digits
        if (not k or g>=2) and digits.inspect(a,k) is not None:
            import clasp,cup
            seat=(cup if k else clasp).find(a,g,scale,(pos,A))
            if seat[0] is not pos:
                fitted=digits.drive(a,g,k,scale,seat)
                if fitted:pos,A=fitted[0]
    cache[key]=pos,A
    return cache[key]
