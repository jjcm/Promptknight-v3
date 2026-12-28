"""Contact between textured extremities and the physical weapon on Sabin.

Estimate signed penetration in the assembled weapon rather than testing a
single pivot against a handle. Units are cm in the weapon's local frame.
"""
from pathlib import Path
import numpy as np
from functools import lru_cache
from scipy.spatial import ConvexHull
from scipy import ndimage as ndi

class Shell:
    def __init__(self,g,step=.217,part=None,full=False,*,cache=None):
        import arsenal
        self.g=g
        self.step=step
        self.start=np.array([-19.,-12.,-17.])
        stop=np.array([24. if g==0 else 44.,12.,20.])
        hulls=arsenal.make(g,True,part=part)
        if part or full:
            verts=np.vstack(hulls)
            self.start=np.floor((verts.min(0)-3.)/step)*step
            stop=verts.max(0)+3.
        dim=np.ceil((stop-self.start)/step).astype(int)
        import contact_fields
        folder=contact_fields.directory() if cache is None else cache
        self.cached=False
        if folder:
            self.signature=contact_fields.signature(__file__,g,step,part,full,self.start,dim,hulls)
            field=contact_fields.lookup(folder,self.signature,dim)
            if field is not None:
                self.field=field
                self.shape=dim
                self.cached=True
                return
        occ=np.zeros(dim,bool)
        # Every bevel course of the machined pieces is convex. Voxelize
        # their union, so overlapping panels don't create false cavities.
        for hull in hulls:
            t=(hull-self.start)/step
            lo=np.maximum(np.floor(t.min(0)).astype(int),0)
            hi=np.minimum(np.ceil(t.max(0)).astype(int)+1,dim)
            if np.any(hi<=lo):continue
            box=tuple(slice(a,b) for a,b in zip(lo,hi))
            x,y,z=np.ogrid[box]
            block=np.ones(hi-lo,bool)
            eq=ConvexHull(t).equations
            for a,b,c,d in np.unique(eq.round(6),axis=0):
                block &= a*x+b*y+c*z+d<=.001
            occ[box]|=block
        x=ndi.distance_transform_edt(~occ).astype('f')-ndi.distance_transform_edt(occ).astype('f')
        self.field=(x-.5*np.sign(x))*step
        self.shape=np.array(self.field.shape)
    def __call__(self,points):
        shape=points.shape[:-1]
        loc=(points.reshape(-1,3)-self.start)/self.step
        uv=loc.clip(0,self.shape-1)
        dist=ndi.map_coordinates(self.field,uv.T,order=1,mode='nearest',prefilter=False)
        return np.hypot(np.maximum(0.,dist),np.linalg.norm(loc-uv,axis=1)*self.step).reshape(shape)+np.minimum(0.,dist).reshape(shape)

@lru_cache(5)
def shell(g):return Shell(g)

@lru_cache(15)
def part(g,index):
    return Shell(g,part=index)

def articulate(g,points,travel):
    """Sample the actual relative motion of the case and slide."""
    from mechanism import TRAVEL
    d=part(g,0)(points)
    for i in (1,2):
        shift=travel[...,i-1,None,None]*TRAVEL[g,i-1]
        d=np.minimum(d,part(g,i)(points-shift))
    return d

def group(a,k):
    side=['R','L'][k]
    if a.kind=='biped':
        return [a.index[label+side] for label in ('wrist','palm')]
    if a.kind=='radial':
        i=a.aux['gripArms'][k]
        return [a.index['t%d_%d'%(i,j)] for j in range(6,10)]
    raise ValueError(a.kind)

def samples(a,k):
    cache=a.__dict__.setdefault('_skin_grips',{})
    if k in cache:return cache[k]
    m=a.surface()
    ix=group(a,k)
    if a.kind=='biped':
        ix.extend(j for name,j in a.index.items() if name.startswith(('finger'+'RL'[k],'digit'+'RL'[k])))
    factors=np.sum(m['weights']*np.isin(m['joints'],ix),1)
    f=m['f'].astype(int)
    tri=m['v'][f]
    w=np.linalg.norm(np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]),axis=1)/6.
    area=np.bincount(f.ravel(),weights=np.repeat(w,3),minlength=len(m['v']))
    ids=np.flatnonzero((factors>.49)&(area>.00001))
    cache[k]=(ids,area[ids])
    return cache[k]

def read_grip(a,k,q,field):
    ids,area=samples(a,k)
    from inspect_motion import vertices
    xyz=vertices(a,q.p[None],q.r[None],ids)[0]
    local=(xyz-q.weapon)@q.weaponR/q.weaponS
    d=field(local)*q.weaponS
    overlap=area[d<-1.].sum()
    return dict(deep_cm2=round(float(overlap),3),worst_cm=round(float(d.min()),4),
                volume_cm3=round(float(area@np.maximum(0.,-d-.45)),3),
                touch_cm2=round(float(area[np.abs(d)<.62].sum()),2),count=len(ids))

def probe(keys,clips,source='cut'):
    import pose,export,json
    for key in keys:
        root=Path('runs')/key/source
        a=pose.Actor(json.loads((Path('assets')/key/'creature.json').read_text())['bind'])
        for name in clips:
            c=export.load_clip(a,root,name)
            p=c.poses[len(c.poses)//2]
            def part(k):
                d=read_grip(a,k,p,shell(c.gun))
                return '%.1f/%.1f/%.1f/%.1f'%(d['deep_cm2'],d['worst_cm'],d['volume_cm3'],d['touch_cm2'])
            print(key,name,part(0),part(1),flush=True)

def contact_cost(field,area,scale):
    # Soft skin may compress a few millimetres. Reward a narrow contact
    # patch as well as clearance. A completely floating arm cannot minimize
    # this residual by simply moving away from the weapon.
    norm=np.sqrt(np.minimum(area,2.1))
    weight=2.2/(np.linalg.norm(norm)+1.e-7)
    def residual(points):
        dist=field(points/scale)*scale
        gap=np.maximum(0.,dist-.22)
        near=np.exp(-((dist+.074)/.63)**2)
        patch=area@near
        return np.r_[norm*(np.minimum(0.,dist+.38)*weight),
                     weight*.065*norm*np.tanh(gap/1.62),
                     .09*max(0.,12.5*scale-patch),.59*max(0.,dist.min()+.06),
                     .45*min(0.,dist.min()+.53)]
    return residual

def curls(a,g,k,scale,base,tip,magazine=False):
    """Fit the arm in the prop frame, jointly solving the two terminal
    rotations and the position of link 7. Preserve both lengths. The input
    basis is the measured rest curl. The same solution is used in all takes
    that share one actor and weapon, including reload and weapon change."""
    from scipy.spatial.transform import Rotation
    from scipy.optimize import least_squares
    from pose import ry,SUPPORT
    cache=a.__dict__.setdefault('_contact_offsets',{})
    key=(int(g),k,round(float(scale),4),magazine)
    if key in cache:return cache[key]
    m=a.surface()
    field=shell(g)
    ids,area=samples(a,k)
    js=group(a,k)
    w,j=m['weights'][ids].astype(float),m['joints'][ids]
    u=np.sum(w*(j==js[1]),1)
    v=np.sum(w*np.isin(j,js[2:]),1)
    # A surface point crossing joint eight receives both rotations. The
    # incoming link is locked to the observed arm and only moves with the
    # pin here. Verify the true incoming geometry in the post-cut audit.
    selected=(u+v)>.47
    if np.count_nonzero(selected)<20:raise ValueError('Sparse arm tip')
    ids,area=ids[selected],area[selected]
    proximal=(1.-u-v)[selected,None]
    tangency=a._incoming[a.aux['gripArms'][k]]
    v=v[selected,None]
    q=m['v'][ids].astype(float)-a.p[js[1]]
    rest=a.rel[js[2]]
    s=q-rest
    basis=base.copy()
    outer=tip.copy()
    if not k:
        # Wrap behind and underneath the trigger handle, entering from
        # the right. The far tip reinserts on the left with the suckers in.
        orbit=ry(-1.46)
        anchor=np.array([-.9,5.7,-2.65])*scale
        limit=np.array([3.7,3.6,3.7])*scale
    else:
        # Cradle the pump or fore-end in an upward-facing loop.
        orbit=ry(2.77 if g else 2.65)
        anchor=(np.array([8.1,-5.95,.62]) if not g else
                np.array([17.4,-6.35,1.82]) if g==1 else SUPPORT[g]+[.6,-7.2,.44])*scale
        limit=np.array([3.65,4.,4.8])*scale
    if magazine:
        assert k==1
        orbit=ry(2.48 if g!=3 else 2.77)
        anchor=np.array([-3.4,-6.5,-8.9] if g==0 else
                        [15.,-5.7,1.4] if g==3 else [12.5,-6.5,-7.4])*scale
        limit=np.array([3.47,3.56,3.46])*scale
        moving=part(g,1)
    # Avoid positioning the centerline inside a stock. A thick sleeve or
    # tentacle can surround a narrow solid without a surface intersection.
    def apply(x):
        B,C=Rotation.from_rotvec(x[3:].reshape(2,3)).as_matrix()
        return anchor+x[:3],B@orbit@basis,C@orbit@outer
    cost=contact_cost(field,area,scale)
    grid=np.linspace(0.,.875,6)[:,None]
    def cloud(pos,A,B):
        return pos+q@A.T+v*(s@(B-A).T)+proximal*(q@(tangency-A).T)
    def fun(x):
        pos,A,B=apply(x)
        points=cloud(pos,A,B)
        mid=pos+A@rest
        end=mid+B@a.rel[js[3]]
        axis=np.vstack([pos+(mid-pos)*grid,mid+(end-mid)*grid])
        d=field(axis/scale)*scale
        patch=np.empty(0)
        if magazine:
            md=moving(points/scale)*scale
            patch=np.r_[.75*max(0.,md.min()+.17),.102*max(0.,7.4*scale-area@np.exp(-((md+.10)/.65)**2))]
        return np.r_[cost(points),patch,.35*np.minimum(0.,d-1.53),x[:3]*.041,x[3:]*.27,
                     (x[3:6]-x[6:])*.215]
    bounds=np.r_[limit,np.full(6,.95)]
    fit=least_squares(fun,np.zeros(9),bounds=(-bounds,bounds),diff_step=.00051,max_nfev=27,ftol=.0001)
    if fit.cost>.012:
        for seed in ([.17,.13,-.42,-.16,-.1,.06,.26,.3,.01],[-.27,-.16,-.12,.19,-.14,.13,.2,.14,.23]):
            alt=least_squares(fun,bounds*seed,bounds=(-bounds,bounds),diff_step=.00051,max_nfev=23,ftol=.0001)
            if alt.cost<fit.cost:fit=alt
    # A closed curl can catch inside the trigger loop or the magazine.
    # These are separate local minima. Re-seed only the problematic grips
    # with small movements around both sides of the obstacle. Prefer a
    # solution with light compression and preserve the cell contact.
    def score(candidate):
        pts=cloud(*apply(candidate.x))
        depth=float(field(pts/scale).min()*scale)
        miss=max(0.,-depth-.61,depth+.015)
        if magazine:miss=max(miss,float(moving(pts/scale).min()*scale)-.12)
        return candidate.cost+1.6*miss*miss,miss
    best,error=score(fit)
    if error>.08:
        rng=np.random.default_rng(1364)
        for seed in rng.uniform(-.72,.72,(16,9)):
            alt=least_squares(fun,bounds*seed,bounds=(-bounds,bounds),diff_step=.00068,max_nfev=36,ftol=.00006)
            value,miss=score(alt)
            if value<best:
                fit,best,error=alt,value,miss
                if error<.03:break
    goal,A,B=apply(fit.x)
    cache[key]=(goal,A,B)
    return cache[key]

def glove(a,g,k,scale):
    from gauntlet import seat
    return seat(a,g,k,scale)

if __name__=='__main__':
    import argparse
    parser=argparse.ArgumentParser()
    parser.add_argument('keys',nargs='+')
    parser.add_argument('--folder',default='cut')
    parser.add_argument('--clips',nargs='+',default=['aim_'+k for k in ['pistol','smg','rifle','shotgun','sniper']])
    args=parser.parse_args()
    probe(args.keys,args.clips,args.folder)
