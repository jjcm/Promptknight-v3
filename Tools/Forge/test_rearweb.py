"""A tentacle, its UV seam, a loose sucker, and a low overhanging mantle."""
import numpy as np
import rearweb


def test():
    verts=[]
    faces=[]
    def patch(a,b,y,z,rows=19):
        start=len(verts)
        for x in np.linspace(a,b,rows):
            verts.extend([[-x,y+dy,z] for dy in (-.016,.016)])
        for i in range(start,len(verts)-2,2):
            faces.extend([[i,i+1,i+2],[i+1,i+3,i+2]])
    patch(.12,.64,0.,.105,39)
    patch(.64,1.,0.,.105,23)
    main=len(verts)
    patch(.45,.49,.011,.096,4)
    arm=len(verts)
    patch(.17,.83,0.,.262,29)
    patch(.13,.84,.498,.172,20)
    v=np.array(verts)
    f=np.array(faces)
    u=np.array([-1.,0.,0.])
    w=np.array([0.,-1.,0.])
    old=v.copy()
    mark,root=rearweb.retract(v,f,u,w,1.)
    assert root<.31 and mark[main:arm].all()
    assert not mark[arm:].any()
    assert np.array_equal(old[~mark],v[~mark])
    assert np.max(v[:arm]@u)<.4
    lengths=lambda p:np.linalg.norm(p[f]-p[np.roll(f,1,axis=1)],axis=-1)
    assert np.max(lengths(v)-lengths(old))<.011
    n=np.zeros_like(v)
    rearweb.normals(v,f,n,mark)
    assert np.isfinite(n).all() and np.min(np.linalg.norm(n[mark],axis=1))>.99
    assert not rearweb.dome(v,f,1.).any()
    try:
        rearweb.retract(old,f,-u,w,1.)
    except ValueError:
        pass
    else:
        raise AssertionError('An empty sector must not be repaired')
    print("Passed UV-split limb, separate sucker, mantle overlap and empty sector")


if __name__=='__main__':test()
