"""A small rigid hull, measured pads and a temporarily hidden front knee."""
from itertools import product
from unittest import TestCase,main
from unittest.mock import patch
import numpy as np
import crawler_support as support
import pose,skitter,timing
from carapace import fan,leg


def creature(pairs=4,depth=1.2):
    a=pose.Actor.__new__(pose.Actor)
    a.kind='crawler'
    a.h=95.
    a.aux=dict(pairs=pairs,feet=[])
    names=['pelvis','chest','head','abdomen']
    parents=[-1,0,1,0]
    rest=[[0.,0.,43.],[13.,0.,43.],[32.,0.,50.],[-18.,0.,46.]]
    vertices=[]
    joints=[]
    def box(pt,size,j):
        for corners in product([-1.,1.],repeat=3):
            vertices.append(np.asarray(pt)+np.asarray(size)*corners)
            joints.append([j,0,0,0])
    for j,s,sign in fan(pairs):
        x=18.-36.*j/(pairs-1)
        k=len(names)
        names.extend(leg(j,s))
        a.aux['feet'].append(names[-1])
        parents.extend([0,k,k+1])
        rest.extend([[x,sign*11.,34.],[x*1.48,sign*46.,49.],[x*1.94,sign*57.,3.]])
        box(rest[-1],[4.,2.,3.],k+2)
    # A central hanging shell, far from every rigid support patch.
    box([0.,0.,depth+21.],[11.5,8.,21.],0)
    a.names=names
    a.index={name:i for i,name in enumerate(names)}
    a.parent=np.array(parents)
    a.p=np.asarray(rest)
    a.rel=a.p-a.p[a.parent]
    a.rel[0]=a.p[0]
    a.m=dict(v=np.array(vertices,dtype='f'),joints=np.asarray(joints,dtype='u1'),
             weights=np.tile([1.,0.,0.,0.],(len(joints),1)).astype('f'))
    return a


def take(a,name='run'):
    frames=[]
    for t in np.arange(48)/48.:
        ph=pose.TAU*t
        f=pose.sample(a,t,speed=1.96 if name=='run' else 0.)
        f.p[0,2]-=6.+3.*np.sin(ph)
        f.fk()
        frames.append(f)
    return timing.Motion(a,name,frames,.8,True,{})


class Support(TestCase):
    def test_rest_swivel_stays_on_same_side_when_a_pad_is_lost(self):
        a=creature()
        p=pose.Pose(a)
        b,k,e=leg(0,'R')
        up=skitter.hinge(a,0,'R')
        target=a.at(e).copy()
        direction=pose.unit(target-a.at(b))
        for delta in (-.006,-.001,0.,.001,.006):
            p.p[a.index[e]]=p.at(b)+40.*pose.unit(up+delta*direction)
            swivel=support.guide(p,b,k,e,up,target)
            self.assertAlmostEqual(swivel@direction,0.,places=7)
            self.assertGreater(swivel@up,.95)

    def test_straight_limbs_have_a_stable_fallback(self):
        a=creature()
        p=pose.Pose(a)
        b,k,e=leg(2,'L')
        target=p.at(e)
        axis=pose.unit(target-p.at(b))
        p.p[a.index[k]]=p.at(b)+10.*axis
        u=support.guide(p,b,k,e,axis,target)
        self.assertAlmostEqual(np.linalg.norm(u),1.,places=6)
        self.assertAlmostEqual(u@axis,0.,places=6)

    def test_step_across_seam_is_checked_only_on_loops(self):
        clip=take(creature())
        for i,p in enumerate(clip.poses):p.r[1]=pose.ry(.017*i)
        clip.name='landing'
        self.assertGreater(support.verify(clip)['seam'],40.)
        clip.loop=False
        self.assertEqual(support.verify(clip)['seam'],0.)

    def test_clean_solve_remains_bit_identical(self):
        clip=take(creature(depth=32.))
        skitter.gait(clip,np.array([1.,0.,0.]))
        self.assertNotIn('shell_support',clip.meta)
        saved=clip.matrices()
        support.refine(clip,saved,lambda _:self.fail('unnecessary second solve'))
        for x,y in zip(saved,clip.matrices()):np.testing.assert_array_equal(x,y)

    def test_reach_keeps_the_stride_and_each_support(self):
        for pairs in (3,4,5):
            with self.subTest(pairs=pairs):
                a=creature(pairs)
                clip=take(a)
                skitter.gait(clip,np.array([1.,0.,0.]))
                change=clip.meta['shell_support']
                self.assertLess(change['before']['low_cm'],-1.)
                self.assertGreater(change['after']['low_cm'],-.5)
                self.assertGreater(clip.stride,0.)
                q=support.verify(clip)
                self.assertTrue(support.contact_ok(clip,q))
                self.assertEqual(len(clip.meta['contact']['duty']),2*pairs)

    def test_failed_replant_restores_frames_and_contact_record(self):
        clip=take(creature())
        original=clip.matrices()
        clip.meta['contact']={'max_drop_cm':3.}
        def miss(reserve):
            for p in clip.poses:p.p[:,2]+=20.
            clip.meta['contact']['max_drop_cm']=9.
        with patch.object(support,'contact_ok',return_value=False) as check:
            support.refine(clip,original,miss)
        check.assert_called()
        self.assertEqual(clip.meta,{'contact':{'max_drop_cm':3.}})
        for x,y in zip(original,clip.matrices()):np.testing.assert_array_equal(x,y)

    def test_altered_foot_timing_is_rejected(self):
        clip=take(creature())
        with self.assertRaisesRegex(ValueError,'timing'):
            support.refine(clip,clip.matrices(),lambda _:clip.meta.update(contact={'pad0R':.4}))

    def test_clearance_envelope_crosses_the_loop_boundary(self):
        clip=take(creature())
        low=np.zeros(48)
        low[0]=-6.
        lift=support.lift(low,clip)
        self.assertGreater(lift[0],6.)
        self.assertAlmostEqual(lift[1],lift[-1],places=6)
        self.assertGreater(lift[1],lift[24]+1.)


if __name__=='__main__':main()
