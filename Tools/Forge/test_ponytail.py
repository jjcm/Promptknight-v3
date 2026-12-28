"""Continuous weights, frame-rate stability and a free lock on a single shell."""

from types import SimpleNamespace
from pathlib import Path

import numpy as np
from scipy.spatial.transform import Rotation

import ponytail
import secondary


def dummy():
    # A hanging tapered shape connected at a narrow high bridge to the
    # head. A second, broader ring simulates the standing collar.
    rows = []
    faces = []
    width = 25

    def ring(x, z, r, previous=False):
        n = len(rows)
        for i in range(width):
            u = 2*np.pi*i/(width-1)
            rows.append([x + r*np.cos(u), r*np.sin(u), z])
            if previous and i:
                j = n+i
                faces.extend([[j-width-1, j-width, j], [j-width-1, j, j-1]])

    for i in range(18):
        ring(0., 119.+1.45*i, 8., i)
    for i in range(17):
        ring(.6, 147.+1.24*i, 6.+.5*np.sin(i*.33), i)
    for i in range(5):
        ring(-2.-2.4*i, 168.+np.sin(np.pi*i/4), 2., True)
    for i in range(27):
        ring(-13.1-.13*i, 167.-i*1.08, 3.-1.5*(i/26.)**2, True)
    mesh = dict(v=np.round(rows,4).astype("f"), f=np.array(faces, dtype="i"),
                weights=np.tile([1.,0.,0.,0.],(len(rows),1)), joints=np.zeros((len(rows),4),int))
    a = SimpleNamespace(p=np.array([[0.,0.,126.],[0.,0.,147.]]), names=["chest","head"],
                        index={"chest":0,"head":1}, h=178., kind="biped", folder=Path("."),
                        spec={"prompt":"A blue courier with a high ponytail."}, parent=np.array([-1,0]))
    a.at = lambda k:a.p[a.index[k]]
    a.surface = lambda:mesh
    return a, mesh


def take(a,hz):
    poses = []
    for theta in np.arange(hz*2) * (np.pi/hz):
        r = np.array([np.eye(3), Rotation.from_euler("zy",[.46*np.sin(theta),.17*np.cos(theta)]).as_matrix()])
        p = a.p + np.array([.3*np.sin(theta),.8*np.cos(2*theta),1.2*np.cos(theta)])
        poses.append(SimpleNamespace(r=r,p=p))
    return dict(poses=poses,loop=True,length=2.)


def check():
    a,m = dummy()
    f = ponytail.locate(a)
    assert f and len(f["ids"])>400 and 20.<f["span"]<33.
    assert np.max(m["v"][f["ids"],0]) < -7.
    assert not f['fan']
    extra,fan=dummy()
    fringe=fan['v'][:,0]<-9.41
    fan['v'][fringe,1]*=3.74
    fan['v'][fringe,2]=167.+(fan['v'][fringe,2]-167.)*.597
    broad=ponytail.locate(extra)
    assert broad and broad['fan'] and broad['span']<22.
    assert np.ptp(fan['v'][broad['ids'],1])>broad['span']
    assert (fan['v'][broad['ids'],0]<-7.2).all()
    a.spec["prompt"] = "A blue courier in a helmet."
    assert not ponytail.locate(a)
    assert not ponytail.outline(dict(m,f=np.empty((0,3),int)),a.at("head"),a.h)
    a,m = dummy()
    source = {str(hz):take(a,hz) for hz in [30,60,120]}
    a,clips,summary = secondary.resolve(a,source)
    assert len(summary)==1 and len(a.names)==7
    assert np.allclose(m["weights"].sum(1),1.) and (m["weights"]>=0.).all()
    assert (m["joints"][:450]==0).all()
    paths = []
    for hz in (30,60,120):
        poses = clips[str(hz)]["poses"]
        assert len(poses)==2*hz and len(source[str(hz)]["poses"][0].r)==2
        tips = []
        for p in poses:
            assert np.isfinite(p.r).all() and np.allclose(np.linalg.det(p.r),1.)
            assert np.allclose(p.p[2:]-p.p[a.parent[2:]],np.einsum("nij,nj->ni",p.r[a.parent[2:]],a.rel[2:]))
            tips.append(p.p[-1]+p.r[-1]@(f["tip"]-a.p[-1]))
        paths.append(np.stack(tips)[::hz//30])
        rep = summary[0]["track"][str(hz)]
        assert .4 < rep["peak_cm"] < 20. and rep["seam_cm"] < 1.1*rep["max_step_cm"]
    assert np.max(np.linalg.norm(paths[0]-paths[-1],axis=1)) < .7
    print("Hanging lock, UV seams, contact, continuous bend and 30/60/120 Hz passed")


if __name__=="__main__":
    check()
