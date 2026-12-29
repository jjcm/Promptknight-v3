"""Quantify geometric cracks inside visible surfaces in orthographic views."""
import numpy as np
from scipy import ndimage as ndi


def open_lines(v,f):
    if v.ndim!=2 or v.shape[1]!=3 or not np.isfinite(v).all() or f.ndim!=2 or f.shape[1]!=3:
        raise ValueError('Malformed surface')
    if (not len(f) or not np.issubdtype(f.dtype,np.integer) or f.min()<0 or f.max()>=len(v)):
        raise ValueError('Missing surface faces')
    pts,remap=np.unique(v,axis=0,return_inverse=True)
    tri=remap.reshape(-1)[f]
    tri=tri[((tri!=np.roll(tri,1,axis=1)).all(axis=1))]
    if not len(tri):raise ValueError('Empty geometry')
    adj=np.roll(tri,1,axis=1)
    code=np.minimum(tri,adj).astype('int64')*len(pts)+np.maximum(tri,adj)
    edges,multiplicity=np.unique(code,return_counts=True)
    ends=edges[multiplicity==1]
    lines=pts[np.stack((ends//len(pts),ends%len(pts)),axis=1)]
    return lines,len(edges)


def gap(mesh,lines,size,angle,grid=896):
    import studio
    step=size/(grid*.89)
    cam=studio.camera(angle,2.)
    x0=np.array([0,0,size*.5])
    _,depth=studio.project(mesh,grid,grid,cam,step,.5*grid,x0,flat=True)
    z=(lines-x0)@cam
    z[:,:,:2]=z[:,:,:2]/step+.5*grid
    d=z[:,1,:2]-z[:,0,:2]
    lens=np.linalg.norm(d,axis=1)
    use=lens>=1.3
    lengths=lens[use]
    normal=d[use][:,::-1]*np.array([1.,-1.])/lengths[:,None]
    points=np.mean(z[use],axis=1)
    if not len(lengths):return dict(edges=0,gap=0.)
    in_frame=(np.min(points[:,:2],axis=1)>3)&(np.max(points[:,:2],axis=1)<grid-4)
    # Ignore exterior silhouettes, including open collars and hems.
    mask=np.isfinite(depth)
    core=ndi.binary_erosion(ndi.binary_fill_holes(mask),iterations=5)
    def probe(scale,a):
        u,v=np.rint(points[:,:2]+scale*normal).astype(int).T
        return a[np.clip(v,0,grid-1),np.clip(u,0,grid-1)]
    a,b=((points[:,2]-probe(t,depth))/step for t in (-1.3,1.3))
    # One side of a fracture lies on its front surface. The other
    # exposes background or a surface recessed by several pixels.
    interior=probe(0.,core)
    visible=in_frame & interior & (np.minimum(abs(a),abs(b))<2.3) & (np.maximum(a,b)>6.)
    return dict(edges=int(visible.sum()),gap=round(float(lengths[visible].sum()*step/size),4))


def score(m,h,*,screen=False):
    if not np.isfinite(h) or h<=0.:raise ValueError('Missing scale')
    b,e=open_lines(m['v'],m['f'])
    if screen and (len(b)<1500 or len(b)<.025*e):return None
    views=[gap(m,b,h,yaw) if len(b) else dict(edges=0,gap=0.) for yaw in (0,-35,35,158)]
    return dict(open=len(b),ratio=round(len(b)/e,6),visible=[v['edges'] for v in views],gap=[v['gap'] for v in views])


def widespread(report):
    """Require broad interior exposure in multiple front views of a torn fit.

    The length is measured in projected body heights. A high edge count
    alone would flag open garments and decorative sheets of armour.
    """
    if not report or report['open']<1500 or report['ratio']<.025:return False
    return sum(n>=96 and height>1. for n,height in zip(report['visible'][:3],report['gap'][:3]))>=2


def improved(before,after):
    """Accept a new contour only if it actually closes the detected gaps."""
    if not widespread(before) or widespread(after):return False
    a,b=before['gap'],after['gap']
    return (len(a)==len(b)==4 and after['open']<before['open']*.5 and
            sum(b)<sum(a)*.25 and all(y<=x+.03 for x,y in zip(a,b)))


def validate(report,actor):
    if not report.get('rebuild_surface'):return
    import fitcheck
    result=score(actor.surface(),actor.h)
    if not improved(report['openings'],result):raise ValueError('Replacement did not close surface gaps')
    # Include a different sample phase as well as the normal transfer test.
    if not fitcheck.probe(actor.key,actor.folder,phase=.109):raise ValueError('New contour failed additional poses')
    if not fitcheck.probe(actor.key,actor.folder):raise ValueError('New contour failed standard poses')
    return result
