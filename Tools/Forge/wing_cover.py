"""Protect a pinched two-colour fan on an arched, fingerless wing.

Limit the correction to compressed stock holds. Smooth the old shoulder
influences over welded neighbours and lay a short second row of coverts
over the flexion crease. Use the existing colour charts, skeleton, poses,
contact points and gameplay sockets. Verify the finished result at packet
precision before making it visible to the exporter.
"""
from copy import copy
from pathlib import Path

import numpy as np
from scipy import sparse

import influences
import inspect_motion
import shortwing
from production_quality import EDGE_MIN


def ease(q):
    x=np.clip(q,0.,1.)
    return x*x*(3.-2.*x)


def anchors(a):
    """Match both an elevated, folded elbow and an interior root."""
    if not shortwing.curved_tip(a) or a.h<=0:return
    shape=a.aux['torso']
    if not .20<shape.get('seam',0.)/a.h<.24:return
    stations=[]
    for side,sign in (('L',-1.),('R',1.)):
        sh,e,w=[a.index[name+side] for name in ('shoulder','elbow','wrist')]
        if a.parent[e]!=sh or a.parent[w]!=e:return
        s,b,t=a.p[[sh,e,w]]*np.array([1.,sign,1.])/a.h
        if not (.13<s[1]<.21 and .52<s[2]<.67 and .05<s[0]<.11
                and .065<b[1]-s[1]<.122 and -.165<b[0]-s[0]<-.09
                and abs(b[2]-s[2])<.03 and .062<t[1]-b[1]<.117):return
        stations.append([s,b,t])
    if np.max(np.ptp(stations,axis=0))>.027:return
    return np.mean(stations,axis=0)*a.h


def palette(a,stations):
    """Two coherent, matching bands. Avoid eyes, seams and high-variance print."""
    m=a.surface()
    v,tex,uv=m['v'],m['tex'],m['uv']
    h,w=tex.shape[:2]
    if tex.ndim!=3 or tex.shape[2]!=3 or min(h,w)<512:return
    x,y,z=v.T/a.h
    s,b,t=stations/a.h
    px=np.floor(uv*[w,h]).astype(int)
    inside=(px[:,0]>=9)&(px[:,0]<w-9)&(px[:,1]>=9)&(px[:,1]<h-9)
    sets=[]
    for sign in (-1.,1.):
        arm=sign*y
        blade=inside&(arm>s[1]-.009)&(arm<s[1]+.065)&(z>s[2]-.097)&(z<s[2]-.016)&(abs(x-b[0])<.056)
        tip=inside&(arm>b[1]+.009)&(arm<t[1])&(abs(z-b[2])<.082)&(abs(x-b[0])<.083)
        rows=[]
        for area in (blade,tip):
            ids=np.flatnonzero(area)
            if len(ids)<42:return
            chart=tex[px[ids,1],px[ids,0]].astype(float)
            color=np.median(chart,axis=0)
            stable=np.linalg.norm(chart-color,axis=1)<47.
            if stable.mean()<.54:return
            rows.append((np.median(chart[stable],axis=0),ids[stable]))
        if np.linalg.norm(rows[0][0]-rows[1][0])<113:return
        sets.append(rows)
    swatches=[]
    for pair in zip(*sets):
        if np.linalg.norm(pair[0][0]-pair[1][0])>31:return
        ids=np.concatenate([q[1] for q in pair])
        coords=np.unique(px[ids],axis=0)
        # Sample a patch large enough for filtering in the game. Work on
        # candidate chart pixels only, even when the atlas is 4096 square.
        if len(coords)>4096:coords=coords[np.linspace(0,len(coords)-1,4096,dtype=int)]
        col,row=coords.T
        shift=np.arange(-7,8)
        chips=tex[row[:,None,None]+shift[None,:,None],
                  col[:,None,None]+shift[None,None,:]].astype('f')
        color=np.mean([q[0] for q in pair],axis=0)
        target=np.linalg.norm(chips-color,axis=-1)
        cost=target.mean((1,2))+.6*target.max((1,2))
        for weight in (1.09,.964):
            metric=cost+.9*np.linalg.norm(chips.mean((1,2))-color*weight,axis=1)
            winner=np.argmin(metric)
            if target[winner].max()>89:return
            swatches.append((coords[winner]+.5)/[w,h])
    return swatches


def soften(a,stations):
    """Relax only the shoulder band, preserving wrist, feet and head mass."""
    m=a.surface()
    v=m['v']
    count=len(v)
    j=m['joints']
    w=m['weights']
    # Weld the UV charts only for the duration of the graph solve.
    u,grid=np.unique(np.round(v,3),axis=0,return_inverse=True)
    grid=grid.reshape(-1)
    pairs=grid[m['f'][:,[0,1,1,2,2,0]]].reshape(-1,2)
    pairs=np.unique(np.vstack((pairs,pairs[:,::-1])),axis=0)
    d=np.linalg.norm(u[pairs[:,0]]-u[pairs[:,1]],axis=1)
    good=d>.00005*a.h
    graph=sparse.csr_matrix((1/np.maximum(d[good],.0023*a.h),pairs[good].T),shape=(len(u),)*2)
    graph=sparse.diags(1./np.maximum(np.asarray(graph.sum(1)).ravel(),1.e-5))@graph
    fold=sparse.csr_matrix((1./np.bincount(grid)[grid],(grid,np.arange(count))))
    active=np.isin(a.names,['waist','chest','shoulderR','shoulderL','elbowR','elbowL','rollL0','rollR0'])
    row=np.arange(count)
    table=np.zeros((count,len(a.names)))
    np.add.at(table,(row[:,None],j),w)
    x,y,z=v.T/a.h
    chest=a.index['chest']
    shoulder=np.where(y<0.,a.index['shoulderL'],a.index['shoulderR'])
    original=table[:,active].copy()
    mass=original.sum(1)
    band=ease((z-.371)/.101)*(1.-ease((z-.635)/.073))
    band*=ease((abs(y)-.118)/.051)*(1.-ease((abs(y)-.264)/.062))
    band*=ease((mass-.79)/.18)
    change=band>0.
    if 'bind_vital' in m:change&=m['bind_vital']==0
    # Keep the joint driving the crest from collapsing towards the stock.
    bias=.42*ease(table[:,chest]/.4)*table[row,shoulder]
    table[row,shoulder]-=bias
    table[:,chest]+=bias
    compact=fold@table[:,active]
    for _ in range(75):compact+=.7*(graph@compact-compact)
    relaxed=compact[grid]
    relaxed*=np.divide(mass,np.maximum(1.e-7,relaxed.sum(1)))[:,None]
    table[:,active]+=(relaxed-table[:,active])*(band*.83)[:,None]
    # Keep the existing crease beneath the first row of wing feathers.
    # Full relaxation here can expose the far side of a folded wing.
    s,b,_=stations/a.h
    center=np.array([.36*s[0]+.64*b[0],.14*s[1]+.86*b[1],s[2]-.034])
    distance=np.linalg.norm((np.column_stack([x,np.abs(y),z])-center)/[.084,.028,.051],axis=1)
    hold=.33*(1.-ease((distance-.30)/.9))
    table[:,active]+=(original-table[:,active])*hold[:,None]
    ids=np.flatnonzero(change)
    order=np.argsort(-table[ids],axis=1)[:,:4]
    values=np.take_along_axis(table[ids],order,axis=1)
    m['joints'][ids]=order
    m['weights'][ids]=values/values.sum(1,keepdims=True)
    return len(ids)


def unit(v):
    return v/np.maximum(1.e-9,np.linalg.norm(v,axis=-1,keepdims=True))


def covert(a,side,start,end,radius,depth,tint,kink,low,high):
    """Closed tapered feather, with single vertices at the ends."""
    m=a.surface()
    dz=end-start
    direction=unit(dz)
    across=unit(np.cross([0.,0.,1.],direction))
    upright=unit(np.cross(direction,across))
    count,rings=12,10
    latitude=np.r_[0.,np.repeat(np.arange(1,rings),count),rings]*np.pi/rings
    angle=np.r_[0.,np.tile(np.arange(count),rings-1),0.]*2.*np.pi/count
    fraction=.5-.5*np.cos(latitude)
    # Keep the closed tips round when the wing stretches across the stock.
    profile=np.sin(latitude)*(.9+.25*fraction)
    db=profile*np.cos(angle)
    dc=profile*np.sin(angle)
    v=start+fraction[:,None]*dz
    v+=(depth*db+kink*profile*(1.-fraction))[:,None]*across
    v+=(radius*dc)[:,None]*upright
    # Bury the base of each feather in the breast. An exposed cap can
    # poke through the back when the support arm crosses under the stock.
    station=low+(high-low)*fraction
    inset=np.array([.044,.062 if side=='L' else -.062,-.028])*a.h
    v+=(1.-ease((station-.19)/.35))[:,None]*inset
    uv=tint+np.column_stack([10.*(fraction-.5),4.*dc])/m['tex'].shape[:2][::-1]
    faces=[]
    for i in range(1,rings+1):
        for k in range(count):
            p=1+(i-1)*count+k
            q=1+(i-1)*count+(k+1)%count
            if i==1:faces.append((q,0,p))
            elif i==rings:faces.append((len(v)-1,q-count,p-count))
            else:faces.extend(((p,q-count,p-count),(q,q-count,p)))
    faces=np.array(faces)
    pa,pb,pc=v[faces].transpose(1,0,2)
    normals=np.zeros_like(v)
    np.add.at(normals,faces,np.cross(pc-pa,pb-pa)[:,None])
    normals=unit(normals)
    # Taper the joint mix along the length of the blade. The clavicle
    # keeps the interior fan from twisting with the first arm segment.
    f=np.clip((station-.5)*.91+.5,0.,1.)
    bow=np.sin(np.pi*f)*.085
    root=(1.-f)*(1.-bow)
    tip=f*(1.-bow)
    # Anchor the first row at the breast. The outer fan travels with the arm.
    base=root*(.495-.265*ease((station-.16)/.54))
    weights=np.column_stack([base,root-base+bow,tip*.29,tip*.71])
    bones=np.array([a.index['chest'],*[a.index[name+side] for name in ('clavicle','shoulder','elbow')]])
    order=np.argsort(-weights,axis=1)
    return dict(v=v,n=normals,uv=uv,joints=bones[order],weights=np.take_along_axis(weights,order,axis=1),
                f=faces,tan=np.tile([*direction,1.],(len(v),1)),bind_vital=np.zeros(len(v)))


def insert(a,stations,tones):
    m=a.surface()
    s,b,t=stations
    plumage=[]
    for side,sign in (('L',-1.),('R',1.)):
        w=.053*a.h
        start=np.array([.216*s[0],.75*sign*s[1],s[2]-.022*a.h])
        end=np.array([b[0],sign*(b[1]+.47*(t[1]-b[1])),s[2]])
        def feather(lo,hi,width,depth,color,ox0,ox1,oz0,oz1,bend):
            p=start+(end-start)*lo+[ox0*w,0.,oz0*w]
            q=start+(end-start)*hi+[ox1*w,0.,oz1*w]
            plumage.append(covert(a,side,p,q,width*w,depth*w,tones[color],sign*w*bend,lo,hi))
        # Stagger the overlapping tips to follow the leading edge.
        feather(-.08,1.04,1.44,1.11,3,0.,-.06,-.23,-.11,.02)
        for k in (-1.,0.,1.):
            feather(.049,1.02-.065*abs(k)+.064*k,.67,.76,2 if k>=0 else 3,
                    -.75,-.53,.44*k+.21,.96*k-.45,.185)
        for k in (-1.,0.,1.):
            feather(-.075,.716-.048*abs(k)+.067*k,.777,.835,1 if k<0 else 0,
                    -.78,-1.35,.58*k+.14,1.015*k-.6,.21)
    count=len(m['v'])
    v0=count
    faces=[m['f']]
    for patch in plumage:
        faces.append(patch['f']+count)
        count+=len(patch['v'])
    m['f']=np.concatenate(faces).astype(m['f'].dtype)
    for name in ('v','n','uv','tan','bind_vital','weights','joints'):
        if name in m:m[name]=np.concatenate([m[name],*[q[name] for q in plumage]]).astype(m[name].dtype)
    return count-v0


def apply(a,clips,quantize):
    if len(clips)!=51 or Path('reference.jpg').exists():return
    stations=anchors(a)
    if stations is None:return
    m=a.surface()
    # Fourteen closed feathers must still fit the original packet reader.
    if len(m['v'])+1540>260000 or m['f'].size+9072>900000:return
    tones=palette(a,stations)
    if tones is None:return
    before=inspect_motion.packet_review(a,clips,quantize)
    affected=[k for k in before['warnings'] if k.startswith('aim_') and before['tracks'][k]['p01']<EDGE_MIN[0]]
    if len(affected)<2:return
    draft=copy(a)
    draft.m=dict(m,weights=m['weights'].copy(),joints=m['joints'].copy())
    changed=soften(draft,stations)
    # The seeded edge sample changes when the patch adds triangles.
    # Audit the old edge set first so that no defect can disappear by chance.
    retained=inspect_motion.packet_review(draft,clips,quantize)
    added=insert(draft,stations,tones)
    after=inspect_motion.packet_review(draft,clips,quantize)
    def worst(report):
        values=report['tracks']
        return dict(low=min(v['p01'] for v in values.values()),high=max(v['p99'] for v in values.values()),
                    warnings=report['warnings'])
    old,kept,new=map(worst,(before,retained,after))
    def improved(report):
        return (not report['blockers'] and not report['warnings']
                and all(report['tracks'][k]['p01']>before['tracks'][k]['p01'] for k in affected))
    accepted=(not before['blockers'] and improved(retained) and improved(after)
              and min(kept['low'],new['low'])>old['low']+.024
              and max(kept['high'],new['high'])<old['high']+.06)
    if accepted:
        import palmfit
        draft.__dict__.pop('_skin_grips',None)
        for k in range(2):
            x,area=palmfit.samples(a,k)
            y,proposed=palmfit.samples(draft,k)
            if not (len(x) and np.array_equal(x,y) and np.array_equal(area,proposed)
                    and np.array_equal(m['joints'][x],draft.m['joints'][x])
                    and np.array_equal(m['weights'][x],draft.m['weights'][x])):
                accepted=False
                break
    if accepted:
        n=len(m['v'])
        if not np.array_equal((influences.face(a)*influences.quantize(a)).sum(1),
                              (influences.face(draft)*influences.quantize(draft)).sum(1)[:n]):
            raise ValueError('Wing patch crossed the head region')
        a.m=draft.m
        a.__dict__.pop('_skin_grips',None)
        a.__dict__.pop('soles',None)
    return dict(applied=accepted,adjusted_rows=changed,added=added,affected=affected,before=old,retained=kept,
                after=new,package=after if accepted else before)
