"""Constrained grasp on the actual reconstructed glove and weapon surface."""
import numpy as np
from scipy.spatial.transform import Rotation
from scipy.optimize import minimize
import pose,phalanges,palmfit,sleeve


def frame(f,c,side):
    f=pose.unit(np.array(f))
    normal=pose.unit(np.cross(f,c))
    return np.stack([f,np.cross(normal,f),normal*side],1)


def target(g,k,magazine):
    if magazine:
        return np.array([-2.47,0.,-9.36] if g==0 else
                        [16.9,0.,2.27] if g==3 else [12.53,0.,-7.18])
    if not k:return np.array([-.93,0.,-1.57])
    if g==0:return np.array([-1.1,0.,-9.45])
    if g==1:return np.array([18.,0.,-1.18])
    return np.array([pose.SUPPORT[g,0],0.,2.36 if g==3 else 3.73])


def seed(h,g,k,scale,magazine=False):
    """Angle and location priors expressed relative to the player's hand."""
    side=1-2*k
    goal=target(g,k,magazine)*scale
    L=h.length
    if not k:
        turn=frame([1.,.154,-.124],[.15,.1,1.],side)
        pos=goal+np.array([-.073,.13,-.036])*L+[0.,2.33*scale,0.]
        thumb=[-.047,1.24,.17,1.97,1.14,2.13]
        sweep=[[.09,.19,1.17,.69],[-.026,.48,1.29,1.02],
               [.009,.67,1.18,.96],[-.173,.64,1.09,.81]]
    else:
        turn=frame([.42,.96,-.123],[.91,-.41,.086],side)
        pos=goal+np.array([-.063,-.071,-.146])*L
        if not g:pos+=np.array([.119,-.074,-.117])*L
        if g==1 and not magazine:
            pos=goal+np.array([.142,-.224,-.106])*L
            turn=frame([.89,.53,-.06],[.472,-.41,.51],side)
        thumb=[-.276,.85,.064,1.52,.553,1.89]
        sweep=[[.17,.35,1.01,.65],[.056,.31,1.16,.72],[-.047,.36,1.21,.73],[-.126,.46,1.15,.76]]
    return pos,turn,np.r_[thumb,np.ravel(sweep[:h.count-1])]


def geometry(a,h,center,turn,angles,scale):
    """Render a close-up of the bind surface at the proposed grasp."""
    r=h.rotations(angles)
    m=a.surface()
    v=m['v'].copy()
    v[h.ids]=(center+h.place(r)@turn.T)/scale
    n=m['n'].copy()
    normal=n[h.ids]@h.hand
    normal+=np.einsum('ij,jkl,il->ik',h.influence,r-np.eye(3),normal)
    n[h.ids]=normal@turn.T
    f=m['f'][np.isin(m['f'],h.ids).all(1)]
    return dict(m,v=v,n=n,f=f)

def field_at(shell,x):
    """Trilinear distance and its exact derivative in prop coordinates."""
    coords=(x-shell.start)/shell.step
    uv=coords.clip(0.,shell.shape-1.000001)
    part=uv.astype(int)
    j=np.ravel_multi_index(part.T,shell.shape)
    stride=np.array(shell.field.strides)//shell.field.itemsize
    flat=shell.field.ravel()
    u,v,w=(uv-part).T
    def quad(o):
        a,b=flat[o],flat[o+1]
        c,d=flat[o+stride[1]],flat[o+stride[1]+1]
        m=a+w*(b-a)
        n=c+w*(d-c)
        return m+v*(n-m),n-m,(1.-v)*(b-a)+v*(d-c)
    a,da,dw=quad(j)
    b,db,dx=quad(j+stride[0])
    e=a+u*(b-a)
    grad=np.stack((b-a,da+u*(db-da),dw+u*(dx-dw)),1)/shell.step
    mask=(uv!=coords)
    if mask.any():
        ext=(coords-uv)*shell.step
        beyond=mask.any(1)
        length=np.hypot(np.maximum(0.,e[beyond]),np.linalg.norm(ext[beyond],axis=1))
        grad[mask]=0.
        grad[beyond]=(grad[beyond]*np.maximum(0.,e[beyond,None])+ext[beyond])/np.maximum(.001,length[:,None])
        e[beyond]=length
    return e,grad


def schedule(h,g,k,scale,mag):
    # Centroids of the fingertip pads. Guide the index towards the brass
    # trigger and keep three progressively shorter fingers around the grip.
    if not k:
        aim=np.array([[.21,-4.56,.147],[5.46,.16,3.21],[1.63,-3.66,-.947],
                      [-.04,-3.27,-4.21],[-.67,-2.82,-7.167]])*scale
        weight=np.array([[.08,.09,.07],[.86,.32,.56],[.13,.128,.17],[.121,.097,.18],[.078,.082,.12]])
    else:
        goal=target(g,k,mag)
        aim=goal+np.array([[1.,-5.1,7.19],[6.,4.86,5.6],[2.75,5.13,5.8],[-.61,5.06,4.2],[-3.44,4.87,2.02]])
        if mag or g==0:
            aim[:,2]-=[4.68,4.9,4.2,3.45,3.09]
        if g==0:
            aim[:,1]*=1.51
            aim[:,2]-=1.52
        if g==1 and not mag:aim+=np.array([-.32,-.73,-.28])
        aim*=scale
        weight=np.tile([.022,.088,.043],(5,1))
    return aim[:h.count],weight[:h.count]


def guides(h):
    length=h.length
    # Three samples through each phalanx, avoiding adjacent roots.
    hits=np.linspace(.17,.963,8)
    seg=np.minimum(2,(hits*3.).astype(int))
    box=np.eye(4)[seg]
    t=hits*3.-seg
    blend=box*(1.-t[:,None])+np.eye(4)[seg+1]*t[:,None]
    points=blend@h.chains
    radii=np.array([[np.quantile(np.linalg.norm(h.rest-x,axis=1),.0018) for x in finger] for finger in points])
    radius=np.clip(radii,.052*length,.075*length)
    radius[0]=np.clip(radii[0],.064*length,.085*length)
    i,j=np.triu_indices(h.count*len(blend),1)
    separate=i//len(blend)!=j//len(blend)
    i=i[separate];j=j[separate]
    r=radius.ravel()
    base=np.linalg.norm((points.reshape(-1,3)[i]-points.reshape(-1,3)[j]),axis=1)
    allowed=np.minimum(.973*base,.933*(r[i]+r[j]))
    return blend,i,j,allowed


class Fit:
    def __init__(self,a,h,g,k,scale,mag=False):
        self.g,self.k,self.scale,self.mag=g,k,scale,mag
        self.a=a
        self.h=h
        self.center,self.turn,self.q=seed(h,g,k,scale,mag)
        self.field=sleeve.swept(g) if k and not mag else palmfit.shell(g)
        self.static=palmfit.shell(g)
        self.carrier=palmfit.part(g,1) if mag else None
        self.border=target(g,k,mag)*scale
        self.goal,self.weights=schedule(h,g,k,scale,mag)
        self.width=np.r_[[2.15]*3,[.28,.24,.22],[.39,.45]*3,np.tile([.162,.336,.39,.38],h.count-1)]
        self.zero=np.zeros(len(self.width))
        self.guide=guides(h)
        # Locally sample the rotational derivative. Skin and distance
        # derivatives below are evaluated once for every surface point.
        self.delta=1.e-5*np.eye(len(self.q))
        w=h.influence.reshape(-1,h.count,3)
        self.wt=np.minimum(2.,h.area)
        self.contact=w[:,:,1]*.31+w[:,:,2]*.81+w[:,:,0]*.12
        self.force=1.
        self.tight=1.
        self.primary=None
        self.follow=h.hand.T@pose.unit(a.rel[h.wrist])
        self.fore=None
        self.slide=None
        if not k and not g:
            import mechanism
            self.slide=(palmfit.part(g,2),-mechanism.TRAVEL[g,1])

    def settings(self,x):
        delta=x*self.width
        turn=Rotation.from_rotvec(delta[3:6]).as_matrix()@self.turn
        return self.center+delta[:3],turn,self.q+delta[6:]

    def gradient(self,x):
        h=self.h
        C,A,q=self.settings(x)
        r=h.rotations(q)
        local=h.place(r)
        links=h.joints(r)
        xyz=C+local@A.T
        joints=C+links@A.T
        S=self.scale
        d,grad=field_at(self.field,xyz/S)
        if self.slide:
            # The entire top of the sidearm reciprocates. A knuckle can
            # clear the receiver at rest and still catch the rear edge.
            shell,travel=self.slide
            for fraction in (.5,1.):
                moving,normal=field_at(shell,xyz/S+travel*fraction)
                close=moving<d
                d[close]=moving[close]
                grad[close]=normal[close]
        d*=S
        # Compression is allowed on a narrow strip under a fingertip.
        # Penalize concentrated pokes separately from broad contact.
        shallow=np.minimum(0.,d+.171)
        deep=np.minimum(0.,d+.37)
        cost=self.force*(self.wt@(shallow*shallow)*.20+deep@deep*1.74)
        slope=self.force*(self.wt*shallow*.20+deep*1.74)
        derivative=slope[:,None]*grad
        if self.k and self.g==1 and not self.mag:
            # Keep the compact foregrip cupped even when a long hand
            # could reach past the shroud to the front of the barrel.
            front=np.maximum(0.,xyz[:,0]-27.25*S)
            cost+=.136*self.wt@(front*front)
            derivative[:,0]+=.136*self.wt*front
            for witness in [[17.9,-2.22,-1.34],[19.,1.8,-1.8]]:
                rel=xyz-np.asarray(witness)*S
                distance=np.sqrt(.00001+np.sum(rel*rel,axis=1))
                u=np.exp(-distance/.37)*self.wt
                total=u.sum()+1.e-74
                gap=max(0.,-.37*np.log(total/3.)-.512)
                cost+=gap*gap*.483
                derivative+=rel*(.483*gap*u/(total*distance))[:,None]
        if self.primary is not None:
            p,normal=field_at(self.primary,xyz)
            limit=np.minimum(0.,p-.022)
            weight=.24*self.wt+.47
            factor=self.force*weight*limit
            cost+=factor@limit
            derivative+=normal*factor[:,None]
        # Soft contact per digit. No penalty for failing to touch an
        # occluded part of a gun if the pose would force an unnatural bend.
        if self.k and (self.mag or self.g):
            g0=self.carrier if self.mag else self.static
            dist,direction=field_at(g0,xyz/S)
            dist*=S
        else:dist,direction=d,grad
        intensity=self.contact*self.wt[:,None]
        falloff=np.exp(np.clip(-dist/.32,-200.,39.))
        volume=falloff@intensity+1.e-84
        missing=np.maximum(0.,-.32*np.log(volume/3.2)-.16)
        strength=.19 if not self.mag else .114
        cost+=strength*(missing@missing)
        derivative+=direction*(strength*falloff*(intensity@(missing/volume)))[:,None]
        # Smoothly attract the closest patch to a physical contact.
        u=self.wt*falloff
        total=u.sum()+1.e-85
        gap=max(0.,-.32*np.log(total/17.)+.057)
        cost+=gap*gap*.98
        derivative+=(.98*gap*u/total)[:,None]*direction
        diff=joints[:,-1]-self.goal
        drive=self.weights*self.tight*diff
        cost+=np.sum(drive*diff)
        jac=np.zeros_like(joints)
        jac[:,-1]=drive
        B,i,j,gap=self.guide
        v=(B@joints).reshape(-1,3)
        vec=v[i]-v[j]
        sep=np.maximum(1.e-7,np.linalg.norm(vec,axis=1))
        touch=np.minimum(0.,sep-gap)
        scale=.58
        cost+=scale*(touch@touch)
        force=vec*(scale*touch/sep)[:,None]
        M=np.zeros_like(v)
        np.add.at(M,i,force)
        np.add.at(M,j,-force)
        jac+=B.T@M.reshape(h.count,-1,3)
        # Propagate world and joint gradients through the three-link FK.
        roll=jac.reshape(-1,3).T@links.reshape(-1,3)+derivative.T@local
        if self.fore is not None:
            # Estimate the elbow in four real arm configurations. Keep
            # the bend below about 50 degrees where grip geometry allows.
            for v,strength in [(self.follow,3.64),(np.array([1.,0.,0.]),3.27)]:
                miss=np.minimum(0.,self.fore@(A@v)-.728)
                cost+=strength*miss@miss
                roll+=strength*np.outer(miss@self.fore,v)
        linear=derivative.sum(0)+jac.sum((0,1))
        adj=(jac@A)[:,1:][:,::-1].cumsum(1)[:,::-1]
        back=np.einsum('ijk,ijl->ijkl',adj,h.links).reshape(-1,3,3)
        back+=(h.matrix.T@(derivative@A)).reshape(-1,3,3).transpose(0,2,1)
        inc=x[3:6]*self.width[3:6]
        basis=1.e-5*np.eye(3)
        dirR=(Rotation.from_rotvec(inc+basis).as_matrix()-Rotation.from_rotvec(inc-basis).as_matrix())@self.turn
        angular=np.einsum('ijk,jk->i',dirR,roll)*5.e4
        diff=h.rotations(q+self.delta)-h.rotations(q-self.delta)
        bend=(diff.reshape(len(q),-1)@back.ravel())*5.e4
        step=np.concatenate((linear,angular,bend))*self.width
        regular=np.r_[[.055]*3,[.143,.11,.099],[.052]*6,np.tile([.125,.041,.049,.057],h.count-1)]
        cost+=regular@(x*x)
        step+=regular*x
        return cost,2.*step

    def run(self,verbose=False):
        bounds=np.array([[-2.4,2.4]]*6+[[-1.68,1.37],[-1.92,1.53],[-1.49,1.96],[-1.76,1.53],
                        [-1.41,1.46],[-1.74,1.28]]+[[-1.76,1.75],[-1.84,1.99],[-1.89,1.44],[-1.48,1.09]]*(self.h.count-1))
        x=self.zero
        for force,iterations in [(.22,51),(.63,45),(2.8,58)]:
            if not self.mag and force>.25:
                c,turn,_=self.settings(x)
                self.fore=sleeve.forecasts(self.a,self.g,self.k,self.scale,c,turn@self.h.hand.T)@pose.unit(self.a.rel[self.h.wrist])
            self.force=force
            answer=minimize(self.gradient,x,jac=True,bounds=bounds,method='L-BFGS-B',
                            options={'ftol':.000003,'gtol':.0001,'maxiter':iterations,'maxcor':15})
            x=answer.x
            if verbose:print('cost',round(answer.fun,3),'iterations',answer.nit,'end',answer.message[:14],flush=True)
        self.x=x
        return self.settings(x)

def fit_contacts(fit):
    """Escape poses trapped on the wrong side of a narrow grip.

    A closed fist can put an entire link under the opposing shell. In
    that region local distance gradients pull the glove in two opposite
    directions. Probe a small number of physically distinct initial rolls,
    retaining the anatomical priors and the same contact witnesses.
    """
    initial=fit.zero.copy()
    def try_pose(start):
        fit.fore=None
        fit.zero=initial.copy()
        fit.zero[:len(start)]=start
        c,R,angles=fit.run()
        h=fit.h
        v=c+h.place(h.rotations(angles))@R.T
        static=fit.static(v/fit.scale)*fit.scale
        swept=fit.field(v/fit.scale)*fit.scale
        gap=static.min()
        depth=swept.min()
        miss=max(0.,gap+.055)
        crossing=max(0.,-depth-.474)
        pressure=h.area[swept<-.58].sum()
        score=fit.gradient(fit.x)[0]+32.*miss**2+16.*crossing**2+pressure
        reliable=(miss<.142 and crossing<.058 and pressure<.12)
        return score,reliable,fit.x.copy(),fit.fore
    best=try_pose([])
    if not best[1]:
        for start in ([.1,.12,-1.25,.74,-.4,-.27],[.34,-.815,-.38,.42,-.43,.41],
                      [.39,.27,-.57,-.6,.33,-.71],[-.37,.84,.39,-.48,-.413,.36]):
            trial=try_pose(start)
            if (not trial[1],trial[0])<(not best[1],best[0]):best=trial
            if best[1]:break
    fit.zero=initial
    _,_,fit.x,fit.fore=best
    return fit.settings(fit.x)


def palm_volume(a,h,config):
    """The left hand can now settle against the outside of the right."""
    import skinfield
    bound=geometry(a,h,*config,1.)
    remap=np.full(len(bound['v']),-1)
    remap[h.ids]=np.arange(len(h.ids))
    return skinfield.Volume(dict(v=bound['v'][h.ids],f=remap[bound['f']],n=bound['n'][h.ids]))

def stroke(fit,x):
    """Find the active trigger position, keeping the rest of the grasp."""
    if fit.k:return fit.settings(x)[2]
    c,turn,hold=fit.settings(x)
    p=fit.h.joints(fit.h.rotations(hold))
    tip=c+turn@p[1,-1]
    fit.goal[1]=tip+np.array([-.49,-.016,-.075])
    fit.weights[1]=[1.7,.874,.91]
    fit.force=1.45
    index=slice(12,16)
    def activate(v):
        u=x.copy()
        u[index]+=v
        cost,d=fit.gradient(u)
        return cost+.22*v@v,d[index]+.44*v
    push=minimize(activate,np.zeros(4),method='L-BFGS-B',jac=True,bounds=[(-.38,.38)]*4,
                  options={'maxiter':22,'ftol':1.e-6})
    end=x.copy()
    end[index]+=push.x
    return fit.settings(end)[2]


def seating(a,g,k,scale,magazine=False):
    """Fit visible hands once per prop and share the result across shots."""
    h=phalanges.basis(a,k)
    if h is None:return
    cache=a.__dict__.setdefault('_fan_grips',{})
    key=(int(g),int(k),round(float(scale),4),bool(magazine))
    if key in cache:return cache[key]
    fit=Fit(a,h,g,k,scale,magazine)
    if k and (magazine or g==0):
        right=phalanges.basis(a,0)
        if right is not None:
            volumes=a.__dict__.setdefault('_fan_volume',{})
            stamp=(g,key[2])
            if stamp not in volumes:
                point,basis,drive=seating(a,g,0,scale)
                volumes[stamp]=palm_volume(a,right,(point,basis@right.hand,drive['hold']))
            fit.primary=volumes[stamp]
    c,turn,hold=fit_contacts(fit)
    press=stroke(fit,fit.x)
    def measure(angles):
        v=c+h.place(h.rotations(angles))@turn.T
        d=fit.static(v/scale)*scale
        return [float(x) for x in np.round([d.min(),h.area[abs(d)<.62].sum(),
                       fit.field(v/scale).min()*scale],4)]
    def flex(angles):
        return c+h.joints(h.rotations(angles))[1,-1]@turn.T
    stats=dict(hold=hold.tolist(),press=press.tolist(),contact=measure(hold),
               loaded=measure(press),pull_cm=round(float(np.linalg.norm(flex(hold)-flex(press))),4))
    cache[key]=(c,turn@h.hand.T,stats)
    return cache[key]


def record(clip,g,scale,style):
    a=clip.actor
    for k,side in enumerate('RL'):
        seat=seating(a,g,k,scale)
        if not seat:continue
        item=dict(seat[2])
        if k and style=='reload':
            item['regrip']=seating(a,g,k,scale,True)[2]['hold']
        clip.meta.setdefault('fingers',{})[side]=item
