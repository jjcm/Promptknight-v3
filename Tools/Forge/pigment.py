"""Recover the original sparse material field of a verified local sculpt.

Use the sculpt's own field when captured. Older sculpts can be recovered by
replaying their local seed and checking both dense meshes before using any
color. Keep worker input, script and receipt immutable.
"""
import os,hashlib,json
from pathlib import Path
import numpy as np

def sha(p):
    with p.open('rb') as stream:return hashlib.file_digest(stream,'sha256').hexdigest()

def extract(work,photo,key,output):
    from PIL import Image
    os.environ['ATTN_BACKEND']='xformers'
    os.environ['PYTORCH_CUDA_ALLOC_CONF']='expandable_segments:True'
    import torch
    from trellis2.pipelines import Trellis2ImageTo3DPipeline,rembg
    ticket=json.loads((work/'job.json').read_text())
    data=json.loads((work/'result/Bake'/(key+'.json')).read_text())
    master=work/'Master'/(key+'.pt')
    if (ticket['action']!='prop' or ticket['name']!=key or ticket['id']!=work.name or
        ticket['inputs']['source.png']!=sha(photo) or data['seed']!=ticket['seed'] or
        data['options']['tokens']!=ticket['tokens'] or data['options']['mode']!='1536_cascade' or
        ticket['facade']!=0 or output.exists()):
        raise ValueError('No independent replay available')
    src=Image.open(photo)
    assert src.mode=='RGBA' and src.getextrema()[3]==(0,255)
    rembg.BiRefNet=lambda **kwargs: None
    with torch.no_grad():
        pipe=Trellis2ImageTo3DPipeline.from_pretrained('microsoft/TRELLIS.2-4B')
        pipe.cuda()
        mesh=pipe.run(src,seed=ticket['seed'],pipeline_type='1536_cascade',max_num_tokens=ticket['tokens'],
            sparse_structure_sampler_params={'steps':16},shape_slat_sampler_params={'steps':17},
            tex_slat_sampler_params={'steps':18})[0]
        raw=torch.load(master,map_location='cpu',weights_only=True)
        points,faces=mesh.vertices.cpu(),mesh.faces.cpu()
        old=raw['vertices']
        same_points=torch.equal(old,points)
        same_faces=torch.equal(raw['faces'],faces)
        print('Dense',len(old),len(points),'ordered',same_points,'faces',same_faces,flush=True)
        if abs(float(mesh.voxel_size)-data['voxel'])>1.e-8 or not (.93<len(points)/len(old)<1.07):
            raise ValueError('Replay reconstruction diverged')
        # Order can vary when a CUDA thread claims a cell first. Verify the
        # surfaces themselves in both directions before adopting a field.
        import cumesh
        def gaps(v,f,x):
            bvh=cumesh.cuBVH(v.cuda().float().contiguous(),f.cuda().int().contiguous())
            d=bvh.unsigned_distance(x[::31].cuda().float().contiguous())[0]
            gap=np.quantile(d.cpu().numpy()/float(mesh.voxel_size),[.5,.95,.99,.999,1.])
            print('Voxel residual',gap,flush=True)
            return gap
        # A direct comparison of every vertex and triangle is exact. A
        # closest-triangle query can miss a degenerate face or a loose
        # vertex even when run against the same geometry on both sides.
        if same_points and same_faces and torch.isfinite(points).all():
            dev=np.zeros(5)
            print('Exact sculpt replay, all vertices and faces verified',flush=True)
        else:
            dev=np.maximum(gaps(old,raw['faces'],points),gaps(points,faces,old))
        if not np.isfinite(dev).all() or dev[2]>.6 or dev[3]>1.25 or dev[-1]>6.:
            raise ValueError('Material field does not register with source')
        import material_plate
        output.with_suffix('.partial').unlink(missing_ok=True)
        material_plate.store(mesh,master,photo,output,dev)

def inverse(vertices,cfg,bounds):
    lo,hi=bounds
    scale=cfg['scale']
    v=vertices.astype('d').copy()
    v[:,:2]+=np.asarray(cfg['offset_xy'])
    v[:,2]-=(hi[2]-lo[2])*.5*scale
    # Undo both the actor registration and the importer's axis convention.
    v=v@np.asarray(cfg['rotation'])/scale+(lo+hi)*.5
    xyz=v[:,[1,0,2]]*[-1.,-1.,1.]
    if not np.isfinite(xyz).all() or np.abs(xyz).max()>.521:
        raise ValueError('Contour outside dense bounds')
    return xyz

def atlas(m,xyz):
    import studio
    s=len(m['tex'])
    vert=np.ascontiguousarray(np.column_stack([m['uv']*s-.5,xyz]),'f')
    faces=np.ascontiguousarray(m['f'],'i4')
    if (s!=2048 or vert.shape!=(len(xyz),5) or not np.isfinite(vert).all()
            or faces.min()<0 or faces.max()>=len(vert)):
        raise ValueError('Unrecognized chart')
    used=np.zeros((s,s),'u1')
    out=np.empty((s,s,3),'f')
    run=studio.raster('attributes')
    run(used.ctypes.data,out.ctypes.data,s,s,vert.ctypes.data,faces.ctypes.data,
        len(faces),None,5,3)
    inside=used!=0
    if inside.mean()<.31:raise ValueError('Empty contour')
    return inside,out[inside]

def sample(master,file,photo,points):
    import torch,cumesh
    from flex_gemm.ops.grid_sample import grid_sample_3d
    with np.load(file,allow_pickle=False) as db:
        if str(db['master'])!=sha(master) or str(db['concept'])!=sha(photo):
            raise ValueError('Mismatched material')
        cu=lambda a:torch.from_numpy(a).contiguous().to('cuda')
        offset=cu(db['origin'].astype('f'))
        step=float(db['voxel'])
        side=round(1./step)
        x=cu(db['coords'].astype('i4'))
        values=cu(db['values']).float()
    if abs(side*step-1.)>1.e-5 or side!=1536 or x.max()>=side or values.shape!=(len(x),6):
        raise ValueError('Unexpected material channels')
    raw=torch.load(master,weights_only=True,map_location='cpu')
    v=raw['vertices'].float().contiguous().cuda()
    t=raw['faces'].int().contiguous().cuda()
    bvh=cumesh.cuBVH(v,t)
    xyz=cu(points)
    d,f,weights=bvh.unsigned_distance(xyz,return_uvw=True)
    gap=np.quantile(d.cpu().numpy()/step,[.5,.95,.99,1.])
    print('Atlas gap in voxels',gap,flush=True)
    if (not np.isfinite(gap).all() or gap[2]>7. or gap[3]>28. or f.min()<0 or f.max()>=len(t)):
        raise ValueError('Surface disjoint from sculpt')
    projection=(v[t[f.long()]]*weights.unsqueeze(-1)).sum(1)
    material=torch.cat((values,torch.ones_like(values[:,:1])),dim=1)
    samples=grid_sample_3d(material,torch.cat([torch.zeros_like(x[:,:1]),x],dim=1),
        shape=torch.Size([1,material.shape[1],side,side,side]),
        grid=((projection-offset)/step).reshape(1,-1,3),mode='trilinear')
    return samples.reshape(-1,7).cpu().numpy(),gap

def material_pose(actor,vertices):
    if actor.kind!='quadruped' or not actor.meta['conversion'].get('stance',{}).get('shift',0):
        return vertices
    receipt=json.loads((actor.folder/'felt.json').read_text())
    path=actor.folder/'material_pose.npy'
    if not path.is_file() or receipt.get('material_pose_sha256')!=sha(path):
        raise ValueError('Missing pre-stance sampling coordinates')
    pose=np.load(path,allow_pickle=False)
    if (pose.shape!=vertices.shape or not np.isfinite(pose).all() or
            np.abs(pose-vertices).max()>.32*actor.h):
        raise ValueError('Unexpected pre-stance sampling coordinates')
    return pose

def bake(actor,master,source,photo,field,dest):
    import shutil,studio
    from scipy import ndimage
    cfg=actor.meta['conversion']
    base=studio.load(str(source))['v']
    m=actor.surface()
    xyz=inverse(material_pose(actor,m['v']),cfg,(base.min(0),base.max(0)))
    used,p=atlas(m,xyz)
    ink,gap=sample(master,field,photo,p)
    support=ink[:,6]
    print('PBR',np.quantile(ink,[0.,.01,.1,.5,.9,.99,1.],axis=0).round(2),flush=True)
    if not np.isfinite(ink).all() or np.mean(support>.12)<.92:
        raise ValueError('Sparse color field')
    # The multiresolution field is zero-padded in empty cells. Normalize by
    # the trilinear support, falling back to the projected GLB at holes.
    paint=np.clip(ink[:,:6]/np.maximum(.01,support[:,None]),0.,255.)
    y,x=np.nonzero(used)
    rgb=m['tex'].copy()
    original=rgb[y,x].astype('f')
    delta=paint[:,:3]-original
    power=np.clip((support-.09)/.28,0.,1.)[:,None]
    fit=np.percentile(np.abs(delta),[50,75,90,95,99])
    if fit[0]>16. or fit[1]>32.:raise ValueError('Sculpt colors do not register')
    rgb[y,x]=np.clip(np.rint(original+power*delta),0,255).astype('u1')
    print('Difference',fit,flush=True)
    maps=np.load(actor.folder/'felt.npy',allow_pickle=False)
    spec=.69 if actor.spec.get('metal') or any(k in actor.spec['prompt'].lower() for k in
         ('armor','metal','robot','steel','chrome','mech')) else .22
    channels=np.column_stack([np.clip(.76*paint[:,3]+42.,53.,240.),spec*paint[:,4]])
    other=maps[y,x,2:].astype('f')
    maps[y,x,2:]=np.clip(np.rint(other+power*(channels-other)),0,255).astype('u1')
    row,col=ndimage.distance_transform_edt(~used,return_distances=False,return_indices=True)
    report=json.loads((actor.folder/'felt.json').read_text())
    report['field']=dict(supported=round(float(np.mean(support>.12)),6),
        gap_voxels=gap.round(5).tolist(),difference=fit.round(3).tolist(),
        sha256=sha(field),texels=len(y))
    if dest.resolve()==actor.folder.resolve():raise ValueError('Use a separate atlas')
    dest.mkdir(exist_ok=True,parents=True)
    for name in ('rig.json','fitcheck.json'):shutil.copyfile(actor.folder/name,dest/name)
    np.save(dest/'felt.npy',maps[row,col])
    np.savez(dest/'surface.npz',**dict(m,tex=rgb[row,col]))
    (dest/'felt.json').write_text(json.dumps(report,indent=2)+'\n')
    return report['field']

if __name__=='__main__':
    import argparse
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('action',choices=('extract','bake'))
    p.add_argument('master',type=Path)
    p.add_argument('photo',type=Path)
    p.add_argument('field',type=Path)
    p.add_argument('--actor',type=Path)
    p.add_argument('--source',type=Path)
    p.add_argument('--dest',type=Path)
    args=p.parse_args()
    if args.action=='extract':
        if args.master.parent.name!='Master':raise ValueError('Unexpected field source')
        extract(args.master.parents[1],args.photo,args.master.stem,args.field)
    else:
        import pose
        a=pose.Actor(args.actor)
        if args.source.stem!=a.key or a.key!=args.master.stem:
            raise ValueError('Unrelated contour')
        print('Sampled',bake(a,args.master,args.source,args.photo,args.field,args.dest),flush=True)
