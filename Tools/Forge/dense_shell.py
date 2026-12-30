"""Recover the opaque body of a dense hover sculpt after endpoint collapse.

The GLB simplifier can spend most of its triangles on the *inside* of a glow.
Unwrap a separate candidate from occupied material cells. This is a last local
fit attempt before resculpting, never a way to override a negative fit verdict.
"""
from pathlib import Path
import json
import re
import time

MIN_CELLS=14_000_000
MAX_CELLS=56_000_000
LIMIT=2048


def eligible(spec,verdict,receipt):
    if spec.get('rig')!='hover' or not verdict or verdict.get('issues')!=['endpoint']:
        return False
    # An intentionally translucent character needs its translucent parts.
    if re.search(r'\b(glass|transparent|invisible|translucent|ethereal|hologram|halo|ghost|aura|glowing|smoke|jellyfish)\b',
                 spec.get('original',''),re.I):return False
    try:data=json.loads(receipt.read_bytes())
    except (ValueError,OSError):return False
    return (isinstance(data,dict) and data.get('method')=='source_volume'
            and type(data.get('cells')) is int and MIN_CELLS<=data['cells']<=MAX_CELLS)


def choose(coords,ink,side):
    """Keep material with a real surface and omit a detached floor reflection."""
    import numpy as np
    opaque=ink[:,5]>=128
    ratio=opaque.mean()
    if not .45<=ratio<=.985:raise ValueError('No separable shell')
    data=coords[opaque]
    span=np.ptp(data,axis=0).astype(float)
    if span.min()<side*.12 or span.max()<side*.45:raise ValueError('Lost body')
    z=data[:,2]
    levels=np.unique(z)
    gaps=np.flatnonzero(np.diff(levels)>5)
    base=0
    if len(gaps):
        n=gaps[0]
        thickness=float(levels[n]-levels[0])
        delta=float(levels[n+1]-levels[n])
        if (thickness<=span[2]*.10 and delta<=span[2]*.15 and
                levels[n]<=side*.105):
            foot=z<=levels[n]
            if (foot.mean()<=.10 and np.min(np.ptp(data[foot,:2],axis=0))>thickness*3.):
                base=int(levels[n])+1
    if base:opaque&=coords[:,2]>=base
    return opaque,dict(solid=round(float(ratio),5),floor=base)


def envelope(x,res=408):
    import numpy as np
    from scipy import ndimage
    from skimage.measure import marching_cubes
    pad=6
    lo=x.min(0)
    span=np.ptp(x,axis=0)
    step=span.max()/res
    shape=np.ceil(span/step).astype(int)+2*pad+1
    voxels=np.zeros(shape,dtype=bool)
    for i in range(0,len(x),524288):
        px=np.rint((x[i:i+524288]-lo)/step).astype('i4')+pad
        voxels[tuple(px.T)]=True
    closed=ndimage.binary_closing(voxels,iterations=1)
    solid=ndimage.binary_fill_holes(closed)
    if solid.mean()<.04 or solid.mean()>.84:raise ValueError('No closed body')
    field=ndimage.gaussian_filter(solid.astype('f'),sigma=.72,truncate=2.8)
    del closed,solid,voxels
    v,f,_,_=marching_cubes(field,.38,gradient_direction='ascent',allow_degenerate=False)
    if len(f)>5_000_000:raise ValueError('Envelope too dense')
    return lo+(v-pad)*step,f


def surface(x):
    import numpy as np
    import pymeshlab as ml
    import trimesh
    v,f=envelope(x)
    ms=ml.MeshSet()
    ms.add_mesh(ml.Mesh(vertex_matrix=v,face_matrix=f))
    ms.meshing_remove_connected_component_by_face_number(mincomponentsize=160,removeunref=True)
    ms.meshing_decimation_quadric_edge_collapse(targetfacenum=72000,autoclean=True,
            preservenormal=True,preservetopology=True)
    m=ms.current_mesh()
    body=trimesh.Trimesh(m.vertex_matrix(),m.face_matrix(),process=False)
    if (not 20000<=len(body.faces)<=78000 or not body.is_winding_consistent or
            not np.isfinite(body.vertices).all() or body.volume<=0 or
            np.max(np.abs(body.bounds-[x.min(0),x.max(0)]))>.018):
        raise ValueError('Incomplete contour')
    return body


def colors(points,coords,ink):
    import numpy as np
    from scipy.spatial import cKDTree
    tree=cKDTree(coords,leafsize=20,balanced_tree=False,compact_nodes=False)
    rgba=np.empty((len(points),6),'u1')
    near=np.empty(len(points),'f')
    for j in range(0,len(points),131072):
        distance,cells=tree.query(points[j:j+131072],6,workers=3)
        coeff=1./(.22+distance*distance)**1.7
        coeff/=coeff.sum(axis=1)[:,None]
        rgba[j:j+len(coeff)]=np.rint(np.einsum('ij,ijk->ik',coeff,ink[cells]))
        near[j:j+len(coeff)]=distance[:,0]
    gap=np.quantile(near,[.5,.95,.99,1.])
    if not np.isfinite(gap).all() or gap[2]>7 or gap[3]>28:raise ValueError('Distant material')
    return rgba,gap.round(4).tolist()


def bake(body,coords,ink,origin,step):
    import numpy as np
    import pigment,trimesh,xatlas
    from scipy import ndimage
    from PIL import Image
    atlas=xatlas.Atlas()
    xyz=np.ascontiguousarray(body.vertices,'f')
    atlas.add_mesh(xyz,np.ascontiguousarray(body.faces,'i4'))
    opt=xatlas.PackOptions()
    opt.resolution=LIMIT
    opt.padding=7
    atlas.generate(pack_options=opt)
    idx,f,uv=atlas[0]
    if len(uv)>105000:raise ValueError('Fragmented charts')
    used,points=pigment.atlas(dict(uv=uv,f=f,tex=range(LIMIT)),xyz[idx])
    color,gap=colors((points-origin)/step,coords,ink)
    tex=np.zeros(used.shape+(6,),dtype='u1')
    tex[used]=color
    i,j=ndimage.distance_transform_edt(~used,return_distances=False,return_indices=True)
    tex=tex[i,j]
    mr=np.empty_like(tex[:,:,:3])
    mr[:,:,0]=255
    mr[:,:,1:]=tex[:,:,3:5]
    pbr=trimesh.visual.material.PBRMaterial(name='Recovered',baseColorTexture=Image.fromarray(tex[:,:,:3]),
             metallicRoughnessTexture=Image.fromarray(mr),metallicFactor=1.,roughnessFactor=1.,
             alphaMode='OPAQUE',doubleSided=True)
    visual=trimesh.visual.texture.TextureVisuals(uv=uv*[1.,-1.]+[0.,1.],material=pbr)
    normal=body.vertex_normals[idx][:,[0,2,1]]*[1,1,-1]
    mesh=trimesh.Trimesh(vertices=xyz[idx][:,[0,2,1]]*[1,1,-1],faces=f,vertex_normals=normal,
                            visual=visual,process=False)
    return mesh,dict(gap=gap,vertices=len(uv),triangles=len(f),coverage=round(float(used.mean()),5))


def rebuild(master,photo,output):
    import numpy as np
    import material_plate as plate
    start=time.monotonic()
    field=plate.lookup(master,photo)
    if not field:raise ValueError('No verified source material')
    meta=json.loads(field.with_suffix('.json').read_bytes())
    if not MIN_CELLS<=meta['cells']<=MAX_CELLS:raise ValueError('Outside repair budget')
    with np.load(field,allow_pickle=False) as data:
        if str(data['master'])!=meta['master'] or str(data['concept'])!=meta['concept']:
            raise ValueError('Unregistered field')
        step=float(data['voxel'])
        origin=data['origin']
        coords,ink=data['coords'],data['values']
    if (not abs(step*1536-1.)<1.e-5 or origin.shape!=(3,) or not np.allclose(origin,-.5)
            or coords.shape!=(meta['cells'],3) or coords.dtype!='u2' or coords.max()>=1536
            or ink.shape!=(len(coords),6) or ink.dtype!='u1'):
        raise ValueError('Unexpected field dimensions')
    mask,details=choose(coords,ink,1536)
    coords,ink=coords[mask],ink[mask]
    body=surface(coords.astype('f')*step+origin.astype('f'))
    result,metrics=bake(body,coords,ink,origin,step)
    output.parent.mkdir(parents=True,exist_ok=True)
    temp=output.with_suffix('.partial')
    temp.write_bytes(result.export(file_type='glb'))
    record=dict(version=1,source=meta['master'],field=meta['field'],photo=meta['concept'],
                mesh=plate.sha(temp),seconds=round(time.monotonic()-start,2),**details,**metrics)
    temp.replace(output)
    note=output.with_suffix('.json')
    scratch=note.with_suffix('.pending')
    scratch.write_text(json.dumps(record,sort_keys=True))
    scratch.replace(note)
    print('Opaque body recovered',metrics,record['seconds'],flush=True)


if __name__=='__main__':
    import argparse
    cli=argparse.ArgumentParser()
    for item in ('master','photo','output'):cli.add_argument(item,type=Path)
    a=cli.parse_args()
    rebuild(a.master,a.photo,a.output)
