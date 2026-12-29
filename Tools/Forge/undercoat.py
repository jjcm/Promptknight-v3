"""Reconstruct a continuous underlayer beneath fragmented clumps of fur.

Run on Sabin before reader training. Keep the original visible details and UVs.
The shell is built in the same coordinate system and inherits the same bones.
"""
from pathlib import Path
import argparse,json,shutil
import numpy as np
import cv2
from scipy import ndimage as ndi
from scipy.spatial import cKDTree
import trimesh
import studio

def samples(src,m,count):
    pts,idx=trimesh.sample.sample_surface(src,count,seed=4418)
    faces=m['f'][idx]
    bc=trimesh.triangles.points_to_barycentric(m['v'][faces],pts)
    xy=np.einsum('vi,vij->vj',bc,m['uv'][faces])
    uv=np.floor(xy*m['tex'].shape[0]).astype(np.int32).clip(0,m['tex'].shape[0]-1)
    return pts,m['tex'][uv[:,1],uv[:,0]]

def cavities(mask):
    """Count background pinholes excluding the exterior of the silhouette."""
    smooth=ndi.binary_fill_holes(mask)
    return np.count_nonzero(smooth & ~mask)/max(1,np.count_nonzero(smooth))

def audit(m):
    views=[(0,6),(56,-6),(93,2),(135,16),(182,-3),(-92,4)]
    center=.5*(m['v'].max(0)+m['v'].min(0))
    width=640
    step=np.ptp(m['v'],0).max()*1.15/width
    result=[]
    for a,b in views:
        img,_=studio.project(m,width,width,studio.camera(a,b),step,width*.5,center,flat=True)
        result.append(round(cavities(img[:,:,3]>0),6))
    return result

def volume(src,points,div,depth,level,sigma,ears,head):
    from skimage.measure import marching_cubes
    import pymeshlab
    pitch=np.ptp(src.vertices,axis=0).max()/div
    low=src.vertices.min(0)-pitch*(depth+6)
    xyz=np.rint((np.vstack((points,src.vertices))-low)/pitch).astype(np.int32)
    occ=np.zeros(xyz.max(0)+depth+7,bool)
    occ[tuple(xyz.T)]=True
    closed=ndi.binary_closing(occ,iterations=depth)
    # Solid angle consensus blocks the empty space between the legs and tail.
    # Filling solely from one camera would bridge those gaps.
    interior=np.ones_like(occ)
    for axis in range(3):
        interior &= np.logical_or.accumulate(closed,axis=axis)
        interior &= np.flip(np.logical_or.accumulate(np.flip(closed,axis),axis=axis),axis)
    closed=ndi.binary_fill_holes(closed|interior)
    labels,count=ndi.label(closed)
    largest=np.argmax(np.bincount(labels.ravel())[1:])+1
    closed=labels==largest
    field=ndi.gaussian_filter(closed.astype('f'),sigma)
    if ears is not None:
        # Extra coverage for thin upright ears. Blend the dilation to zero
        # before reaching the eyes. A thick global shell would hide the lids.
        z=low[2]+pitch*np.arange(field.shape[2])
        sh=np.clip((z-ears+3.)/8.,0,1)
        sh=sh*sh*(3.-2.*sh)
        broad=ndi.gaussian_filter(ndi.binary_closing(occ,iterations=depth+5).astype('f'),1.03)
        ear=ndi.maximum_filter(np.maximum(broad,field),size=3)
        field+=(ear-field)*sh[None,None,:]*.65
        field+=sh[None,None,:]*.142
        # Edges of fur are most fragile on the back of the head, outside
        # the source camera's view. Use a broader mass there but preserve
        # the eyes, muzzle, and the original ears' pointed tips.
        x=low[0]+pitch*np.arange(field.shape[0])
        h=src.extents[2]
        rear=(np.clip((head[0]-x)/(.11*h),0,1)*np.clip((x-head[0]+.256*h)/(.096*h),0,1))[:,None,None]
        band=np.clip((z-head[2]+.044*h)/(.069*h),0,1)*np.clip((ears+7.-z)/(.08*h),0,1)
        t=rear*band[None,None,:]
        t=t*t*(3.-2.*t)
        broad=ndi.gaussian_filter((closed|ndi.binary_fill_holes(ear>.55)).astype('f'),2.85)
        field+=t*(broad-field+.229)
    verts,faces,*_=marching_cubes(field,level=level,allow_degenerate=False)
    verts=low+verts*pitch
    obj=pymeshlab.MeshSet()
    obj.add_mesh(pymeshlab.Mesh(vertex_matrix=verts,face_matrix=faces))
    obj.meshing_decimation_quadric_edge_collapse(targetfacenum=15500,qualitythr=.43,
        preservenormal=True,optimalplacement=True,planarquadric=True,autoclean=True)
    shape=trimesh.Trimesh(obj.current_mesh().vertex_matrix(),obj.current_mesh().face_matrix())
    shape.fix_normals(multibody=True)
    if shape.volume<0:shape.invert()
    print('Underlayer',len(shape.vertices),'points',len(shape.faces),'faces',round(shape.volume,1),'cc')
    return shape

def scatter(m,shape):
    """Transfer weights from nearby welded source points to the unsplit shell."""
    p,ind=np.unique(np.round(m['v'],3),axis=0,return_index=True)
    d,nearest=cKDTree(p).query(shape.vertices,16)
    mix=1./np.square(.42+d)
    mix/=mix.sum(1,keepdims=True)
    n=len(mix)
    original=ind[nearest]
    weights=np.zeros((n,int(m['joints'].max())+1))
    np.add.at(weights,(np.arange(n)[:,None,None],m['joints'][original]),m['weights'][original]*mix[:,:,None])
    adj=trimesh.smoothing.laplacian_calculation(shape)
    field=weights
    for i in range(3):field=.42*weights+.58*(adj@field)
    ids=np.argsort(-field,axis=1)[:,:4]
    w=np.take_along_axis(field,ids,axis=1)
    w[w<.003]=0
    return ids.astype('u1'),(w/w.sum(1,keepdims=True)).astype('f')

def atlas(shape,samples,rgb,width,rows):
    import xatlas
    x=xatlas.Atlas()
    x.add_mesh(np.ascontiguousarray(shape.vertices,'f'),np.ascontiguousarray(shape.faces,'i4'))
    opt=xatlas.PackOptions()
    opt.resolution=1800
    opt.padding=11
    x.generate(pack_options=opt)
    select,f,uv=x[0]
    f=np.ascontiguousarray(f,dtype='i4')
    # Filtering in object space avoids baking dark UV seams or fragments of sky.
    d,idx=cKDTree(samples).query(shape.vertices,49)
    surface=np.quantile(rgb[idx],.57,axis=1)
    adj=trimesh.smoothing.laplacian_calculation(shape)
    colors=(.62*surface+.38*(adj@surface))[select]
    tex=np.zeros((rows,width,4),'u1')
    z=np.full((rows,width),-np.inf,'f')
    xy=uv*[width-5,rows-5]+2.
    pts=np.ascontiguousarray(np.column_stack((xy,np.ones((len(xy),4)),colors,np.ones(len(xy)))),'f')
    dummy=np.zeros(3,'u1')
    studio.draw(tex.ctypes.data,z.ctypes.data,width,rows,pts.ctypes.data,f.ctypes.data,len(f),dummy.ctypes.data,1,1)
    coord=ndi.distance_transform_edt(tex[:,:,3]==0,return_distances=False,return_indices=True)
    color=tex[tuple(coord)][:,:,:3]
    st=(xy+[.5,width-rows+.5])/width
    return select,np.ascontiguousarray(f[:,::-1]),st,color

def build(m,div,depth,level,sigma,ears,head):
    src=trimesh.Trimesh(m['v'],m['f'],process=False)
    cloud,color=samples(src,m,1250000)
    shape=volume(src,cloud,div,depth,level,sigma,ears,head)
    j,w=scatter(m,shape)
    size=m['tex'].shape[0]
    rows=size//8
    select,f,t,rgb=atlas(shape,cloud,color,size,rows)
    n=shape.vertex_normals[select]
    # Shading on the wool layer is isotropic. It has a neutral tangent map.
    axis=np.eye(3)[np.argmin(abs(n),axis=1)]
    tan=np.column_stack((studio.normalize(np.cross(axis,n)),np.ones(len(n))))
    atlas0=cv2.resize(m['tex'],(size,size-rows),interpolation=cv2.INTER_AREA)
    result=dict(v=np.vstack((m['v'],shape.vertices[select])),
                n=np.vstack((m['n'],n)),f=np.vstack((m['f'],f+len(m['v']))),
                weights=np.vstack((m['weights'],w[select])),joints=np.vstack((m['joints'],j[select])),
                uv=np.vstack((m['uv']*[1.,(size-rows)/size],t)),tan=np.vstack((m['tan'],tan)),
                tex=np.vstack((atlas0,rgb)))
    return result,rows

def recovery(kind,components,edges,faces,views):
    """Opaque interior fragments can hide a shredded exterior in silhouette.

    Look at the welded cut edges as well as background seen through the
    model. A sparse tuft or intentional space between limbs by itself
    shouldn't trigger a rebuild.
    """
    torn=components>=70 and edges>.084*faces
    if kind=='crawler':return 'wrap' if torn else 'none'
    if kind!='quadruped' or components<70:return 'none'
    if torn and (np.median(views)>=.001 or (edges>.15*faces and components>=180)):
        return 'closed'
    return 'wrap' if np.median(views)>=.006 else 'none'

def prepare(folder,args):
    file=folder/'surface.npz'
    original=folder/'outer.npz'
    if (folder/'anchors.npz').exists():
        raise ValueError('Run undercoat before the strain solve')
    if not original.exists():shutil.copyfile(file,original)
    m=dict(np.load(original))
    before=audit(m)
    print('Pinholes in six views',before,flush=True)
    rig=json.loads((folder/'rig.json').read_text())
    if args.auto:
        geometry=trimesh.Trimesh(m['v'],m['f'])
        components=int(geometry.body_count)
        edges=int((np.bincount(geometry.edges_unique_inverse)==1).sum())
        kind=rig['spec']['rig']
        # Hands on hips and the gap between two coiled arms also enclose
        # background. Look for persistent gaps and fragmented topology.
        plan=recovery(kind,components,edges,len(m['f']),before)
        crawler=kind=='crawler'
        use=plan!='none'
        (folder/'coverage.json').write_text(json.dumps(dict(views=before,components=components,
            open_edges=edges,repair=bool(use),plan=plan),indent=2))
        if not use:
            original.unlink()
            return
        import plush
        if crawler:
            if not plush.automatic(folder,m,grid=432,radius=4,crawler=True):
                # Leave this mesh available for the small seam repair.
                original.unlink()
            return
        if plush.automatic(folder,m,require_closed=plan=='closed'):return
        if plan=='closed':
            # The smaller patcher leaves disconnected scraps visible over
            # an underlayer. Advance to the next bounded sculpt candidate.
            raise ValueError('Unable to close fragmented quadruped safely')
    ear=[x[2] for key,x in zip(rig['names'],rig['rest']) if key.startswith('ear')]
    ears=np.mean(ear) if ear else None
    head=rig['rest'][rig['names'].index('head')]
    result,rows=build(m,args.div,args.depth,args.level,args.sigma,ears,head)
    after=audit(result)
    meta=dict(original=before,coated=after,rows=rows,original_points=len(m['v']),
              faces_added=len(result['f'])-len(m['f']),div=args.div,depth=args.depth,
              level=args.level,sigma=args.sigma)
    print(meta,flush=True)
    if args.auto and np.median(after)>.016:
        raise RuntimeError('Persistent exposed fur across the silhouette')
    if np.mean(after)>=np.mean(before) or len(result['v'])>=180000 or len(result['f'])>=150000:
        raise RuntimeError('Undercoat failed silhouette or size check')
    (folder/'undercoat.json').write_text(json.dumps(meta,indent=2))
    np.savez(folder/'surface.npz',**result)
    (folder/'body.bin').unlink(missing_ok=True)
    views=[(0,4),(71,0),(180,8),(-115,4)]
    image=np.vstack([studio.sheet(q,views,480,bg=33) for q in [m,result]])
    cv2.imwrite(str(folder/'coat.jpg'),image[:,:,::-1],[cv2.IMWRITE_JPEG_QUALITY,96])

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('folder',type=Path)
    p.add_argument('--auto',action='store_true')
    p.add_argument('--div',type=int,default=265)
    p.add_argument('--depth',type=int,default=9)
    p.add_argument('--level',type=float,default=.885)
    p.add_argument('--sigma',type=float,default=1.51)
    args=p.parse_args()
    prepare(args.folder,args)
