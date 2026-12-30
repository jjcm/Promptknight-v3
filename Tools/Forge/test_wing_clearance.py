"""Free wing clearance, immutable contact clips, rigid arms and deformation gates."""
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import numpy as np
from scipy.spatial.transform import Rotation

from test_wing_cover import Bird
import wing_clearance as wings


def actor():
    b=Bird()
    b.rel=b.p-b.p[b.parent]
    # A pear-like torso with a separate little wing. Distinct from the
    # recorded bird. Include the shoulder blend, exclude its span.
    u,z=np.meshgrid(np.linspace(0,2*np.pi,80,endpoint=False),np.linspace(37,115,34))
    radius=49.-.003*(z-69.)**2
    body=np.column_stack([(7+radius*np.cos(u)).flat,(radius*np.sin(u)).flat,z.flat])
    b.m['v']=np.vstack((b.m['v'],body))
    n=len(body)
    b.m['joints']=np.vstack((b.m['joints'],np.tile([2,1,0,0],(n,1))))
    b.m['weights']=np.vstack((b.m['weights'],np.tile([.9,.1,0.,0.],(n,1))))
    return b


def hanging(b,n=57):
    p=np.tile(b.p,(n,1,1))
    r=np.tile(np.eye(3),(n,len(b.names),1,1))
    for side,sign in (('R',1.),('L',-1.)):
        first=b.index['shoulder'+side]
        for j in range(first+1,first+4):
            parent=b.parent[j]
            direction=np.array([.1,.12*sign,-1.])
            axis=b.rel[j]
            turn,_=Rotation.align_vectors([direction],[axis])
            cycle=Rotation.from_euler('y',-.09*np.cos(np.arange(n)[:,None]*2*np.pi/n)).as_matrix()
            r[:,parent]=cycle@turn.as_matrix()
            p[:,j]=p[:,parent]+r[:,parent]@b.rel[j]
    return p,r


class FreeWings(unittest.TestCase):
    def test_restore_two_free_tips_without_adding_keys_or_changing_the_elbows(self):
        a=actor()
        p,r=hanging(a)
        p0,r0=p.copy(),r.copy()
        grid=wings.envelope(a)
        self.assertIsNotNone(grid)
        dest,rot,report=wings.relax(a,p,r,48.,True,grid)
        self.assertEqual(set(report),{'L','R'})
        np.testing.assert_array_equal(p,p0)
        np.testing.assert_array_equal(r,r0)
        self.assertEqual(dest.shape,p.shape)
        for side,sign in (('L',-1.),('R',1.)):
            self.assertLessEqual(report[side]['max_angle'],38.)
            self.assertLess(report[side]['after'],report[side]['before'])
            j=a.index['palm'+side]
            self.assertGreater(np.min(sign*dest[:,j,1]),49.)
            shoulder=a.index['shoulder'+side]
            np.testing.assert_allclose(dest[:,shoulder],p0[:,shoulder])
            for k in range(shoulder+1,j+1):
                parent=a.parent[k]
                np.testing.assert_allclose(dest[:,k],dest[:,parent]+rot[:,parent]@a.rel[k],atol=1.e-8)
                before=r[:,parent].transpose(0,2,1)@r[:,k]
                np.testing.assert_allclose(rot[:,parent].transpose(0,2,1)@rot[:,k],before,atol=1.e-8)
        np.testing.assert_array_equal(rot[:,:4],r0[:,:4])
        # The idle cycle should cross the loop in a single small step.
        self.assertLess(np.max(np.linalg.norm(dest[0]-dest[-1],axis=-1)),.5)

    def test_covariant_when_body_faces_a_different_direction(self):
        a=actor()
        p,r=hanging(a)
        grid=wings.envelope(a)
        q=Rotation.from_euler('xyz',[.35,-.16,1.3]).as_matrix()
        v=np.array([-7.,17.,8.])
        a1,b1,report1=wings.relax(a,p,r,48.,True,grid)
        a2,b2,report2=wings.relax(a,p@q.T+v,q@r,48.,True,grid)
        self.assertEqual(report1,report2)
        np.testing.assert_allclose(a2,a1@q.T+v,atol=1.e-8)
        np.testing.assert_allclose(b2,q@b1,atol=1.e-8)

    def test_clear_or_already_raised_arms_are_unchanged(self):
        a=actor()
        grid=wings.envelope(a)
        p=np.tile(a.p,(24,1,1))
        r=np.tile(np.eye(3),(len(p),len(a.p),1,1))
        _,_,report=wings.relax(a,p,r,30.,False,grid)
        self.assertFalse(report)

    def test_ordinary_hand_or_inadequate_body_evidence(self):
        a=actor()
        a.aux['handFans']=True
        self.assertIsNone(wings.envelope(a))
        self.assertIsNone(wings.envelope(Bird()))

    def test_never_alter_armed_or_contact_actions_or_repeat_a_correction(self):
        for name,gun,meta in [('idle',1,{}),('swap',-1,{}),('heal',-1,{}),('win',-1,{}),
                              ('down',-1,{}),('walk',-1,{'wing_lift':{}})]:
            self.assertIsNone(wings.apply(SimpleNamespace(gun=gun,name=name,meta=meta)))

    def test_reject_increased_stretch_before_any_frame_is_edited(self):
        a=actor()
        p,r=hanging(a)
        clip=SimpleNamespace(actor=a,gun=-1,name='walk',duration=1.,loop=False,meta={},
                             matrices=lambda:(p,r),poses=[None]*len(p))
        with patch('inspect_motion.edge_sample',return_value=None),patch(
             'inspect_motion.stretch',side_effect=[dict(p01=.64,p99=1.3),dict(p01=.62,p99=1.6)]):
            self.assertIsNone(wings.apply(clip))
        self.assertEqual(clip.meta,{})


if __name__=='__main__':unittest.main()
