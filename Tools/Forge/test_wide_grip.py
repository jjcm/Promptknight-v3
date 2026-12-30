"""Reach and non-penetration on a synthetic wide diver with a spherical helmet."""
import unittest
from test_short_reach import clip_for
import numpy as np,pose,grip,clearance,compact_fit
from types import SimpleNamespace
def guard(width=54,reach=32,face=31):
 a=clip_for([],half=width,arm=reach).actor
 a.h=188.;a.scale=a.h/180.
 # A synthetic diver in a wide flotation suit with a spherical helmet.
 a.p[0:5]=[[0,0,60],[0,0,82],[0,0,117],[1,0,132],[7,0,147]]
 a.p[5:,2]+=20.
 a.rel=a.p-a.p[a.parent];a.rel[0]=a.p[0]
 a.aux=dict(torso=dict(depth=76.,seam=43.,pit=104.,shoulder=131.,collar=145.),
            shoulderZ=131.,hipZ=60.)
 t=np.linspace(0,2*np.pi,48,endpoint=False)
 r,s=np.meshgrid(t,np.linspace(-np.pi/2.,np.pi/2.,29))
 points=np.array([np.cos(r)*np.cos(s),np.sin(r)*np.cos(s),np.sin(s)]).reshape(3,-1).T
 a.face_pts=np.array([4.,0,14.])+points*[face,41.,24.]
 v=points*[38.,41.,47.]+[0.,0.,93.]
 return a,SimpleNamespace(v=v,aux=a.aux,p=dict(zip(a.names,a.p)),size=[76,227,a.h])
def measure(a):
 errs=[]
 for g in range(5):
    samples=[]
    for angle in np.linspace(-.25,.25,7):
        p=pose.Pose(a)
        for k in ('chest','clavicleR','clavicleL'):p.point(k,pose.rz(.22+angle*.28))
        p.fk()
        pose.human_hold(p,g,aim=1.,pitch=angle)
        grip.human(p,g,p.weapon,p.weaponR,p.weaponS,aiming=True)
        gap=clearance.gap(p,g,p.weapon,p.weaponR,p.weaponS)
        d0=np.linalg.norm(p.at('palmR')-p.weapon-p.weaponR@np.array([0,1.75,-1.25])*p.weaponS)
        d1=np.linalg.norm(p.at('palmL')-p.weapon-p.weaponR@grip.support_point(g)*p.weaponS)
        samples.append((gap,d0,d1,p.weapon[0]))
    u=np.array(samples)
    errs.append((u[:,0].min(),u[:,1:3].max(),u[:,3].mean()))
 return np.array(errs)


class WideGrip(unittest.TestCase):
    def test_thick_torso_with_room_for_both_hands(self):
        actor,body=guard()
        self.assertLess(measure(actor)[4,0],-3.)
        compact_fit.shoulder_reach(body)
        self.assertTrue(pose.forward_mount(actor))
        distances=measure(actor)
        self.assertGreater(distances[:,0].min(),4.)
        self.assertLess(distances[:,1].max(),.001)

    def test_confine_to_supported_anatomy(self):
        for options in [dict(width=36.),dict(reach=42.)]:
            actor,body=guard(**options)
            compact_fit.shoulder_reach(body)
            self.assertFalse(pose.forward_mount(actor))
        for patch in [dict(seam=32.),dict(depth=45.),dict(hinges={'front':1.})]:
            actor,body=guard()
            body.aux['torso'].update(patch)
            compact_fit.shoulder_reach(body)
            self.assertFalse(pose.forward_mount(actor))
        actor,body=guard()
        body.p['palmL']=body.p['palmL']+[0.,-35.,0.]
        compact_fit.shoulder_reach(body)
        self.assertFalse(pose.forward_mount(actor))


if __name__=='__main__':unittest.main()
