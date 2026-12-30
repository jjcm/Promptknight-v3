"""A short-legged test puppet with an overhang. All dimensions in cm."""
from types import SimpleNamespace
import unittest
from unittest.mock import patch
import numpy as np

import pose,timing,low_swing as swing


def walk(arm=False):
    names=['pelvis']
    parents=[-1]
    points=[[0.,0.,40.]]
    cloth=[]
    joints=[]
    for s,k in (('R',1.),('L',-1.)):
        for net,offset in [(('hip','knee','ankle','toe'),
                            [[0,14,40],[1,14,19],[-5,14,6],[4,14,2]]),
                           (('shoulder','elbow','wrist','palm'),
                            [[16,40,58],[23,43,39],[30,46,27],[39,47,14]])]:
            first=len(names)
            parents.extend([0,first,first+1,first+2])
            names.extend(n+s for n in net)
            points.extend([np.array(p)*[1,k,1] for p in offset])
        for name,pt in [('ankle',[-5,14,0]),('toe',[3,14,0]),
                         ('knee',[26 if k<0 else 10,8,18]),
                         ('palm',[31,51,-4 if arm and k<0 else 3])]:
            cloth.append(np.array(pt)*[1,k,1])
            joints.append([names.index(name+s),0,0,0])
    points=np.array(points)
    surface=dict(joints=np.array(joints),weights=np.tile([1.,0.,0.,0.],(len(cloth),1)),v=np.array(cloth))
    actor=SimpleNamespace(h=150.,index={k:i for i,k in enumerate(names)},p=points,
                          rel=points-points[parents],parent=parents,names=names,kind='biped',
                          aux={'hipZ':40.,'torso':{'depth':76.}},surface=lambda:surface)
    rows=[]
    for f in np.arange(64)/64:
        row=pose.Pose(actor)
        # Fold the shin back only during the airborne interval.
        row.r[actor.index['kneeL']]=pose.ry(1.06*max(0.,np.cos(2*np.pi*f))**2)
        row.fk()
        rows.append(row)
    return timing.Motion(actor,'right',rows,1.1,True,dict(contact=dict(
        right=0.,left=.5,duty=.387,forward=[0.,1.,0.])),stride=21.)


def check(clip,worse=False):
    old=dict(p01=.7,p99=1.6)
    with patch.object(swing.review,'edge_sample',return_value=()), \
            patch.object(swing.review,'stretch',side_effect=[old,dict(old,p99=2.) if worse else old]):
        return swing.apply(clip)


class Clearance(unittest.TestCase):
    def test_lift_without_changing_stance_or_boot_roll(self):
        clip=walk()
        p,r=clip.matrices()
        report=check(clip)
        self.assertTrue(report)
        self.assertLess(report['legL']['before'],-3.)
        self.assertGreater(report['legL']['after'],-1.5)
        self.assertLessEqual(report['legL']['max_angle'],22.)
        q,t=clip.matrices()
        stance=np.abs(np.arange(64)/64-.5)<=.387/2
        np.testing.assert_array_equal(p[stance],q[stance])
        np.testing.assert_array_equal(r[stance],t[stance])
        protected=[i for k,i in clip.actor.index.items() if k not in ('hipL','kneeL')]
        np.testing.assert_array_equal(r[:,protected],t[:,protected])
        np.testing.assert_array_equal(p[:,0],q[:,0])
        self.assertEqual((clip.stride,len(clip.poses)),(21.,64))
        self.assertIsNone(check(clip))

    def test_clear_knuckles_but_leave_held_arms(self):
        clip=walk(True)
        report=check(clip)
        self.assertIn('handL',report)
        self.assertGreater(report['handL']['after'],-.1)
        carry=walk(True)
        carry.name='carry_rifle'
        carry.gun=2
        p,r=carry.matrices()
        check(carry)
        q,t=carry.matrices()
        for k in ('shoulder','elbow','wrist','palm'):
            j=carry.actor.index[k+'L']
            np.testing.assert_array_equal(p[:,j],q[:,j])
            np.testing.assert_array_equal(r[:,j],t[:,j])

    def test_decline_an_unsafe_edit_before_mutation(self):
        for setting in ('strain','ordinary','airborne','missing','wings','clear'):
            clip=walk()
            if setting=='ordinary':clip.actor.aux['torso']['depth']=44.
            if setting=='airborne':clip.name='jump'
            if setting=='missing':clip.meta={}
            if setting=='wings':clip.actor.aux['torso']['wing_mount']=1.
            if setting=='clear':clip.actor.surface()['v'][6,0]=8.
            p,r=clip.matrices()
            self.assertIsNone(check(clip,worse=setting=='strain'),setting)
            q,t=clip.matrices()
            np.testing.assert_array_equal(p,q)
            np.testing.assert_array_equal(r,t)


if __name__=='__main__':
    unittest.main()
