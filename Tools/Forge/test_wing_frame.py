"""Flight frame regression on an entirely synthetic closed fan."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import numpy as np

import anatomy
import fitcheck
import influences
import pose
import wing_frame


SPEC=dict(id='powder',name='Powder',rig='ray',winged=True,span=224.,
          original='A silver moth with two blue dots on each wing')


def fan(*,tilt=0.,yaw=0.):
    # One watertight mesh, two long ridges and a much deeper thorax.
    rings,sides=169,48
    y=np.linspace(-.495,.495,rings)[:,None]
    ph=np.linspace(0.,2.*np.pi,sides,endpoint=False)[None,:]
    taper=np.sqrt(1.-(2*y)**2)
    depth=.009+.059*np.exp(-(y/.061)**2)
    chord=(.163+.048*np.cos(6*np.pi*y))*taper
    v=np.stack([np.cos(ph)*depth*taper,y+0.*ph,np.sin(ph)*chord],axis=2).reshape(-1,3)
    v=np.vstack([v,[0.,-.5,0.],[0.,.5,0.]])
    turn=pose.rz(yaw)@pose.ry(tilt)
    v=v@turn.T
    n=np.arange(rings*sides).reshape(rings,sides)
    a,b=n[:-1].ravel(),n[1:].ravel()
    d,c=np.roll(n,-1,axis=1)[:-1].ravel(),np.roll(n,-1,axis=1)[1:].ravel()
    top=n[-1];bottom=n[0]
    f=np.vstack([np.column_stack(x) for x in ((a,b,d),(b,c,d),
                 (bottom,np.roll(bottom,-1),np.full(sides,len(v)-2)),
                 (top,np.full(sides,len(v)-1),np.roll(top,-1)))])
    q,r,s=v[f].transpose(1,0,2)
    normal=np.cross(r-q,s-q)
    N=np.zeros_like(v)
    for j in range(3):np.add.at(N,f[:,j],normal)
    N/=np.linalg.norm(N,axis=1)[:,None]
    uv=(v@turn)[:,1:]+.5
    return dict(v=v,n=N,uv=uv,f=f.astype('i4'),tex=np.full((16,16,3),151,np.uint8))


class WingFrame(unittest.TestCase):
    def test_rigid_change_of_basis_keeps_the_art(self):
        for tilt in (0.,.121,-.082):
            m=fan(tilt=tilt,yaw=.044)
            old={k:x.copy() for k,x in m.items()}
            with self.assertRaisesRegex(ValueError,'Spread both wings'):
                anatomy.Rig(dict(SPEC,yaw=0.),{k:x.copy() for k,x in old.items()})
            rig=anatomy.Rig(SPEC,m)
            self.assertEqual(len(rig.names),26)
            self.assertGreater(rig.p['head'][0],rig.p['pelvis'][0])
            self.assertLess(rig.p['tail7'][0],rig.p['pelvis'][0])
            self.assertGreater(rig.p['finR7'][1],.48*rig.size[1])
            self.assertAlmostEqual(rig.size[1],224.)
            self.assertIn('wing_frame',rig.conversion)
            R=np.array(rig.conversion['rotation'])
            np.testing.assert_allclose(R.T@R,np.eye(3),atol=1e-10)
            self.assertAlmostEqual(np.linalg.det(R),1.)
            p=old['v']@R.T*rig.conversion['scale']
            np.testing.assert_allclose(p-p[0],m['v']-m['v'][0],atol=1.e-10)
            np.testing.assert_allclose(old['n']@R.T,m['n'],atol=1.e-10)
            import pigment
            bounds=old['v'].min(0),old['v'].max(0)
            xyz=pigment.inverse(m['v'],rig.conversion,bounds)
            np.testing.assert_allclose(xyz,old['v'][:,[1,0,2]]*[-1.,-1.,1.],atol=1e-10)
            for attr in ('uv','f','tex'):np.testing.assert_array_equal(old[attr],m[attr])

    def test_side_and_reverse_need_separate_evidence(self):
        import cv2,studio
        with TemporaryDirectory() as d:
            img=Path(d)/'wings.png'
            front=fan()
            tex=np.full((384,768,3),112,np.uint8)
            # Distinct markings on both sides, only one like the source.
            for origin in (192,576):
                for sign in (-1,1):
                    at=(origin+sign*19,220 if origin==192 else 168)
                    cv2.circle(tex,at,12,(0,14,31),-1)
                    cv2.circle(tex,at,7,(247,232,55),-1)
                    cv2.circle(tex,(origin+sign*10,201 if origin==192 else 180),
                               7,(63,180,230),-1)
            front['uv'][:,0]=(front['uv'][:,0]+(front['v'][:,0]<0))*.5
            front['tex']=tex
            frame,_=studio.project(front,720,720,studio.camera(0),1.05/720,360,
                                   np.zeros(3),flat=True)
            self.assertTrue(cv2.imwrite(str(img),frame[:,:,[2,1,0,3]]))
            expected=None
            for angle in (0.,np.pi,np.pi/2,-np.pi/2):
                m=dict(front)
                m['v']=front['v']@pose.rz(angle).T
                m['n']=front['n']@pose.rz(angle).T
                rig=anatomy.Rig(SPEC,m,img)
                entry=rig.conversion['wing_frame']
                self.assertEqual(entry['facing'],'matched')
                if expected is None:expected=m['v']
                else:np.testing.assert_allclose(m['v'],expected,atol=1.e-6)
            # A silhouette alone cannot choose which side is the face.
            frame[:,:,:3]=94
            self.assertTrue(cv2.imwrite(str(img),frame))
            edge=dict(front,v=front['v']@pose.rz(np.pi/2))
            self.assertIsNone(wing_frame.recover(edge,edge['v'],SPEC,img))
            self.assertIsNone(wing_frame.recover(edge,edge['v'],SPEC,None))
            rear=wing_frame.recover(front,front['v'],SPEC,img)
            self.assertFalse(rear[1]['reversed'])
            self.assertEqual(rear[1]['facing'],'uncertain')

    def test_guards(self):
        v=fan()['v']
        self.assertIsNotNone(wing_frame.upright(v,SPEC))
        for patch in (dict(rig='hover'),dict(winged=False),dict(yaw=0.),dict(landmarks={}),
                      dict(original='A bat'),dict(original='A moth on a logo'),
                      dict(original='A moth with folded wings'),dict(original='A moth pinned to a sleeve')):
            self.assertIsNone(wing_frame.upright(v,dict(SPEC,**patch)))
        curtain=v.copy()
        curtain[:,0]=np.where(curtain[:,0]>0,.052,-.052)
        slant=v.copy()
        pick=v[:,1]<0
        slant[pick]=slant[pick]@pose.ry(.27).T
        for omitted in (v[v[:,1]<.08],v[np.abs(v[:,1])>.106],v[np.abs(v[:,1]-.3)>.09],
                        v*[1.,1.,.45],v*[.19,1.,1.],v*[1.5,1.,1.],v*0.,v[:43],
                        v@pose.ry(.92),v@pose.rz(1.57),curtain,slant):
            self.assertIsNone(wing_frame.upright(omitted,SPEC))

    def test_fit_and_byte_influences(self):
        with TemporaryDirectory() as work:
            target=Path(work)/'rig'
            m=fan()
            rig=anatomy.Rig(dict(SPEC,original='An indigo butterfly'),m)
            rig.weights(m)
            anatomy.save(m,rig,target)
            self.assertTrue(fitcheck.probe(SPEC['id'],target))
            import fit_receipt,json
            report=target/'fitcheck.json'
            self.assertEqual(len(json.loads(report.read_bytes())['tests']),16)
            self.assertEqual(fit_receipt.entry(report),dict(issues=['flight_axis'],
                             methods=['wing_frame'],result='accepted'))
            self.assertTrue(fitcheck.probe(SPEC['id'],target,phase=.109))
            a=pose.Actor(target)
            u=a.surface()
            u['weights']=influences.quantize(a)/255.
            np.savez(target/'surface.npz',**u)
            self.assertTrue(fitcheck.probe(SPEC['id'],target,phase=.109))
            head=np.sum(u['weights']*(u['joints']==a.index['head']),axis=1)
            self.assertLess(head[np.abs(u['v'][:,1])>.25*a.size[1]].max(),.01)
            self.assertGreater(head.max(),.95)


if __name__=='__main__':
    unittest.main()
