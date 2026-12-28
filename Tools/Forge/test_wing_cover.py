"""Small CPU-only cases for the folded-wing surface pass."""
import unittest
from unittest.mock import patch

import numpy as np

import influences
import palmfit
import wing_cover


class Bird:
    def __init__(self):
        self.kind='biped'
        self.h=178.
        self.names=['pelvis','waist','chest','head']
        self.aux={'torso':{'wing_mount':46.,'seam':39.}}
        self.parent=[-1,0,1,2]
        self.p=[[0.,0.,60.],[0.,0.,78.],[10.,0.,98.],[4.,0.,134.]]
        vertices=[]
        uv=[]
        joints=[]
        for side,sign in (('L',-1),('R',1)):
            n=len(self.names)
            self.names.extend(k+side for k in ('clavicle','shoulder','elbow','wrist','palm'))
            self.parent.extend([2,n,n+1,n+2,n+3])
            self.p.extend([[14.,7*sign,106.],[14.,30*sign,106.],[-8.,46*sign,107.],
                           [-8.,62*sign,112.],[-6.,67*sign,113.]])
            for blade in (True,False):
                for k in range(66):
                    vertices.append([-9.+k%6,sign*((32 if blade else 50)+(k%3==1)),97.+k//6*.4])
                    uv.append([.25 if blade else .75,.51+sign*.10])
                    joints.append([2 if blade else n+3,n+1,n+2,0])
        self.index={n:i for i,n in enumerate(self.names)}
        self.parent=np.asarray(self.parent)
        self.p=np.asarray(self.p)
        count=len(vertices)
        tex=np.zeros((512,512,3),'u1')
        tex[:,:256]=[197,202,213]
        tex[:,256:]=[44,72,179]
        self.m=dict(v=np.asarray(vertices,'f'),n=np.tile([0.,0.,1.],(count,1)),
                    joints=np.asarray(joints,'u1'),weights=np.tile(np.array([.83,.12,.05,0.],'f'),(count,1)),
                    uv=np.asarray(uv,'f'),tex=tex,f=np.arange(count,dtype='i').reshape(-1,3),
                    bind_vital=np.zeros(count,dtype=int))

    def surface(self):return self.m
    def length(self,name):
        j=self.index[name]
        return np.linalg.norm(self.p[j]-self.p[self.parent[j]])


def review(low=.49,high=2.12,issues=(),block=()):
    holds=('aim_pistol','aim_smg')
    return dict(tracks={k:dict(p01=low,p99=high) for k in holds},warnings=list(issues),blockers=list(block))


class Covers(unittest.TestCase):
    def test_fitting_reference_and_symmetry(self):
        a=Bird()
        self.assertIsNotNone(wing_cover.anchors(a))
        a.p[a.index['wristL'],1]-=6.
        self.assertIsNone(wing_cover.anchors(a))
        a=Bird()
        a.aux['handFans']=['L']
        self.assertIsNone(wing_cover.anchors(a))
        a.aux={'torso':{'seam':40.}}
        self.assertIsNone(wing_cover.anchors(a))
        with patch('wing_cover.Path.exists',return_value=True):
            self.assertIsNone(wing_cover.apply(Bird(),dict.fromkeys(range(51)),None))
        self.assertIsNone(wing_cover.apply(Bird(),{},None))

    def test_matching_paint_only(self):
        a=Bird()
        pose=wing_cover.anchors(a)
        self.assertEqual(len(wing_cover.palette(a,pose)),4)
        a.m['tex'][300:,:256]=[54,87,228]
        self.assertIsNone(wing_cover.palette(a,pose))
        a.m['tex'][:]=100
        self.assertIsNone(wing_cover.palette(a,pose))
        a=Bird()
        a.m['uv'][:]=0.
        self.assertIsNone(wing_cover.palette(a,pose))

    def test_closed_tapered_edges_normal_direction_and_seated_bases(self):
        a=Bird()
        pose=wing_cover.anchors(a)
        colors=wing_cover.palette(a,pose)
        original=dict(a.m)
        n=len(a.m['v'])
        self.assertEqual(wing_cover.insert(a,pose,colors),1540)
        m=a.m
        for field in ('v','uv','joints','weights','f','tex','bind_vital'):
            np.testing.assert_array_equal(original[field],m[field][:len(original[field])])
        faces=m['f'][len(original['f']):]
        self.assertEqual(len(faces),3024)
        edges=np.sort(faces[:,[0,1,1,2,2,0]].reshape(-1,2),axis=1)
        self.assertTrue(np.all(np.unique(edges,axis=0,return_counts=True)[1]==2))
        x,y,z=m['v'][faces].transpose(1,0,2)
        geom=np.cross(z-x,y-x)
        self.assertTrue((np.linalg.norm(geom,axis=1)>1.e-6).all())
        self.assertGreater(np.mean(np.sum(geom*m['n'][faces].mean(1),axis=1)>0),.99)
        np.testing.assert_allclose(np.linalg.norm(m['n'][n:],axis=1),1.,atol=1.e-6)
        self.assertLess(np.max(abs(m['v'][n::110,1])),.13*a.h)
        self.assertTrue(np.all(influences.quantize(a)[n:].sum(1)==255))
        self.assertFalse(influences.face(a)[n:].any())
        self.assertTrue((m['uv'][n:]>0).all() and (m['uv'][n:]<1.).all())

    def test_retained_edges_new_edges_and_contact_gate(self):
        start=review(.39,2.31,('aim_smg','aim_pistol'))
        for retained,all_edges,expected in (
                (review(issues=('sniper',)),review(),False),
                (review(),review(issues=('carry_sniper',)),False),
                (review(),review(block=('reload',)),False),
                (review(),review(),True)):
            a=Bird()
            original=a.m
            # The tiny folded cloth sample is synthetic. Test that the
            # real joint remap is kept private until both reviews clear.
            with patch('wing_cover.inspect_motion.packet_review',side_effect=[start,retained,all_edges]):
                data=wing_cover.apply(a,dict.fromkeys(range(51)),None)
            self.assertEqual(data['applied'],expected)
            self.assertEqual(a.m is original,not expected)
            self.assertEqual(data['package'],all_edges if expected else start)
            n=len(original['v'])
            for i in range(2):
                ids,_=palmfit.samples(a,i)
                self.assertTrue(len(ids) and ids.max()<n)
                np.testing.assert_array_equal(a.m['weights'][ids],original['weights'][ids])

    def test_skip_quiet_or_single_affected_track(self):
        for report in (review(),review(.39,issues=['aim_smg'])):
            a=Bird()
            old=a.m
            with patch('wing_cover.inspect_motion.packet_review',return_value=report) as gate:
                self.assertIsNone(wing_cover.apply(a,dict.fromkeys(range(51)),None))
            self.assertIs(a.m,old)
            gate.assert_called_once()

    def test_reject_a_changed_grip_even_when_both_edge_sets_improve(self):
        a=Bird()
        old=a.m
        original=wing_cover.soften
        def drift(draft,stations):
            n=original(draft,stations)
            idx=palmfit.samples(draft,0)[0][0]
            draft.m['weights'][idx,:2]+=[-.012,.012]
            return n
        start=review(.39,2.31,('aim_smg','aim_pistol'))
        with patch('wing_cover.inspect_motion.packet_review',side_effect=[start,review(),review()]), \
                patch('wing_cover.soften',side_effect=drift):
            result=wing_cover.apply(a,dict.fromkeys(range(51)),None)
        self.assertFalse(result['applied'])
        self.assertIs(a.m,old)


if __name__=='__main__':unittest.main()
