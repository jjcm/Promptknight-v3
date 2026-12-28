"""Small CPU fixtures for a paired background trap and hard-shell coating."""
import tempfile
from pathlib import Path
from types import SimpleNamespace
import unittest

import numpy as np
from scipy.spatial.transform import Rotation

import appliance
import influences


def actor():
    labels=['pelvis','waist','chest','neck','head','arm','leg']
    return SimpleNamespace(kind='biped',names=labels,index={n:i for i,n in enumerate(labels)},
        h=180.,aux=dict(hipZ=55.,torso=dict(case=62.,width=32.,back_gap=[-22.,-14.])),
        parent=np.array([-1,0,1,2,3,2,0]),rel=np.ones((7,3)),
        spec=dict(prompt='A mint fridge.',original='An enamel refrigerator'))


class Cabinet(unittest.TestCase):
    def test_no_references_accessories_or_other_rigs(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            a=actor()
            self.assertTrue(appliance.eligible(a,root))
            for s in ('wings','backpack','rocket','shield','cape','fins','rear lights'):
                a.spec['original']='Fridge with '+s
                self.assertFalse(appliance.eligible(a,root))
            a=actor()
            a.aux['torso'].pop('back_gap')
            self.assertFalse(appliance.eligible(a,root))
            a=actor()
            a.kind='quadruped'
            self.assertFalse(appliance.eligible(a,root))
            (root/'reference.jpg').touch()
            self.assertFalse(appliance.eligible(actor(),root))

    def test_two_matching_interior_gaps_required(self):
        img=np.full((501,501,4),68,'u1')
        img[:,:,3]=255
        img[162:184,146:160]=255
        self.assertFalse(appliance.gaps(img))
        img[162:184,340:354]=255
        self.assertTrue(appliance.gaps(img))
        img[162:184,340:354,3]=0
        self.assertFalse(appliance.gaps(img))
        self.assertFalse(appliance.gaps(img[:,:,:3]))

    def test_must_see_mirrored_thin_white_extrusions(self):
        z=np.linspace(113,139,543)
        wing=np.column_stack([np.linspace(-25,-22,len(z)),45+.8*np.sin(z),z])
        back=np.column_stack([np.full_like(z,-24.),np.zeros_like(z),z])
        pts=np.vstack([back,wing,wing*[1,-1,1]])
        uv=np.array([[.25,.25],[.75,.75],[.75,.75]]).repeat(len(z),axis=0)
        m=dict(v=pts,uv=uv,tex=np.array([[[12,120,79]]*2,[[199,212,209]]*2],'u1'),
               f=np.arange(len(pts)).reshape(-1,3))
        def check():return appliance.detect(m,actor().aux['torso'],180.)
        self.assertIsNotNone(check())
        m['tex'][1,1]=[255,60,0]
        self.assertIsNone(check())
        m['tex'][1,1]=[200]*3
        pts[-len(z):,0]=0.
        self.assertIsNone(check())

    def test_tessellation_exactly_closes_the_original_edges(self):
        t=np.linspace(0,2*np.pi,96,endpoint=False)
        pts=np.column_stack([11*np.cos(t),28*np.sin(t)])
        edges=set(zip(range(96),np.roll(np.arange(96),-1)))
        for contour in (pts,pts[::-1]):
            nodes,tri=appliance.triangulate(contour,180.)
            self.assertGreater(len(nodes),len(pts))
            self.assertEqual(set(map(tuple,appliance.border(tri))),edges)
        self.assertIsNone(appliance.aperture(np.array(list(edges)+[(0,4)])))
        self.assertIsNone(appliance.aperture(np.array(list(edges)[1:])))

    def test_face_bytes_survive_coating(self):
        a=actor()
        v=np.column_stack([np.zeros(216),np.linspace(-40,40,216),np.linspace(58,175,216)])
        mass=np.arange(len(v))/len(v)
        w=np.column_stack([mass,1.-mass,mass*0.,mass*0.]).astype('f')
        m=dict(v=v,weights=w,joints=np.tile([4,2,0,0],(len(v),1)).astype('u1'))
        a.surface=lambda:m
        before=(influences.face(a)*influences.quantize(a)).sum(1)
        appliance.brace(a,m)
        np.testing.assert_array_equal((influences.face(a)*influences.quantize(a)).sum(1),before)
        np.testing.assert_allclose(m['weights'].sum(1),1.,atol=1e-6)

    def test_pack_review_checks_every_track_without_editing_the_actor(self):
        import pose,pack,production_quality
        a=object.__new__(pose.Actor)
        a.__dict__.update(vars(actor()))
        a.p=np.zeros((len(a.names),3))
        a.rel=a.p.copy()
        a.m=dict(v=np.array([[1.,1.,0.],[4.,1.,0.],[1.,4.,0.]]),f=np.array([[0,1,2]]),
                 weights=np.tile([.501,.499,0.,0.],(3,1)),joints=np.tile([0,1,0,0],(3,1)))
        poses=[pose.Pose(a) for _ in range(27)]
        for i,p in enumerate(poses):
            p.r[:]=Rotation.from_euler('x',.018*i).as_matrix()
        before=a.m['weights'].copy()
        clips={name:dict(poses=poses) for name in production_quality.TRACKS}
        r=appliance.export_review(a,clips,pack.quantize_quats)
        self.assertFalse(r['warnings'] or r['blockers'])
        self.assertEqual(r['samples'],51*21)
        self.assertEqual(r['edges'],3)
        self.assertEqual(set(r['tracks']),production_quality.TRACKS)
        self.assertEqual(r['tracks']['crouch']['p01'],1.)
        self.assertEqual(r['tracks']['crouch']['p99'],1.)
        np.testing.assert_array_equal(a.m['weights'],before)
        a.m['joints'][1]=[4,4,0,0]
        stretched=[pose.Pose(a) for _ in range(12)]
        for p in stretched:p.r[4]=Rotation.from_euler('z',np.pi).as_matrix()
        # Exaggerate the lever arm so the bent edge crosses the hard limit.
        a.p[4,1]=16.
        clips['down']=dict(poses=stretched)
        r=appliance.export_review(a,clips,pack.quantize_quats)
        self.assertEqual(r['blockers'],['down'])
        del clips['down']
        with self.assertRaises(ValueError):appliance.export_review(a,clips,pack.quantize_quats)

    def test_swap_twist_respects_wrist_contacts_and_endpoints(self):
        a=actor()
        a.index=dict(elbowR=0,wristR=1,elbowL=2,wristL=3)
        a.parent=np.array([-1,0,-1,2])
        poses=[]
        for angle in (0.,2.8,0.,0.,0.,0.):
            r=np.tile(np.eye(3),(4,1,1))
            r[0]=Rotation.from_euler('x',angle,degrees=True).as_matrix()
            poses.append(SimpleNamespace(r=r,p=np.array([[0.,0.,0.],[1.,0.,0.]]*2)))
        clip=SimpleNamespace(actor=a,name='swap',duration=5/128.,loop=False,poses=poses,meta={})
        original=np.stack([q.r for q in poses])
        contacts=iter([.1,-.1])
        self.assertIsNone(appliance.unwind(clip,lambda _:next(contacts)))
        np.testing.assert_array_equal(np.stack([q.r for q in poses]),original)
        # A large turn falls outside the correction window.
        poses[1].r[0]=Rotation.from_euler('x',4.1,degrees=True).as_matrix()
        self.assertIsNone(appliance.unwind(clip,lambda _:0.))
        poses[1].r[0]=original[1,0]
        info=appliance.unwind(clip,lambda _:0.)
        self.assertEqual(set(info),{'R'})
        self.assertLess(info['R']['after'],info['R']['before'])
        expected=original.copy()
        expected[1,0]=np.eye(3)
        np.testing.assert_allclose(np.stack([q.r for q in poses]),expected,atol=1e-6)
        self.assertIsNone(appliance.unwind(clip,lambda _:0.))

    def test_freezer_turn_cannot_move_palms_feet_or_muzzle(self):
        a=actor()
        poses=[]
        for pitch in (0.,30.,65.,-20.,-85.):
            r=np.repeat(np.eye(3)[None],7,axis=0)
            r[3:5]=Rotation.from_euler('y',[[.5*pitch],[pitch]],degrees=True).as_matrix()
            poses.append(SimpleNamespace(r=r,p=a.rel.copy(),weapon=a.rel[0].copy()))
        appliance.frame(a,{'test':dict(poses=poses)})
        untouched=[0,1,2,5,6]
        for p in poses:
            self.assertLessEqual(Rotation.from_matrix(p.r[4]).magnitude(),np.deg2rad(12.)+1e-8)
            np.testing.assert_array_equal(p.p[untouched],a.rel[untouched])
            np.testing.assert_array_equal(p.r[untouched],np.tile(np.eye(3),(len(untouched),1,1)))
            np.testing.assert_array_equal(p.weapon,a.rel[0])


if __name__=='__main__':unittest.main()
