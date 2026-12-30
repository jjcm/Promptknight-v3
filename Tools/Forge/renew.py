"""Recover closed facial contours from the exact TRELLIS.2 master on Sabin.

An open metallic emblem or a missing eyeball can be a whole component on a
multi-million triangle model. Rebuild from the signed surface *before*
simplification. Transfer color, relief and bind weights in the original frame.
"""
from pathlib import Path
import argparse,hashlib,json,shutil
import numpy as np
from scipy.spatial import cKDTree
import studio,pose,finish,pack,fitcheck,plush

def digest(file):
    with file.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()

def contour(file,faces=88000,resolution=1536):
    import torch,cumesh
    # Follow the local sculptor's contouring settings. It already archived
    # the dense reconstruction. No second prompt or diffusion run is needed.
    import sculpt_geometry
    xyz,tri=sculpt_geometry.load(file,cuda=True)
    mesh=cumesh.CuMesh()
    mesh.init(xyz.float().contiguous().cuda(),tri.int().contiguous().cuda())
    mesh.fill_holes(max_hole_perimeter=.03)
    xyz,tri=mesh.read()
    # Keep roughly 3 mm between the front and back sheets on a near
    # life-size model. Strong projection to the source collapses both
    # onto one side and lets the inner shell show through a cheek.
    band=1.43
    mesh.init(*cumesh.remeshing.remesh_narrow_band_dc(
        xyz,tri,center=torch.zeros(3,device='cuda'),scale=(resolution+3.*band)/resolution,
        resolution=resolution,band=band,project_back=.119,bvh=cumesh.cuBVH(xyz,tri),verbose=False))
    mesh.simplify(faces,verbose=False)
    v,f,uv,links=mesh.uv_unwrap(compute_charts_kwargs=dict(
        threshold_cone_half_angle_rad=np.pi/2,refine_iterations=0,global_iterations=1,smooth_strength=1),
        return_vmaps=True,verbose=False)
    mesh.compute_vertex_normals()
    n=mesh.read_vertex_normals()[links.cuda()]
    obj=lambda d:d.cpu().numpy().astype('d')[:,[1,0,2]]*[-1.,-1.,1.]
    return dict(v=obj(v),f=f.cpu().numpy().astype('i4'),uv=uv.cpu().numpy().astype('d'),n=obj(n))

def register(actor,src,t):
    cfg=actor.meta['conversion']
    original=studio.load(str(src))
    lo,hi=original['v'].min(0),original['v'].max(0)
    rot=np.array(cfg['rotation'])
    t['n']=t['n']@rot.T
    v=(t['v']-(hi+lo)*.5)@rot.T*cfg['scale']
    v[:,2]+=cfg.get('lift_cm',(hi[2]-lo[2])*.5*cfg['scale'])
    v[:,:2]-=np.array(cfg['offset_xy'])
    t['v']=v
    # Narrow duplicate charts on a collapsed edge can lose their normal.
    good=np.linalg.norm(t['n'],axis=1)>.9
    original=np.flatnonzero(good)
    if good.mean()<.98:raise ValueError('Damaged contour normals')
    t['n'][~good]=t['n'][original[cKDTree(v[good]).query(v[~good])[1]]]
    x,y,z=v[t['f']].transpose(1,0,2)
    valid=np.linalg.norm(np.cross(z-x,y-x),axis=1)>1.e-9
    t['f']=t['f'][valid]
    if not (0.<np.ptp(v,axis=0).min() and len(v)<156000 and t['f'].max()<len(v)):
        raise ValueError('Reconstructed surface exceeds the rig budget')

def settle(actor,t):
    """Remove a small part of the lining thickness on intact body panels.

    Remeshing inflates both sides of cloth. Slide the welded shell a fraction
    of a millimetre toward nearby intact triangles. Leave the new head, any
    openings and large depth discontinuities at their full thickness.
    """
    m=actor.surface()
    samples,back=np.unique(t['v'].round(4),axis=0,return_inverse=True)
    back=back.ravel()
    distance,ids,weights=plush.closest_surface(m,samples)
    target=np.sum(m['v'][ids]*weights[:,:,None],axis=1)
    head=actor.at('head')
    high=head[2]-.019*actor.h
    u=np.clip((high-samples[:,2])/(.075*actor.h),0.,1.)
    easy=(u*u*(3.-2.*u))*np.clip((.65-distance)/.38,0.,1.)
    span=np.minimum(.32,.058/np.maximum(.001,distance))
    offset=(target-samples)*(span*easy)[:,None]
    # Control displacement across shared edges, including tiny slivers.
    i=back[t['f']].ravel()
    j=np.roll(i.reshape(-1,3),-1,axis=1).ravel()
    for _ in range(2):
        norm=np.maximum(.00001,np.linalg.norm(offset[j]-offset[i],axis=1))
        step=np.linalg.norm(samples[j]-samples[i],axis=1)
        weight=np.maximum(0.,1.-.19*step/norm)
        value=(offset[j]-offset[i])*(weight*.48)[:,None]
        total=np.zeros_like(offset)
        np.add.at(total,i,value)
        np.add.at(total,j,-value)
        n=np.bincount(np.r_[i,j],weights=np.r_[weight,weight],minlength=len(offset))
        offset+=total/np.maximum(1.,n[:,None])
        offset[easy==0]=0.
    # A near-collapsed source triangle can still change winding. Pin all
    # three corners and recheck the adjoining triangles before committing.
    tri=t['f']
    orig=t['v'][tri]
    area=lambda x:np.cross(x[:,1]-x[:,0],x[:,2]-x[:,0])
    ref=area(orig)
    mag=np.sum(ref*ref,axis=1)
    for _ in range(18):
        new=area(orig+offset[back[tri]])
        ratio=np.sum(ref*new,axis=1)/np.maximum(mag,1.e-30)
        reject=(ratio<.48)|(np.sum(new*new,axis=1)>mag*3.5)
        if not reject.any():break
        offset[back[tri[reject]]]=0.
    else:raise ValueError('Unstable garment contour')
    t['v']+=offset[back]
    return round(float(np.linalg.norm(offset,axis=1).max()),5)

def inherit(actor,t):
    # Project onto the measured bind using a local basis. Welded points
    # must have identical influences even on different texture islands.
    m=actor.surface()
    ref,idx=np.unique(m['v'].round(4),axis=0,return_index=True)
    pts,back=np.unique(t['v'].round(4),axis=0,return_inverse=True)
    if len(ref)<3 or len(pts)==0:raise ValueError('Empty bind surface')
    d,nb=cKDTree(ref).query(pts,min(len(ref),12),workers=3)
    nearest=idx[nb]
    # Preserve sharp weight gradients, particularly the thin fingers.
    a=1./(d+.044)**2.34
    a/=a.sum(axis=1,keepdims=True)
    w=np.zeros((len(pts),len(actor.names)))
    np.add.at(w,(np.arange(len(pts))[:,None,None],m['joints'][nearest]),a[:,:,None]*m['weights'][nearest])
    # A point at the centre of a broad, sparse coat panel may be 4 cm
    # away from its nearest vertex while sitting right on the cloth.
    # Measure the surface itself, including on a finger or a narrow hem.
    distance,tri,bary=plush.closest_surface(m,pts)
    direct=np.zeros_like(w)
    np.add.at(direct,(np.arange(len(pts))[:,None,None],m['joints'][tri]),bary[:,:,None]*m['weights'][tri])
    # Where the nearest vertex is a poor proxy use the measured triangle.
    mix=np.clip((d[:,0]-distance-.08)/.82,0.,1.)
    w+=(direct-w)*(.92*mix[:,None])
    first=np.argsort(-w,axis=1)[:,:4]
    mass=np.take_along_axis(w,first,axis=1)
    mass[mass<.003]=0.
    t.update(joints=first[back.ravel()].astype('u1'),
             weights=(mass/mass.sum(1,keepdims=True))[back.ravel()].astype('f'))
    return np.quantile(distance,[.5,.95,.99,1.]).round(4).tolist()

def rebuild(actor,source,master,out,cache=None):
    if actor.kind not in ('biped','quadruped') or source.stem!=actor.key or master.stem!=actor.key:
        raise ValueError('Different asset or untested skeleton')
    if out.resolve()==actor.folder.resolve():raise ValueError('Use a private output')
    out.mkdir(exist_ok=True,parents=True)
    m=actor.surface()
    if cache and cache.is_file():
        t=dict(np.load(cache,allow_pickle=False))
    else:
        t=contour(master,faces=106000 if actor.kind=='quadruped' else 88000)
        if cache:np.savez(cache,**t)
    register(actor,source,t)
    stance=actor.meta['conversion'].get('stance',{})
    material=None
    if actor.kind=='quadruped' and stance.get('shift',0):
        import standing
        # The material volume still lives in the sculptor's initial pose.
        # Keep a matching pre-stance location for each recovered UV corner.
        material=t['v'].copy()
        standing.replay(t,actor.h,stance)
    raw=plush.silhouette(m,dict(t,tex=np.zeros((8,8,3),'u1')))
    lining=0.
    if actor.kind=='biped' and min(raw)>.95 and .966<np.mean(raw)<.978:
        lining=settle(actor,t)
    distance=inherit(actor,t)
    if distance[2]>.011*actor.h or distance[3]>.037*actor.h:
        raise ValueError(f'Unexpected distance to the original bind {distance} at height {actor.h}')
    t=finish.shading(t)
    # Use the existing maps in their current atlas. Derive normals relative
    # to the new chart tangents. Never sample an unrelated material.
    rgb,surface=pack.textures(actor,source)
    uv=np.floor(m['uv']*len(rgb)).astype('i4').clip(0,len(rgb)-1)
    nearest=cKDTree(m['v']).query(t['v'],7,workers=3)[1]
    color=np.median(rgb[uv[:,1],uv[:,0]][nearest],axis=1)
    tone=np.column_stack((color,np.full(len(color),.94)))
    ink,report=plush.finish_ink(finish.shading(m),t,np.dstack((rgb,surface)),tone,len(rgb))
    t['tex']=np.ascontiguousarray(ink[:,:,:3])
    iou=plush.silhouette(m,t)
    if min(iou)<.94 or np.mean(iou)<.978:
        raise ValueError('Pose outline changed, mean %.4f minimum %.4f'%(np.mean(iou),min(iou)))
    report.update(initial_overlap=raw,max_inset_cm=lining)
    if material is not None:
        np.save(out/'material_pose.npy',material)
        report['material_pose_sha256']=digest(out/'material_pose.npy')
    np.save(out/'felt.npy',ink[:,:,3:])
    np.savez(out/'surface.npz',**t)
    shutil.copyfile(actor.folder/'rig.json',out/'rig.json')
    # This is a fresh topology with transferred weights, not the already
    # approved input bind. Repair only this candidate and require the full
    # probe plus off-phase poses before it can replace a single vertex.
    if not fitcheck.initial(actor.key,out,transfer=True):raise ValueError('Failed deformation check')
    report.update(points=len(t['v']),faces=len(t['f']),iou=iou,master_sha256=digest(master),
                  skin_distance_cm=distance,method='trellis2_dense_contour')
    (out/'felt.json').write_text(json.dumps(report,indent=2)+'\n')
    print('Resurfaced',report,flush=True)
    return pose.Actor(out)

if __name__=='__main__':
    p=argparse.ArgumentParser()
    for k in ('bind','source','master','output'):p.add_argument(k,type=Path)
    p.add_argument('--cache',type=Path)
    args=p.parse_args()
    rebuild(pose.Actor(args.bind),args.source,args.master,args.output,args.cache)
