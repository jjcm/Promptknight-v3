"""Repair open surface loops on a Sabin character before motion fitting.

A manifold proxy supplies triangle connectivity only. Never decimate the
textured sculpture here. Every new corner inherits the exact position and
skin weights of an existing point. Shade the small replacement charts
using the colors directly on their surviving boundaries.
"""
from pathlib import Path
import json,shutil,argparse
import numpy as np
import cv2
from scipy.spatial import cKDTree
import pose,studio

def secure(actor,faces):
    """Reject triangles which open like a web between two moving parts.

    Probe the fingertips, weapon mounts, crouch, jump and planted extrema
    on the rig before recording any new footage. Compare edge lengths in
    world space after four-influence skinning. Preserve uniform patches,
    including very small ones at a UV seam.
    """
    m=actor.surface()
    points,index=np.unique(faces,return_inverse=True)
    index=index.reshape(-1,3)
    bases=m['v'][points].astype('d')
    links=m['joints'][points].astype('i')
    weight=m['weights'][points].astype('d')
    i=index.ravel()
    j=np.roll(index,-1,axis=1).ravel()
    rest=np.linalg.norm(bases[i]-bases[j],axis=1)
    quota=np.minimum(rest*1.51+.153,rest+.756)
    cap=quota**2
    keep=np.ones(len(i),bool)
    probes=[(k/8.,dict(speed=2.,direction=(0.,-.85,0.,.85)[k%4])) for k in range(8)]
    probes+=[(.11,dict(air=1.)),(.63,dict(crouch=1.)),(.82,dict(idle=.66))]
    for g in range(5):
        probes.extend([(.1,dict(g=g,pitch=.47)),(.4,dict(g=g,aim=.0,speed=1.5,pitch=-.36)),
                      (.57,dict(g=g,aim=.86,crouch=.8,kick=.9)),(.21,dict(g=g,reload=.85,pitch=-.32))])
    for phase,options in probes:
        trial=pose.sample(actor,phase,**options)
        offset=trial.p-np.einsum('kij,kj->ki',trial.r,actor.p)
        current=np.einsum('vj,vjal,vl->va',weight,trial.r[links],bases)+np.einsum('vj,vja->va',weight,offset[links])
        keep&=((current[i]-current[j])**2).sum(1)<cap
    return keep.reshape(-1,3).all(1)

def loops(actor,span):
    m=actor.surface()
    import pymeshlab as ml
    v=m['v']
    p,ids,inv=np.unique(v.round(4),axis=0,return_index=True,return_inverse=True)
    tri=inv.ravel()[m['f']]
    directed=np.vstack([tri[:,[0,1]],tri[:,[1,2]],tri[:,[2,0]]])
    edges,counts=np.unique(np.sort(directed,axis=1),axis=0,return_counts=True)
    before=int((counts==1).sum())
    if before<4:return
    mesh=ml.MeshSet()
    mesh.add_mesh(ml.Mesh(vertex_matrix=v[ids].astype('d'),face_matrix=tri[:,::-1].astype('i4')))
    mesh.meshing_remove_duplicate_faces()
    mesh.meshing_remove_null_faces()
    mesh.meshing_repair_non_manifold_edges(method=0)
    mesh.meshing_repair_non_manifold_vertices(vertdispratio=0.)
    mesh.meshing_close_holes(maxholesize=485,newfaceselected=True,refinehole=False,selfintersection=False)
    patch=mesh.current_mesh()
    corners=patch.face_matrix()[patch.face_selection_array()][:,::-1]
    if not len(corners):return
    dis,correspond=cKDTree(v[ids]).query(patch.vertex_matrix())
    if dis.max()>.001:raise ValueError("Proxy changed seam position")
    cut=correspond[corners]
    xyz=p[cut]
    vector=xyz-np.roll(xyz,-1,axis=1)
    longest=np.linalg.norm(vector,axis=2).max(1)
    area=np.linalg.norm(np.cross(vector[:,0],vector[:,1]),axis=1)*.5
    # Suppress bridges between distant regions, coincident back faces and
    # chords that would span two moving parts on unrelated joints.
    active=np.flatnonzero((area>1.e-4)&(longest<min(8.25,span*.056)))
    present={tuple(t) for t in np.sort(tri,axis=1)}
    insert=[]
    weights=m['weights']
    links=m['joints']
    for i in active:
        key=tuple(sorted(cut[i]))
        if key in present:continue
        prev=ids[cut[i]]
        if len(set(links[prev,0]))>1 and longest[i]>.72:
            sets=[set(js[ws>.111]) for js,ws in zip(links[prev],weights[prev])]
            if not set.intersection(*sets):continue
        present.add(key)
        insert.append(i)
    if not insert:return
    added=cut[insert]
    eligible=secure(actor,ids[added])
    insert=np.asarray(insert)[eligible]
    added=added[eligible]
    if not len(added):return
    # Keep only high-quality, small patches under the actor's size budget.
    limit=min(12900,(155000-len(v))//3,144000-len(tri))
    if len(added)>limit:return
    used=ids[added]
    joints=m['joints'][used]
    top=np.bincount(joints[:,:,0].ravel().astype(int))
    combined=np.vstack([tri,added])
    e=np.vstack([combined[:,[0,1]],combined[:,[1,2]],combined[:,[2,0]]])
    c=np.unique(np.sort(e,axis=1),axis=0,return_counts=True)[1]
    remaining=int((c==1).sum())
    if remaining>=before:return
    stats=dict(open_edges=before,remaining=remaining,discarded=int((~eligible).sum()),triangles=len(added),affected=top.tolist(),
               max_chord=round(float(longest[insert].max()),5),area=round(float(area[insert].sum()),4))
    return used,stats,area[insert]


def stress(a,clips):
    """Cull weak new faces after the final edit. Preserve the original UV islands.

    A sparse row encodes the difference of two linear blend skinning sums.
    Test both float GLB weights and byte UE weights at every recorded frame,
    including secondary joints and the solved weapon holds.
    """
    meta=a.folder/'undercoat.json'
    if not meta.is_file():return
    entry=json.loads(meta.read_text()).get('stitch')
    if not entry or not clips:return
    from scipy.sparse import coo_matrix
    n=entry['triangles']
    m=a.surface()
    triangles=m['f'][-n:]
    start=len(m['v'])-3*n
    assert np.array_equal(triangles.ravel(),np.arange(start,len(m['v'])))
    v=m['v'][start:].astype('d')
    links=m['joints'][start:].astype(int)
    w=m['weights'][start:].astype('d')
    import influences
    byte=influences.quantize(a)[start:]
    unit=np.column_stack([v,links,w])
    _,unique,index=np.unique(unit,axis=0,return_index=True,return_inverse=True)
    ids=index.reshape(n,3)
    pairs,pick=np.unique(np.sort(np.stack([ids.ravel(),np.roll(ids,1,axis=1).ravel()],axis=1),axis=1),axis=0,return_inverse=True)
    i,j=pairs.T
    points=v[unique]
    bones=links[unique]
    row=np.broadcast_to(np.arange(len(bones))[:,None,None],(len(bones),4,4))
    col=bones[:,:,None]*4+np.arange(4)
    src=np.concatenate((points[:,None]-a.p[bones],np.ones((len(bones),4,1))),axis=2)
    base=np.linalg.norm(points[i]-points[j],axis=1)
    peak=base.copy()
    frames=[pose for clip in clips.values() for pose in clip['poses']]
    if not frames:return
    rot=np.stack([p.r for p in frames])
    pos=np.stack([p.p for p in frames])
    mat=np.concatenate((rot,pos[:,:,:,None]),axis=3)
    inputs=np.ascontiguousarray(mat.transpose(1,3,0,2).reshape(len(a.names)*4,-1),'f')
    for weight in (w,byte/255.):
        data=src*weight[unique,:,None]
        influence=coo_matrix((data.ravel(),(row.ravel(),col.ravel())),shape=(len(points),len(a.names)*4)).tocsr()
        matrix=(influence[i]-influence[j]).astype('f')
        matrix.eliminate_zeros()
        for lo in range(0,len(base),544):
            batch=matrix[lo:lo+544]@inputs
            values=batch.reshape(len(batch),-1,3)
            dist=np.sqrt(np.einsum('ijk,ijk->ij',values,values).max(1))
            peak[lo:lo+len(batch)]=np.maximum(peak[lo:lo+len(batch)],dist)
    extra=peak-base
    safe=extra<np.minimum(.159+.92*base,1.275)
    keep=safe[pick.reshape(n,3)].all(1)
    measure=np.zeros(len(base),bool)
    measure[pick.reshape(n,3)[keep]]=True
    def top(mask):
        return dict(max_extension_cm=round(float(extra[mask].max(initial=0)),5),
                    p95_extension_cm=round(float(np.percentile(extra[mask],95)),5) if np.any(mask) else 0.,
                    overstretched=int(((~safe)&mask).sum()))
    result=dict(frames=len(frames),prior=top(np.ones(len(base),bool)),retained=top(measure),
                checked=n,removed=int((~keep).sum()),surviving=int(keep.sum()))
    print(a.key,'motion seams',result['removed'],'of',n,'removed, maximum extension',
          result['prior']['max_extension_cm'],'->',result['retained']['max_extension_cm'],'cm',flush=True)
    if keep.all():return result
    for field in ('v','uv','joints','weights','n','tan','bind_vital'):
        if field not in m:continue
        m[field]=np.concatenate([m[field][:start],m[field][start:][np.repeat(keep,3)]])
    m['f']=m['f'][:len(m['f'])-result['removed']]
    assert m['f'].max()<len(m['v'])
    return result

def tones(m,faces):
    # Across split UV seams sample all adjacent triangles just inside the
    # edge. A trimmed estimate excludes texture padding and dark pinholes.
    p,inv=np.unique(m['v'].round(4),axis=0,return_inverse=True)
    inv=inv.ravel()
    ids=inv[faces]
    tri=m['f']
    mask=np.any(np.isin(inv[tri],ids),axis=1)
    faces=tri[mask]
    uv=m['uv'][faces]
    center=uv.mean(1,keepdims=True)
    sample=uv*.79+center*.21
    tex=m['tex']
    samples=cv2.remap(tex,np.ascontiguousarray(sample*len(tex)-.5,'f'),None,
                            cv2.INTER_LINEAR,borderMode=cv2.BORDER_REPLICATE) if len(faces)<31300 else None
    if samples is None:
        xy=np.floor(sample*len(tex)).astype('i').clip(0,len(tex)-1)
        samples=tex[xy[:,:,1],xy[:,:,0]]
    idx=inv[faces].ravel()
    order=np.argsort(idx)
    cells=idx[order]
    limits=np.r_[0,1+np.flatnonzero(cells[1:]!=cells[:-1]),len(order)]
    groups=np.zeros((len(p),3))
    colors=samples.reshape(-1,3)[order]
    for a,b in zip(limits[:-1],limits[1:]):
        groups[cells[a]]=np.median(colors[a:b],axis=0)
    return groups[ids]

def insert(m,faces,colors,area,prior=0):
    width=len(m['tex'])
    n=len(faces)
    weights=np.sqrt(np.maximum(0,area))
    tile=np.clip(np.ceil(9.*weights/np.maximum(.09,np.median(weights))),6,31).astype(int)
    def place(sizes):
        xy=np.zeros((len(sizes),2),int)
        x=y=h=0
        for i in np.argsort(-sizes):
            side=int(sizes[i])
            if x+side>width:x,y,h=0,y+h,0
            xy[i]=[x,y]
            h=max(h,side)
            x+=side
        return xy,y+h
    xy,rows=place(tile)
    capacity=width//9
    while rows>capacity and tile.max()>5:
        tile=np.maximum(5,(tile*.87).astype(int))
        xy,rows=place(tile)
    if rows+prior>width*.36:raise ValueError('chart overflow')
    block=np.zeros((rows,width,3),'u1')
    coords=np.zeros((n,3,2))
    # Allocate each triangle a cell including its own two-sided gutter.
    for size in np.unique(tile):
        k=np.flatnonzero(tile==size)
        X,Y=xy[k].T
        a,b=np.mgrid[:size,:size]
        inset=max(.945,min(2.15,.19*size))
        coords[k]=xy[k,None]+inset+np.array([[0.,0.],[1.,0.],[0.,1.]])*(size-2*inset)
        uv=np.clip((np.stack([b,a],axis=2)+.5-inset)/(size-2*inset),0.,1.)
        bc=np.dstack([np.maximum(0.,1.-uv.sum(2)),uv])
        bc/=bc.sum(2,keepdims=True)
        color=np.einsum('xyv,nvc->nxyc',bc,colors[k])
        block[Y[:,None,None]+a,X[:,None,None]+b]=np.rint(color).clip(0.,255.).astype('u1')
    coords[:,:,1]+=width-rows
    old_total=int(round(prior*(width-rows)/width))
    height=width-rows
    body=height-old_total
    keep=float(body)/(width-prior)
    out=dict(m,tex=np.vstack([cv2.resize(m['tex'],(width,height),interpolation=cv2.INTER_AREA),block]))
    out['f']=np.vstack([m['f'],len(m['v'])+np.arange(faces.size,dtype='i4').reshape(n,3)])
    out['uv']=np.vstack([m['uv']*[1.,keep],coords.reshape(-1,2)/width])
    for field in ('v','n','tan','joints','weights'):
        out[field]=np.vstack([m[field],m[field][faces.ravel()]])
    return out,old_total+rows

def stitch(a,dest):
    info=a.folder/'undercoat.json'
    before=json.loads(info.read_text()) if info.exists() else {}
    if 'stitch' in before:return
    m=a.surface()
    fitted=loops(a,max(a.size))
    import armour
    body,bearing=armour.bearing(a,m)
    if not fitted and not bearing:return
    width=len(body['tex'])
    rows=bearing+int(round(before.get('rows',0)*(width-bearing)/width))
    if bearing:before['bearing']=dict(height=bearing,offset=width-bearing)
    if fitted:
        faces,report,area=fitted
        color=tones(m,faces)
        result,rows=insert(body,faces,color,area,rows)
        if bearing:
            strips=width-(rows-bearing)
            before['bearing']['height']=int(round(bearing*strips/width))
            before['bearing']['offset']=width-rows
        before['stitch']=report
        print(a.key,report['open_edges'],'to',report['remaining'],'open edges;',report['triangles'],'patches',rows,'rows',flush=True)
    else:result=body
    assert result['f'].max()<len(result['v']) and result['uv'].min()>-.001 and result['uv'].max()<1.001
    before.update(rows=rows)
    dest.mkdir(exist_ok=True,parents=True)
    if dest!=a.folder:
        for filename in ('rig.json','trim.npy'):
            if (a.folder/filename).exists():shutil.copy(a.folder/filename,dest/filename)
    elif (dest/'anchors.npz').is_file():
        raise ValueError('Repair before fitting contacts')
    np.savez(dest/'surface.npz',**result)
    (dest/'undercoat.json').write_text(json.dumps(before,indent=2))
    return result

if __name__=='__main__':
    import faceview
    p=argparse.ArgumentParser()
    p.add_argument('keys',nargs='+')
    p.add_argument('--bind',action='store_true')
    p.add_argument('--study')
    p.add_argument('--base')
    opt=p.parse_args()
    for key in opt.keys:
        a=pose.Actor(key) if opt.bind else faceview.actor(key)
        local=Path('Expressions')/key
        if opt.base and (local/opt.base/'surface.npz').is_file():a=pose.Actor(local/opt.base)
        stitch(a,local/opt.study if opt.study else a.folder)
