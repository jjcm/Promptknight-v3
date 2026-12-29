"""A watertight coat for severely fragmented TRELLIS.2 surfaces, on Sabin.

The photographic reference, original UV texture and rigid measurements stay
authoritative. Only run this pass after a topology audit. The output replaces
the damaged skin in isolation before binding any additional facial controls.
"""
from pathlib import Path
import argparse,os,sys,json,time
import numpy as np
import scipy.ndimage as ndi
from scipy.spatial import cKDTree
import cv2,trimesh
import studio,undercoat
from skinfield import survey

def samples(m,n):
    mesh=trimesh.Trimesh(m['v'],m['f'][:,::-1],process=False)
    points,i=trimesh.sample.sample_surface(mesh,n,seed=6312)
    t=mesh.faces[i]
    w=trimesh.triangles.points_to_barycentric(m['v'][t],points)
    normals=studio.normalize(np.einsum('ik,ikm->im',w,m['n'][t])+.3*mesh.face_normals[i])
    uv=np.einsum('ik,ikm->im',w,m['uv'][t])
    xy=np.floor(uv*m['tex'].shape[0]).astype('i4').clip(0,len(m['tex'])-1)
    return points,normals,m['tex'][xy[:,1],xy[:,0]]

def largest(S):
    mesh=trimesh.Trimesh(S.current_mesh().vertex_matrix(),S.current_mesh().face_matrix(),process=False)
    from scipy.sparse.csgraph import connected_components
    count,labels=connected_components(mesh.edges_sparse,directed=False)
    most=np.argmax(np.bincount(labels))
    mask=labels==most
    mesh.update_faces(mask[mesh.faces[:,0]])
    mesh.remove_unreferenced_vertices()
    if mesh.volume<0:mesh.invert()
    print('Filtered',count,'islands.',len(mesh.faces),'faces',round(mesh.volume),'cc',mesh.euler_number,mesh.is_watertight,flush=True)
    return mesh

def coat(m,args,rig):
    from skimage.measure import marching_cubes
    lo,d,scan=survey(m,args.grid)
    h=np.ptp(m['v'][:,2])
    head=np.array(rig['rest'][rig['names'].index('head')])
    views=scan[:,:,:,0]
    score=scan[:,:,:,1]
    filled=(score>=4)|((score>=3)&(views==6))
    parity=scan[:,:,:,2]
    # TRELLIS can invert small, isolated components such as paws.
    # Also vote by crossing parity, which does not depend on winding.
    filled|=(parity>=4)|(parity>=3)&(views==6)&(score>0)
    inside=(views==6)&(score>=2)
    p=ndi.binary_fill_holes(filled|inside)
    # The raw ranges also enclose surfaces inside the animal. Reject
    # isolated votes from long rays on a fragment of an ear or a whisker.
    p=ndi.gaussian_filter(p.astype('f'),.82)>.49
    print('Scan',p.shape,round(d,3),'cm',int(p.sum()*d**3),'cc',flush=True)
    # A broad close fills the irregular hollow between a ruff and the head.
    # Blend to a much finer detail scale over the face and paws.
    padded=ndi.binary_closing(p,iterations=2)
    tight=ndi.gaussian_filter(ndi.binary_fill_holes(padded).astype('f'),.91)
    wide=ndi.binary_closing(p,iterations=args.radius)
    wide=ndi.binary_fill_holes(wide|ndi.binary_opening(views==6,iterations=2))
    wide=ndi.gaussian_filter(wide.astype('f'),1.82)
    xyz=[lo[j]+d*np.arange(size,dtype='f') for j,size in enumerate(p.shape)]
    x,y,z=xyz[0][:,None,None],xyz[1][None,:,None],xyz[2][None,None,:]
    ramp=lambda v:np.clip(v,0.,1.)**2*(3.-2.*np.clip(v,0.,1.))
    toes=ramp((.41*h-z)/(.16*h))
    face=ramp((x-head[0]-.023*h)/(.086*h))*ramp((z-head[2]+.028*h)/(.091*h))*ramp((head[2]+.18*h-z)/(.065*h))
    reserve=np.maximum(toes,face)
    q=wide*(1.-reserve)+reserve*tight
    labels,n=ndi.label(q>.5)
    main=np.argmax(np.bincount(labels.ravel())[1:])+1
    q[(labels>0)&(labels!=main)]=0.
    v,f,*_=marching_cubes(q,.5,allow_degenerate=False)
    shape=trimesh.Trimesh(v*d+lo,f[:,::-1],process=False)
    if shape.volume<0:shape.invert()
    return shape

def poisson(m,p,n,density,detail):
    import pymeshlab as ml
    s=ml.MeshSet()
    s.add_mesh(ml.Mesh(vertex_matrix=p,v_normals_matrix=n))
    s.generate_surface_reconstruction_screened_poisson(depth=detail,fulldepth=5,
        pointweight=density,threads=4,scale=1.087,iters=7,samplespernode=1.67)
    return largest(s)

def simplify(mesh,count):
    import pymeshlab as ml
    s=ml.MeshSet()
    s.add_mesh(ml.Mesh(vertex_matrix=mesh.vertices,face_matrix=mesh.faces))
    if not mesh.is_watertight:
        s.meshing_repair_non_manifold_edges()
        s.meshing_repair_non_manifold_vertices()
        s.meshing_close_holes(maxholesize=158)
    s.meshing_decimation_quadric_edge_collapse(targetfacenum=count,qualitythr=.505,preservenormal=True,
        preservetopology=True,optimalplacement=True,planarquadric=True,autoclean=True)
    return largest(s)

def preview(mesh,cloud,colors,name):
    pts=mesh.vertices
    f=np.ascontiguousarray(mesh.faces[:,::-1],'i4')
    m=dict(v=pts,f=f,n=mesh.vertex_normals,uv=np.zeros((len(pts),2)),tex=np.full((1,1,3),178,'u1'))
    d,j=cKDTree(cloud).query(pts,6,workers=3)
    w=1./(d+.055)**2
    rgb=np.einsum('ij,ijk->ik',w/w.sum(1,keepdims=True),colors[j])
    w=588
    out=[]
    for painted in [True,False]:
        tint=np.column_stack([rgb,np.ones(len(pts))]) if painted else None
        views=[]
        for yaw,pitch,Z in [(0,4,0),(41,-8,0),(94,3,0),(179,6,0),(-66,-3,1)]:
            cam=studio.camera(yaw,pitch)
            img,_=studio.project(m,w,w,cam,(65. if not Z else 170.)/w,.5*w,center=np.array([36,0,66] if not Z else [-5,0,49]),paint=tint)
            img[img[:,:,3]==0,:3]=[39,46,76]
            views.append(img[:,:,:3])
        out.append(np.hstack(views))
    cv2.imwrite(str(name/'cast.jpg'),np.vstack(out)[:,:,::-1],[cv2.IMWRITE_JPEG_QUALITY,95])
    return undercoat.audit(m)

def comb(mesh,m):
    """Keep the four available plantar support planes. No post-fit scaling."""
    v=mesh.vertices.copy()
    h=np.ptp(m['v'][:,2])
    for sx in (1,-1):
        for sy in (1,-1):
            where=lambda u:(u[:,0]*sx>.058*h)&(u[:,1]*sy>.025*h)&(u[:,2]<.101*h)
            src=m['v'][where(m['v'])]
            mask=where(v)
            if not len(src) or not mask.any():continue
            a=src[:,2].min()
            b=v[mask,2].min()
            if abs(a-b)>.94:raise ValueError('Lost contact surface')
            t=np.clip((v[mask,2]-b)/(.065*h),0.,1.)
            v[mask,2]+=(a-b)*(1.-t*t*(3.-2.*t))
    mesh.vertices=v
    return mesh

def atlas(mesh,path,size):
    import xatlas
    if not path.exists():
        painter=xatlas.Atlas()
        painter.add_mesh(np.ascontiguousarray(mesh.vertices,'f'),np.ascontiguousarray(mesh.faces,'i4'))
        opt=xatlas.PackOptions()
        opt.resolution=size
        opt.padding=max(5,size//231)
        painter.generate(pack_options=opt)
        select,f,uv=painter[0]
        np.savez(path,select=select,f=f,uv=uv)
    data=np.load(path)
    ids=data['select']
    f=data['f'][:,::-1]
    assert len(f)==len(mesh.faces)
    uv=data['uv'].astype(float)
    return ids,np.ascontiguousarray(f,'i4'),uv

def weave():
    import ctypes as c,subprocess
    src=Path(__file__).with_name('weave.cpp')
    lib=src.with_suffix('.so')
    if not lib.exists() or src.stat().st_mtime>lib.stat().st_mtime:
        tmp=src.with_suffix('.'+str(os.getpid())+'.so')
        subprocess.run(['c++','-O3','-pthread','-fPIC','-shared','-std=c++17',str(src),'-o',str(tmp)],check=True)
        tmp.replace(lib)
    return c.CDLL(str(lib))

def closest_surface(mesh,samples):
    """Return physical distance, the supporting triangle and its weights."""
    import ctypes as c
    points=np.ascontiguousarray(samples,'f')
    v=np.zeros((len(mesh['v']),12),'f')
    v[:,:3]=mesh['v']
    f=np.ascontiguousarray(mesh['f'],'i4')
    if (points.ndim!=2 or points.shape[1]!=3 or not np.isfinite(points).all() or
        not np.isfinite(v).all() or f.ndim!=2 or f.shape[1]!=3 or
        not len(f) or f.min()<0 or f.max()>=len(v)):
        raise ValueError('Invalid bind coordinates')
    fn=weave().closest_surface
    P=c.c_void_p
    fn.argtypes=[P,P,c.c_int,P,c.c_int,P,P]
    fn.restype=None
    index=np.empty(len(points),'i4')
    bary=np.empty((len(points),3),'f')
    fn(v.ctypes.data,f.ctypes.data,len(f),points.ctypes.data,len(points),
       index.ctypes.data,bary.ctypes.data)
    if not ((index>=0).all() and (index<len(f)).all() and np.isfinite(bary).all() and
            (bary>=-1.e-5).all() and (np.abs(bary.sum(1)-1.)<1.e-4).all()):
        raise ValueError('Invalid nearest surface')
    tri=f[index]
    closest=(v[tri,:3]*bary[:,:,None]).sum(1)
    return np.linalg.norm(points-closest,axis=1),tri,bary

def finish_ink(m,target,weights,color,size):
    import ctypes as c
    fn=weave().reproject
    P=c.c_void_p;I=c.c_int
    fn.argtypes=[P,P,I,P,I,P,P,I,I,P,P]
    fn.restype=None
    orig=np.ascontiguousarray(np.column_stack([m[k] for k in ('v','n','tan','uv')]),'f')
    tar=np.ascontiguousarray(np.column_stack([*(target[k] for k in ('v','n','tan','uv')),color]),'f')
    a=np.ascontiguousarray(m['f'],'i4')
    b=np.ascontiguousarray(target['f'],'i4')
    tex=np.ascontiguousarray(weights,'u1')
    assert tex.shape==(len(tex),len(tex),7) and tar.shape[1]==16 and orig.shape[1]==12
    assert a.max()<len(orig) and a.min()>=0 and b.max()<len(tar) and b.min()>=0
    result=np.zeros((size,size,8),'u1')
    error=np.zeros((size,size),'f')
    ptr=lambda q:q.ctypes.data
    fn(ptr(orig),ptr(a),len(a),ptr(tex),len(tex),ptr(tar),ptr(b),len(b),size,ptr(result),ptr(error))
    inside=result[:,:,7]!=0
    assert np.mean(inside)>.315
    q=error[inside]
    report=dict(texture=size,coverage=round(float(np.mean(inside)),5),
        distance_cm=[round(float(r),5) for r in np.quantile(q,[.5,.95,.99,1.])])
    print(report,flush=True)
    yy,xx=ndi.distance_transform_edt(~inside,return_distances=False,return_indices=True)
    return result[yy,xx,:7],report

def drape(mesh,base,m,cloud,rgb,dest,size):
    import pack,finish,pose
    import shutil
    a=pose.Actor(base)
    src=base.parents[2]/'Art'/base.parent.name/(base.name+'.glb')
    if not src.exists():src=Path('Art')/base.parent.name/(a.key+'.glb')
    assert src.is_file(),src
    # A previous repair may have reserved rows at the bottom of the
    # atlas and shifted all UVs. Use those exact pixels when draping the
    # repaired surface. An archived outer surface still has its first UVs.
    patched=(base/'undercoat.json').exists() and not (base/'outer.npz').exists()
    original,maps=pack.textures(a,src) if patched else pack.source_maps(a,src)
    if patched:
        err=float(np.mean(np.abs(original.astype('f')-m['tex'].astype('f'))))
        if err>16.:raise ValueError(f'Material does not match its UV layout ({err:.2f})')
    mesh=comb(mesh,m)
    ids,f,uv=atlas(mesh,dest/('layout'+str(size)+'.npz'),size)
    # For sparse tips, use a diffuse estimate from nearby original samples.
    # Dense areas such as the nose and eye retain subpixel texture detail.
    d,nearest=cKDTree(cloud).query(mesh.vertices,32,workers=3)
    colour=np.quantile(rgb[nearest],.543,axis=1)
    prior=trimesh.smoothing.laplacian_calculation(mesh)
    colour=.64*colour+.36*(prior@colour)
    # Smooth away isolated outliers only. Eyes, noses, pupils, clasps and
    # other high-contrast local details have high neighbourhood deviation.
    diff=np.max(np.abs(rgb[nearest]-colour[:,None,:]),axis=-1)
    station=np.quantile(diff,.76,axis=1)
    level=np.clip((54.-station)/34.,0.,1.)
    trust=.64*level+.36*(prior@level)
    colour=np.column_stack([colour,trust])
    joints,weights=undercoat.scatter(m,mesh)
    target=dict(v=mesh.vertices[ids].copy(),n=mesh.vertex_normals[ids],f=f,uv=uv,
                joints=joints[ids],weights=weights[ids])
    target=finish.shading(target)
    m=finish.shading(m)
    ink,report=finish_ink(m,target,np.dstack((original,maps)),colour[ids],size)
    target['tex']=np.ascontiguousarray(ink[:,:,:3])
    np.save(dest/'felt.npy',ink[:,:,3:])
    np.savez(dest/'surface.npz',**target)
    shutil.copyfile(base/'rig.json',dest/'rig.json')
    report.update(watertight=bool(mesh.is_watertight),points=len(ids),faces=len(f),
                  before=undercoat.audit(m),after=undercoat.audit(target))
    (dest/'felt.json').write_text(json.dumps(report,indent=2))
    im=studio.sheet(target,[(0,2),(52,-4),(178,1),(99,5)],621,43)
    cv2.imwrite(str(dest/'full.jpg'),im[:,:,::-1],[cv2.IMWRITE_JPEG_QUALITY,96])
    views=[]
    for yaw,el in [(0,2),(31,4),(77,8),(-12,-17),(173,11)]:
        head=a.at('head')+[0.,0.,2.]
        img,_=studio.project(target,684,684,studio.camera(yaw,el),a.h*.69/684,342.,center=head)
        img[img[:,:,3]==0,:3]=[39,46,76]
        views.append(img[:,:,:3])
    cv2.imwrite(str(dest/'close.jpg'),np.hstack(views)[:,:,::-1],[cv2.IMWRITE_JPEG_QUALITY,96])

def prepare(base,dest,args):
    tick=time.time()
    origin=base/'outer.npz'
    if not origin.exists():origin=base/'surface.npz'
    m=dict(np.load(origin))
    dest.mkdir(parents=True,exist_ok=True)
    points,normals,colors=samples(m,args.samples)
    file=dest/'shell.npz'
    if file.exists():
        shell=np.load(file)
        mesh=trimesh.Trimesh(shell['v'],shell['f'],process=False)
    else:
        mesh=coat(m,args,json.loads((base/'rig.json').read_text())) if args.grid else poisson(m,points,normals,args.weight,args.depth)
        mesh=simplify(mesh,args.target)
        np.savez(file,v=mesh.vertices,f=mesh.faces)
    print('Geometry',round(time.time()-tick,1),'s',flush=True)
    print('Pinholes',preview(mesh,points,colors,dest),flush=True)
    if args.bake:drape(mesh,base,m,points,colors,dest,args.bake)
    print('Done',round(time.time()-tick,1),'s',flush=True)

def silhouette(a,b):
    """Intersection over union from low, high and opposite directions.
    A missing paw or a tail bonded to the body can be watertight too.
    """
    size=469
    center=(a['v'].max(0)+a['v'].min(0))*.5
    step=np.ptp(a['v'],axis=0).max()*1.21/size
    scores=[]
    for angle in range(0,360,45):
        view=studio.camera(angle,24. if angle%90 else -7.)
        mask=lambda m:studio.project(m,size,size,view,step,size*.5,center,flat=True)[0][:,:,3]>0
        ref,new=mask(a),mask(b)
        scores.append(round(float(np.sum(ref&new)/max(1,np.sum(ref|new))),6))
    return scores

def automatic(folder,m,*,grid=418,radius=10,crawler=False,require_closed=False):
    """Run only on a failed coverage check. Originals remain available for
    comparing another reconstruction or reverting to the thinner lining."""
    import tempfile,fitcheck
    settings=argparse.Namespace(grid=grid,radius=radius,target=79500,samples=322000,bake=2048)
    with tempfile.TemporaryDirectory(dir=folder,prefix='wrap-') as temp:
        target=Path(temp)
        try:
            prepare(folder,target,settings)
            report=json.loads((target/'felt.json').read_text())
            dressed=dict(np.load(target/'surface.npz'))
            score=silhouette(m,dressed)
            report.update(iou=score,grid=settings.grid,radius=settings.radius)
            trial=json.loads((target/'rig.json').read_text())['spec']['id']
            if not report['watertight'] or report['points']>=158000:
                raise ValueError('Incomplete closed surface')
            # Some broken shells still have full projected coverage. Test
            # actual joint support as well as new silhouette and pinholes.
            tolerance=.00025 if crawler or require_closed else 0.
            if np.mean(report['after'])>=np.mean(report['before'])+tolerance:
                raise ValueError('Coverage got worse')
            if require_closed:
                # Check the final UV-split and decimated mesh, not just
                # the volume used by the contouring pass.
                from topology_report import stats
                report['topology']=top=stats(dressed)
                if (top['boundary_edges'] or top['nonmanifold'] or top['components']!=1
                        or min(score)<.945 or np.mean(report['after'])>.002):
                    raise ValueError('Incomplete reconstruction of torn surface')
            if crawler:
                if min(score)<.961 or report['distance_cm'][1]>.012*np.ptp(m['v'],axis=0).max():
                    raise ValueError('Leg outline changed during repair')
                rig=json.loads((target/'rig.json').read_text())
                pads=[i for i,k in enumerate(rig['names']) if k.startswith('pad')]
                if len(pads) not in (6,8):raise ValueError('Missing support chain')
                for joint in pads:
                    def extent(q):
                        w=np.sum(q['weights']*(q['joints']==joint),axis=1)
                        v=q['v'][w>.59]
                        if len(v)<8:raise ValueError('Pad lost surface')
                        return np.min(v[:,2]),np.median(v[:,:2],axis=0)
                    z0,xy0=extent(m)
                    z1,xy1=extent(dressed)
                    if abs(z1-z0)>1.32 or np.linalg.norm(xy1-xy0)>.099*max(rig['size']):
                        raise ValueError('Pad placement changed')
            if np.min(score)<.879 or np.mean(score)<.927 or report['distance_cm'][1]>.019*np.ptp(m['v'],axis=0).max():
                raise ValueError('Contour changed while closing fur')
            if not fitcheck.probe(trial,target):raise ValueError('Pose check failed after closing fur')
            (target/'felt.json').write_text(json.dumps(report,indent=2))
        except (ValueError,RuntimeError,AssertionError) as error:
            print('Keeping previous surface',str(error),flush=True)
            return False
        for name in ('felt.npy','close.jpg','full.jpg','felt.json','surface.npz'):
            (target/name).replace(folder/name)
    print('Accepted continuous coat',score,flush=True)
    return True

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('folder',type=Path)
    p.add_argument('target_folder',type=Path)
    p.add_argument('--bake',type=int,choices=[1024,2048,4096])
    p.add_argument('--grid',type=int,default=0)
    p.add_argument('--radius',type=int,default=9)
    p.add_argument('--weight',default=1.8,type=float)
    p.add_argument('--depth',default=9,type=int)
    p.add_argument('--target',default=79500,type=int)
    p.add_argument('--samples',default=322000,type=int)
    args=p.parse_args()
    prepare(args.folder,args.target_folder,args)
