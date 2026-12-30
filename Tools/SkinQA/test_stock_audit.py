"""Adversarial geometry, packet decoding and moving component coverage."""
import itertools
from pathlib import Path
import struct
import unittest
import numpy as np
from scipy.spatial import ConvexHull
import stock_audit as audit


class StockTest(unittest.TestCase):
    def setUp(self):
        self.box=np.asarray(list(itertools.product([-1.,1.],repeat=3)))
        self.planes=ConvexHull(self.box).equations
        self.tri=np.array([[[0.,0.,0.],[.5,.25,0.],[0.,.5,.25]]])
        self.solid=(np.array([[-1.]*3]),np.ones((1,3)),np.array([1]),[self.planes],[[0,2]],np.zeros(1))

    def test_separation_touch_and_witness(self):
        self.assertEqual(audit.certify(self.tri+[1.6,0.,0.],self.planes,1.,.5),0)
        self.assertEqual(audit.certify(self.tri+[1.6,0.,0.],self.planes,.5,.5),1)
        self.assertEqual(audit.certify(self.tri+[1.,0.,0.],self.planes,1.,0.),1)
        self.assertEqual(audit.certify(self.tri,self.planes,1.,0.),2)

    def test_triangle_cuts_box_with_all_vertices_outside(self):
        tri=np.array([[[-3.,0.,0.],[3.,0.,0.],[0.,5.,1.]]])
        self.assertTrue(np.all(np.max(np.abs(tri),axis=2)>1.5))
        self.assertEqual(audit.certify(tri,self.planes,1.,.5,depth=0),1)
        self.assertEqual(audit.certify(np.tile(tri,(145,1,1)),self.planes,1.,.5),2)

    def test_corner_can_be_cleared_by_subdivision(self):
        tri=np.array([[[1.,4.,0.],[4.,1.,0.],[4.,4.,0.]]])
        self.assertEqual(audit.certify(tri,self.planes,1.,.5,depth=0),1)
        self.assertEqual(audit.certify(tri,self.planes,1.,.5),0)

    def test_actual_edge_pierces_face_in_either_direction(self):
        plate=np.array([[[-1.,-1.,0.],[2.,-1.,0.],[-1.,2.,0.]]])
        needle=np.array([[[0.,0.,-2.],[0.,0.,3.],[2.,0.,3.]]])
        for a,b in ((needle,plate),(plate,needle)):
            hit=audit.crossings(a,b)
            self.assertTrue(np.any(np.linalg.norm(hit,axis=1)<1.e-10))
        for dz in (0.,.01,5.):
            self.assertFalse(len(audit.crossings(needle+[0.,0.,2.+dz],plate)))
        self.assertFalse(len(audit.crossings(plate,plate)))
        self.assertFalse(len(audit.crossings(needle,np.zeros_like(plate))))

    def test_strict_crossing_ignores_edge_touches_and_outside(self):
        target=np.array([[[0.,0.,0.],[2.,0.,0.],[0.,2.,0.]]])
        tri=np.array([[[1.,1.,-1.],[1.,1.,1.],[2.,2.,1.]]])
        self.assertFalse(len(audit.crossings(tri,target)))
        self.assertFalse(len(audit.crossings(tri+[.25,.25,0.],target)))
        self.assertTrue(len(audit.crossings(tri-[.25,.25,0.],target)))
        with self.assertRaises(ValueError):
            audit.crossings(tri*np.nan,target)

    def test_travel_culling_and_shared_hulls(self):
        xyz=self.tri[0]+[3.,0.,0.]
        move=np.zeros((3,3))
        t=np.array([[[0,1,2]]])
        run=lambda:audit.frame(xyz,t,self.solid,move,1.,.5)
        np.testing.assert_array_equal(run(),[0,0,0])
        move[1,0]=1.6
        np.testing.assert_array_equal(run(),[1,0,1])
        move[1,0]=3.
        np.testing.assert_array_equal(run(),[2,0,2])
        move[1,0]=np.nan
        with self.assertRaises(ValueError):run()

    def test_incident_triangles_include_tied_weights_and_seams(self):
        m=dict(v=np.random.default_rng(21).uniform(size=(5,3)),
               joints=np.array([[0,1],[1,0],[2,1],[2,0],[0,1]]),
               weights=np.array([[.5,.5],[.85,.15],[.82,.18],[.62,.38],[.71,.29]]),
               f=np.array([[0,2,3],[1,3,4],[2,3,4]]))
        count,ids,tris=audit.partition(m,1)
        self.assertEqual(count,2)
        self.assertEqual(set(map(tuple,ids[tris].reshape(-1,3))),{(0,2,3),(1,3,4)})
        with self.assertRaises(ValueError):audit.partition(m,3)
        m['weights'][0,0]=np.nan
        with self.assertRaises(ValueError):audit.partition(m,1)

    def test_decode_prop_and_fail_closed_on_bad_records(self):
        p,r,s=audit.props([b'body'+struct.pack('<3f4hf',2.,3.,4.,0,0,0,32767,.67)])
        np.testing.assert_array_equal(p,[[2.,3.,4.]])
        np.testing.assert_array_equal(r,[np.eye(3)])
        self.assertAlmostEqual(s[0],.67)
        for raw in ([],[bytes(24)],[b'bad']):
            with self.assertRaises(ValueError):audit.props(raw)

    def test_all_models_have_common_and_individual_pieces(self):
        for gun in range(5):
            lo,hi,part,rules,models,_=audit.solids(gun)
            self.assertTrue(np.all(hi>lo))
            self.assertTrue(set(part)<={0,1,2,3})
            self.assertTrue(any(set(ids)=={0,1,2} for ids in models))
            self.assertTrue(all(any(ids==[m]for ids in models)for m in (1,2)))
            a,b,s,_,_,pads=audit.solids(gun,True)
            travel=audit.mechanism.TRAVEL[gun]
            np.testing.assert_array_equal(part,s)
            offset=np.vstack((np.zeros(3),travel,travel[0]))[s]
            np.testing.assert_allclose(a,lo+offset.clip(max=0))
            np.testing.assert_allclose(b,hi+offset.clip(min=0))

    def test_rotation_signs_and_smoothed_varying_magazine_phase(self):
        # UE's pitch is measured upward from X, yaw turns X toward Y,
        # and positive roll turns Y toward negative Z.
        u=np.array([[0.,0.],[.24,0.],[.56,.5],[.88,1.],[1.,1.]])
        spin=audit.turns(3,u)
        np.testing.assert_allclose(spin[0],np.repeat(np.eye(3)[None],4,axis=0))
        np.testing.assert_allclose(spin[1],spin[0])
        np.testing.assert_allclose(spin[-2],spin[-1])
        self.assertLess(spin[-1,1,1,0],0.)
        self.assertGreater(spin[-1,3,2,0],spin[-1,1,2,0])
        self.assertLess(spin[-1,2,2,1],0.)
        np.testing.assert_allclose(np.degrees(np.arcsin(spin[2,1,2,0])),13*.93*.5)
        self.assertGreater(audit.turns(4,u)[-1,2,2,1],0.)
        np.testing.assert_allclose(audit.slides(3,u)[-1,3],audit.mechanism.TRAVEL[3,0])

    def test_final_points_use_rotated_group_and_bounds(self):
        # A box at X=4 rotated 90 degrees now encloses the point at Y=4.
        part=(self.solid[0]+[4,0,0],self.solid[1]+[4,0,0],self.solid[2],
              [ConvexHull(self.box+[4,0,0]).equations],[[1]],np.zeros(1))
        xyz=self.tri[0]+[0.,4.,0.]
        t=np.array([[[0,1,2]]])
        shift=np.zeros((4,3))
        spin=np.tile(np.eye(3),(4,1,1))
        np.testing.assert_array_equal(audit.frame(xyz,t,part,shift,1.,0.,spin),[0,0,0])
        spin[1]=np.array([[0,-1,0],[1,0,0],[0,0,1]])
        np.testing.assert_array_equal(audit.frame(xyz,t,part,shift,1.,0.,spin),[0,2,0])

    def test_cooked_vertices_and_rails_match_all_fifteen_weapons(self):
        audit.check_geometry(Path(__file__).resolve().parents[2]/'Content/Wardrobe')

    def test_real_clip_counts_and_no_double_counted_loop(self):
        pack=Path(__file__).resolve().parents[2]/'Content/Wardrobe/sol.pns'
        result=audit.check(pack,['aim_sniper','fire_sniper'])
        for name,frames in (('aim_sniper',94),('fire_sniper',22)):
            row=result[name]
            self.assertGreater(row['triangles'],5000)
            self.assertEqual(row['frames'],frames)
            self.assertTrue(all(v['clear']==frames for v in row['variants']))


if __name__=='__main__':
    unittest.main()
