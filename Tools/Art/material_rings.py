"""Track closed material rings on final Unreal skin samples.

The same points on the same triangles are measured through every frame.
Ring area is the magnitude of the polygon's vector area in 3D. This is
sensitive to folding out of plane. It does not claim enclosed volume.
Compare with the best fitting 3D transformation of each plane, the
actual length of the perimeter, surface strain and two views.
"""
import collections
import re
from skin_motion import *


def basis(axis):
    side=unit(np.cross(axis,np.eye(3)[np.argmin(abs(axis))]))
    return np.array([side,np.cross(axis,side)])


def candidates(s,start,end,frac):
    a,b=s.rest[[start,end]]
    axis=unit(b-a)
    length=norm(b-a)
    if length<1.e-3:return
    center=a+frac*(b-a)
    # Query a local sphere, then keep only triangles cutting this plane.
    coords=s.p-center
    search=np.flatnonzero((np.abs(coords).max(axis=1)<max(22.,2.55*length)))
    front=coords@axis
    f=s.tri
    side=front>=0
    nf=side[f].sum(1)
    local=np.zeros(len(s.p),bool)
    local[search]=True
    f=f[(nf>0)&(nf<3)&local[f].all(1)]
    if len(f)==0:return
    crossing=(side[f]!=side[np.roll(f,-1,axis=1)])
    x,y=f[crossing],np.roll(f,-1,axis=1)[crossing]
    # Only join repeated corners with identical bind geometry and identical
    # skin influences. An open garment or a pair of touching lips stays open.
    key=np.stack([s.equivalent[x],s.equivalent[y]],axis=1)
    key.sort(axis=1)
    _,indices,inverse,counts=np.unique(key,return_index=True,return_inverse=True,axis=0,return_counts=True)
    graph=collections.defaultdict(list)
    for i,j in inverse.reshape(-1,2):
        graph[i].append(j)
        graph[j].append(i)
    remaining=set(graph)
    while remaining:
        first=min(remaining)
        component={first}
        todo=[first]
        while todo:
            i=todo.pop()
            for j in graph[i]:
                if j not in component:
                    component.add(j)
                    todo.append(j)
        remaining-=component
        if len(component)<9 or any(counts[i]!=2 for i in component):continue
        chain=[first,graph[first][0]]
        while chain[-1]!=first and len(chain)<=len(component):
            i,j=chain[-2:]
            u,v=graph[j]
            chain.append(u if v==i else v)
        if len(chain)!=len(component)+1 or chain[-1]!=first:continue
        take=indices[chain[:-1]]
        i,j=x[take],y[take]
        mix=front[i]/(front[i]-front[j])
        cut=coords[i]+(coords[j]-coords[i])*mix[:,None]
        if np.max(norm(cut))>max(13.,1.72*length):continue
        uv=cut@basis(axis).T
        r=np.roll(uv,-1,axis=0)
        cross=uv[:,0]*r[:,1]-uv[:,1]*r[:,0]
        theta=np.arctan2(cross,(uv*r).sum(1))
        if abs(theta.sum())<6.:continue # The segment must actually pierce the loop.
        area=abs(cross.sum())*.5
        arc=norm(r-uv)
        if area<.28 or area>2.6*length*length:continue
        if 4*np.pi*area/arc.sum()**2<.36:continue
        if norm(np.average(uv,axis=0,weights=arc))>.56*np.sqrt(area/np.pi):continue
        local=np.isin(s.links,[start,end])
        share=(s.weights*local).sum(axis=1)
        owning=np.average(share[i]*(1-mix)+share[j]*mix,weights=arc)
        if owning<.52:continue
        yield (owning,area,i,j,mix,uv,arc)


def measure(s,match,frames):
    _,area,a,b,u,uv,arc=match
    p=s.points(a,frames)
    q=p+(s.points(b,frames)-p)*u[None,:,None]
    weight=(arc+np.roll(arc,1))*.5/arc.sum()
    q-=np.sum(q*weight[None,:,None],axis=1)[:,None,:]
    B=uv-(uv*weight[:,None]).sum(0)
    transform=np.linalg.solve(B.T@(weight[:,None]*B),B.T*weight)
    axes=np.linalg.svd(transform[None]@q,compute_uv=False)
    edge=np.roll(q,-1,axis=1)
    vector=np.cross(q,edge)
    now=vector.sum(axis=1)*.5
    ratio=norm(now)/area
    # A tightly folded patch can cancel its own vector area. Show it as a
    # suspect measurement, not a reliable width or volume loss.
    complex_loop=2*norm(now)<.78*norm(vector).sum(axis=1)
    length=norm(edge-q).sum(axis=1)/arc.sum()
    return np.column_stack([ratio,axes[:,1],axes[:,0],length,complex_loop])


def links(s):
    for j,parent in enumerate(s.parent):
        if parent<0:continue
        if re.fullmatch(r'(elbow|carpal|hock|knee|ankle|wrist|front|back|palm|clawElbow|claw)[RL]|t\d+_[1-9]',s.bones[j]):
            yield parent,j


def weld(s):
    # Identical weights, not proximity. Coefficient and index reordering
    # are normalized before assigning common edge IDs.
    bind=(s.p+0.).view('u8')
    slots=np.where(s.weights>0,s.links.astype('i4')*256+np.rint(s.weights*255).astype('i4'),-1)
    slots.sort(axis=1)
    _,s.equivalent=np.unique(np.hstack([bind,slots.view('u8')]),axis=0,return_inverse=True)
    s.equivalent=s.equivalent.ravel()


def evaluate(s,planes=(.25,.5,.75)):
    weld(s)
    labels=[]
    data=[]
    for p,j in links(s):
        for frac in planes:
            options=list(candidates(s,p,j,frac))
            if not options:continue
            ring=max(options,key=lambda x:x[0])
            labels.append(dict(start=s.bones[p],end=s.bones[j],fraction=float(frac),count=len(ring[2]),
                               ownership=round(float(ring[0]),6),area_cm2=round(float(ring[1]),6)))
            data.append(measure(s,ring,slice(None)))
    if not labels:return None
    result=np.array(data)
    assert np.isfinite(result).all()
    assert (result>=0).all()
    return labels,result


def check(tag,key):
    s=Skin(tag,key)
    rings=evaluate(s)
    if not rings:return dict(key=key,loops=0)
    labels,d=rings
    np.savez_compressed(SAVED/tag/(key+'-rings.npz'),labels=json.dumps(labels),results=d,info=s.info)
    worst=[]
    for group in [list(range(6)),[6,7,8],[9]]:
        ids=np.flatnonzero(np.isin(s.test,group))
        if not len(ids):continue
        r=d[:,ids]
        k,t=np.unravel_index(r[:,:,0].argmin(),r.shape[:2])
        worst.append(dict(area_ratio=round(float(r[k,t,0]),5),min_axis=round(float(r[k,t,1]),5),
                    max_axis=round(float(r[k,t,2]),5),length_ratio=round(float(r[k,t,3]),5),
                    folded=bool(r[k,t,4]),section=labels[k],pose=s.describe(ids[t])))
    print(key,len(labels),' '.join('%s %.1f%% %d/%d'%(
        obj['section']['end'],100*obj['area_ratio'],obj['pose']['test'],obj['pose']['frame'])for obj in worst),flush=True)
    return dict(key=key,loops=len(labels),frames=s.frames,folded=int(d[:,:,4].sum()),minima=worst)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('tag')
    p.add_argument('keys',nargs='*')
    p.add_argument('--out',type=Path)
    a=p.parse_args()
    selection=a.keys or sorted(file.stem for file in (SAVED/a.tag).glob('*.nsb'))
    assert selection
    items=[check(a.tag,k) for k in selection]
    if a.out:a.out.write_text(json.dumps(dict(description=__doc__,
        planes=[.25,.5,.75],items=items),indent=2)+'\n')
