"""Close and articulate thin leaf ears, helmet plumes and similar fragmented tufts.

Run on Sabin's geometry interpreter. Select entire geometric components only.
The fitted piece is derived from the original mesh samples and local palette.
"""
from pathlib import Path
import argparse,json,shutil
import numpy as np
from scipy import ndimage as ndi
from scipy.spatial import cKDTree
from scipy.sparse import coo_matrix,csgraph
import trimesh
import cv2
import studio,pose

def groups(a):
    m=a.surface()
    xyz,ind,inv=np.unique(m['v'].round(3),axis=0,return_index=True,return_inverse=True)
    inv=inv.ravel()
    f=inv[m['f']]
    graph=coo_matrix((np.ones(f.size),(f.ravel(),np.roll(f,1,axis=1).ravel())),shape=(len(xyz),)*2)
    count,label=csgraph.connected_components(graph,directed=False)
    if count<8:return
    head=a.index['head']
    active=(m['joints'][ind]==head)
    mass=(active*m['weights'][ind]).sum(1)
    size=np.bincount(label)
    where=np.bincount(label,weights=mass)/size
    main=np.argmax(np.bincount(label,weights=mass))
    stable=xyz[(label==main)&(mass>.68)]
    if len(stable)<240:return
    tree=cKDTree(stable)
    eligible=(where>.971)
    eligible[main]=False
    picked=np.flatnonzero(eligible[label])
    if len(picked)<150:return
    points=xyz[picked]
    links=cKDTree(points).query_pairs(max(.63,.0073*a.h),output_type='ndarray')
    i,j=label[picked[links]].T
    glue=coo_matrix((np.ones(i.shape),(i,j)),shape=(count,count))
    _,components=csgraph.connected_components(glue,directed=False)
    for n in sorted(set(components[label[picked]])):
        parts=np.flatnonzero(components==n)
        if len(parts)<8:continue
        region=np.flatnonzero(np.isin(label,parts))
        if len(region)<146:continue
        p=xyz[region]
        d,near=tree.query(p)
        span=float(np.ptp(p,axis=0).max())
        radius=float(np.quantile(d,.9))
        base=stable[near[d<=np.quantile(d,.053)]].mean(0)
        metrics=dict(points=len(region),pieces=len(parts),width=round(span,2),exposure=round(radius,2),
                  attachment=round(float(min(d)),2),center=p.mean(0).round(2).tolist(),base=base.round(2).tolist())
        select=np.isin(label[f[:,0]],parts)
        yield select,metrics,tree,stable

def repair(a,selected,metrics,density=.033,detail=4100):
    import undercoat
    from skimage.measure import marching_cubes
    import pymeshlab
    m=a.surface()
    select=dict(m,f=m['f'][selected])
    mesh=trimesh.Trimesh(select['v'],select['f'],process=False)
    points,color=undercoat.samples(mesh,select,132000)
    center=np.asarray(metrics['base'])
    width=metrics['width']
    size=width/123.
    origin=np.minimum(points.min(0),center)-size*17
    xyz=(points-origin)/size
    start=(center-origin)/size
    sample=xyz.round().astype('i')
    vol=np.zeros(np.maximum(sample.max(0),start.astype('i'))+18,'?')
    vol[tuple(sample.T)]=True
    if density<=0.:density=float(np.interp(width,[9.,23.],[.061,.019]))
    # Keep a material connection with the hairline, even for a leaf that
    # was only a single thin disconnected face in the original sculpture.
    end=xyz[np.argmin(np.linalg.norm(xyz-start,axis=1))]
    link=end-start
    if np.linalg.norm(link)>.001:
        origin0=start-link/np.linalg.norm(link)*1.38
        seeds=np.linspace(origin0,end,54)
        vol[tuple(np.rint(seeds).astype('i').T)]=True
    d=ndi.distance_transform_edt(~vol)
    shell=ndi.binary_fill_holes(d<density*123+3.66)
    inside=ndi.distance_transform_edt(shell)-3.66
    field=ndi.gaussian_filter(np.clip(inside,-3.4,3.4).astype('f'),1.84)
    outer=field>.53
    label,n=ndi.label(outer)
    largest=1+np.argmax(np.bincount(label.ravel())[1:])
    field[~ndi.binary_dilation(label==largest,iterations=4)]=-1.
    verts,faces,*_=marching_cubes(field,.53,allow_degenerate=False)
    verts=origin+verts*size
    model=pymeshlab.MeshSet()
    model.add_mesh(pymeshlab.Mesh(vertex_matrix=verts,face_matrix=faces))
    model.meshing_decimation_quadric_edge_collapse(targetfacenum=detail,qualitythr=.45,
           preservenormal=True,optimalplacement=True,planarquadric=True,autoclean=True)
    piece=trimesh.Trimesh(model.current_mesh().vertex_matrix(),model.current_mesh().face_matrix())
    piece.fix_normals(multibody=True)
    if piece.volume<0:piece.invert()
    if not piece.is_volume or piece.area<width**2*.12:raise ValueError('could not close accessory')
    limit=np.linalg.norm(piece.vertices-center,axis=1)
    tip=piece.vertices[limit>np.quantile(limit,.924)].mean(0)
    delta=tip-center
    R=float(np.linalg.norm(delta))
    if R<width*.48 or R<2.:raise ValueError('ambiguous direction')
    axis=delta/R
    stations=np.array([0.,.315,.637])
    positions=[center]
    for u in stations[1:]:
        around=(piece.vertices-center)@axis/R
        field=np.exp(-.5*((around-u)/.128)**2)
        positions.append(np.average(piece.vertices,axis=0,weights=field))
    metrics.update(tip=tip.tolist(),joints=np.array(positions).tolist(),length=R)
    return piece,points,color

def close(a,density=.033):
    import undercoat
    if a.kind!='biped' or (a.folder/'undercoat.json').is_file():return
    candidates=[]
    for select,meta,*_ in groups(a):
        if meta['attachment']>max(.88,.011*a.h):continue
        if meta['exposure']<max(.019*a.h,.195*meta['width']):continue
        if meta['width']>a.h*.31:continue
        candidates.append((select,meta))
    if not 1<=len(candidates)<=3:return
    pieces=[]
    labels=[]
    m=a.surface()
    discard=np.zeros(len(m['f']),bool)
    for select,metrics in candidates:
        try:pieces.append(repair(a,select,metrics,density))
        except ValueError as exc:
            print('Preserving source',exc,flush=True)
            continue
        labels.append(metrics)
        discard|=select
    if not len(pieces):return
    n=int(sum(len(p.vertices) for p,_,_ in pieces))
    surface=trimesh.util.concatenate([p for p,_,_ in pieces])
    assert len(surface.vertices)==n
    width=m['tex'].shape[0]
    rows=width//14
    inds,f,uv,atlas=undercoat.atlas(surface,np.vstack([q for _,q,_ in pieces]),
                      np.vstack([c for _,_,c in pieces]),width,rows)
    # Surface weights on the reader's temporary bind are rigid to the head.
    # During export three additional joints per ornament distribute the bend.
    base=m['f'][~discard]
    used=np.unique(base)
    reindex=np.full(len(m['v']),-1,dtype=np.int32)
    reindex[used]=np.arange(len(used))
    result={key:m[key][used] for key in ('v','n','uv','tan','weights','joints')}
    result['uv']=result['uv']*[1.,(width-rows)/width]
    result['f']=np.vstack([reindex[base],f+len(used)])
    result['tex']=np.vstack([cv2.resize(m['tex'],(width,width-rows),interpolation=cv2.INTER_AREA),atlas])
    normals=surface.vertex_normals[inds]
    ax=np.eye(3)[np.argmin(abs(normals),axis=1)]
    extra=dict(v=surface.vertices[inds],n=normals,tan=np.column_stack([studio.normalize(np.cross(ax,normals)),np.ones(len(normals))]),
               uv=uv,weights=np.tile([1.,0.,0.,0.],(len(inds),1)),joints=np.tile([a.index['head'],0,0,0],(len(inds),1)))
    for k,value in extra.items():result[k]=np.vstack([result[k],value]).astype(m[k].dtype)
    counts=np.cumsum([len(p.vertices) for p,_,_ in pieces])
    clusters=np.searchsorted(counts,inds,side='right')
    closest=np.linalg.norm(result['v'][len(used):]-result['v'][:len(used)].mean(0),axis=1).max()
    if not np.isfinite(closest) or len(result['v'])>160000:raise ValueError("unexpected surface")
    meta=dict(attachments=labels,start=len(used),rows=rows,original_points=len(m['v']),kind='tuft',
              original_faces=len(m['f']),faces=len(result['f']),removed=int(discard.sum()),added=len(f))
    return result,clusters,meta

def apply(a,dest,density=.033,compare=False):
    result=close(a,density)
    if not result:return
    m,clusters,meta=result
    dest.mkdir(exist_ok=True,parents=True)
    if dest!=a.folder:shutil.copy(a.folder/'rig.json',dest/'rig.json')
    else:
        if (dest/'anchors.npz').is_file():raise RuntimeError('Run before contact fitting')
        shutil.copy(dest/'surface.npz',dest/'outer.npz')
    np.savez(dest/'surface.npz',**m)
    (dest/'undercoat.json').write_text(json.dumps(meta,indent=2))
    np.save(dest/'trim.npy',clusters)
    print(a.key,len(meta['attachments']),'tufts',meta['removed'],'faces replaced,',meta['added'],'inserted',flush=True)
    if compare:
        c=a.at('head')+np.array([0.,0.,a.h*.123])
        h=max(a.h*.328,60.)
        lens=[]
        for original in (a.surface(),m):
            for yaw in (0,76,146):
                img,_=studio.project(original,572,522,studio.camera(yaw,7),h/522.,261,c)
                img[img[:,:,3]==0,:3]=[54,60,78]
                lens.append(img[:,:,2::-1])
        sheet=np.vstack([np.hstack(lens[:3]),np.hstack(lens[3:])])
        cv2.imwrite(str(dest/'study.jpg'),sheet,[cv2.IMWRITE_JPEG_QUALITY,96])
    return meta

if __name__=='__main__':
    import faceview
    p=argparse.ArgumentParser()
    p.add_argument('keys',nargs='+')
    p.add_argument('--density',type=float,default=0.)
    p.add_argument('--study')
    p.add_argument('--list',action='store_true')
    p.add_argument('--bind',action='store_true')
    args=p.parse_args()
    for k in args.keys:
        a=pose.Actor(k) if args.bind else faceview.actor(k)
        if args.list:
            for item in groups(a):print(k,item[1],flush=True)
        else:apply(a,(Path('Expressions')/k/args.study) if args.study else a.folder,args.density,bool(args.study))
