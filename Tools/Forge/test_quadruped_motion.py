"""Small, rounded replica of the public corgi fixture. No model downloads."""
import json
from pathlib import Path
import tempfile
import unittest

import numpy as np

import pose


def dog(scale):
    points={}
    def add(name,parent,x,y,z):
        points[name]=(parent,[x,y,z])
    shift=35*(scale-1.)
    add('pelvis',None,-37,0,40+shift)
    add('waist','pelvis',-2,0,42+shift)
    add('chest','waist',28,0,40+shift)
    add('neck','chest',37,0,51+shift)
    add('head','neck',49,0,75+shift)
    for i in range(3):
        add('tail'+str(i),'tail'+str(i-1) if i else 'pelvis',-51-6*i,-i,46+shift)
    for side,sign in pose.SIDES:
        add('ear'+side,'head',45,12*sign,95+shift)
        for root,leg in [('chest',[('shoulder',39,13,41),('elbow',31,14,29),
                                      ('carpal',38,14,14),('front',39,12,5)]),
                         ('pelvis',[('hip',-31,12,40),('knee',-22,13,30),
                                     ('hock',-34,13,14),('back',-35,18,5)])]:
            for name,x,y,z in leg:
                add(name+side,root,x,y*sign,5+scale*(z-5))
                root=name+side
    names=list(points)
    spec=dict(spec=dict(rig='quadruped',id='fixture'),names=names,aux={},size=[144,66,112+shift],
              parent=[names.index(n) if n else -1 for n,_ in points.values()],
              rest=[p for _,p in points.values()])
    with tempfile.TemporaryDirectory() as tmp:
        (Path(tmp)/'rig.json').write_text(json.dumps(spec))
        return pose.Actor(tmp)


class KneePlane(unittest.TestCase):
    def test_continuity(self):
        # Dense samples catch a pole flip even between two film frames. Vary
        # proportions, direction, speed and dip separately from the original.
        for scale in (.70,1.,1.35):
            a=dog(scale)
            for v,dip,angle in ((2,0,0),(1.6,0,.45),(1.5,0,1.45),(.8,1,0),(1.5,0,3.1)):
                with self.subTest(scale=scale,speed=v,direction=angle):
                    clips=[pose.sample(a,i/96.,speed=v,crouch=dip,direction=angle) for i in range(97)]
                    xyz=np.array([p.p for p in clips])
                    rot=np.array([p.r for p in clips])
                    np.testing.assert_allclose(xyz[0],xyz[-1],atol=1.e-6)
                    lengths=np.linalg.norm((xyz-xyz[:,a.parent])[:,1:],axis=2)
                    self.assertLess(np.max(np.abs(lengths-np.linalg.norm(a.rel[1:],axis=1))),1.e-5)
                    delta=rot[1:]@rot[:-1].swapaxes(2,3)
                    degrees=np.degrees(np.arccos(np.clip((np.trace(delta,axis1=2,axis2=3)-1)*.5,-1,1)))
                    self.assertLess(np.max(degrees),42.)
                    for side,sign in pose.SIDES:
                        for foot in ('back','front'):
                            paw=xyz[:,a.index[foot+side]]
                            self.assertGreater(paw[:,1].min() if sign>0 else -paw[:,1].max(),.2)
                            self.assertGreaterEqual(paw[:,2].min(),4.999)
                            self.assertGreater(np.ptp(paw[:,2]),.2)

    def test_first_frame_has_no_unrequested_stride(self):
        a=dog(1.)
        q=pose.sample(a,.03,speed=0,direction=0)
        r=pose.sample(a,.03,speed=0,direction=1.1)
        for side,_ in pose.SIDES:
            for foot in ('back','front'):
                np.testing.assert_allclose(q.at(foot+side),a.at(foot+side),atol=1.e-5)
                np.testing.assert_allclose(q.at(foot+side),r.at(foot+side),atol=1.e-5)


if __name__=='__main__':unittest.main()
