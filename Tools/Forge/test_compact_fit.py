"""Exercise compact landmarks and tail movement on known analytic shapes."""
from types import SimpleNamespace
import unittest
import numpy as np

import compact_fit
import low_tail
import pose


def sample():
    rng=np.random.default_rng(58)
    def patch(center,radii):
        return np.array(center)+rng.uniform(-1.,1.,(240,3))*np.array(radii)
    pairs=[patch([0.,sign*.51,.49],[.032,.035,.034]) for sign in (-1,1)]
    feet=[patch([0.,sign*.105,.04],[.05,.034,.04]) for sign in (-1,1)]
    tail=patch([-.445,-.31,.07],[.058,.116,.061])
    return np.vstack([[0,0,0],[0,0,1],*pairs,*feet,tail])


class Compact(unittest.TestCase):
    spec=dict(rig='biped',original='A red panda with one bushy striped tail')

    def test_dropped_palms_require_adjacent_clear_sections_on_each_side(self):
        h=145.
        d=dict(shoulder=.67*h,pit=.55*h,seam=.176*h,depth=.34*h)
        palms={name:np.array([0.,s*.35,.29])*h for name,s in [('palmL',-1),('palmR',1)]}
        points=np.array([[0.,s*y,z]for s in (-1,1) for z in np.arange(.24,.338,.006)
                for y in np.r_[np.arange(.008,.174,.007),np.arange(.30,.395,.004)]])*h
        m={'v':points}
        a=SimpleNamespace(kind='biped',h=h,aux=dict(hipZ=.31*h,torso=d),
                          spec={},at=palms.__getitem__,surface=lambda:m)
        self.assertIsNone(compact_fit.proportions(a.aux,h))
        self.assertIsNotNone(compact_fit.dropped_arms(a))
        for aux in ('rear_mount','low_tail','drape'):
            a.aux[aux]={}
            self.assertIsNone(compact_fit.dropped_arms(a))
            del a.aux[aux]
        for extent in (0.,.012,.022):
            # Fill either the full channel or the middle cut only. Two
            # outer slices separated by a solid joint cannot certify a gap.
            plug=np.array([[0.,y,z] for z in np.arange(.24,.338,.006) if not extent or abs(z-.29)<extent
                           for y in np.arange(.17,.31,.007)])*h
            m['v']=np.vstack((points,plug))
            self.assertIsNone(compact_fit.dropped_arms(a))
        m['v']=points
        palms['palmL'][2]-=.068*h
        self.assertIsNone(compact_fit.dropped_arms(a))
        palms['palmL'][2]=.55*h
        self.assertIsNone(compact_fit.dropped_arms(a))

    def test_thin_shell_is_a_recoverable_layout_error(self):
        from unittest.mock import patch
        import carapace
        rig=SimpleNamespace(spec=dict(rig='crawler',pairs=3,prompt='bronze beetle'),
            v=np.ones((6,3)),surface={'f':[]},size=[1.,1.,1.],conversion={},aux={})
        with patch.object(carapace,'shell',return_value=(0.,1.,None)), \
             patch.object(carapace,'find_feet',return_value=([],None)), \
             patch.object(carapace,'paths',return_value=(None,[],rig.v,np.zeros(len(rig.v)))):
            with self.assertRaisesRegex(ValueError,'Missing central shell'):
                carapace.install(rig)
        self.assertFalse(rig.aux)

    def test_landmarks_ignore_one_low_tail(self):
        v=sample()
        expected=np.array([1.02,-3.02])
        for scale in (.13,1.,173.):
            test=v*scale+[*expected,6.]
            result=compact_fit.low_tail(test,self.spec)
            self.assertIsNotNone(result)
            self.assertLess(np.linalg.norm(result-expected),.011*scale)
        for options in [dict(yaw=0),dict(winged=True),dict(landmarks=[1]),dict(rig='ray'),
                        dict(original='Panda with two tails'),dict(original='Panda with no tail')]:
            self.assertIsNone(compact_fit.low_tail(v,dict(self.spec,**options)))
        twin=v[-240:]*[1,-1,1]
        self.assertIsNone(compact_fit.low_tail(np.vstack([v,twin]),self.spec))
        self.assertIsNone(compact_fit.low_tail(v[:-240],self.spec))
        oneboot=v.copy()
        oneboot[(v[:,1]>.02)&(v[:,2]<.14),2]=.21
        self.assertIsNone(compact_fit.low_tail(oneboot,self.spec))

    def test_tail_rise_preserves_arms_feet_skin_and_loop(self):
        v=sample()*170.
        n=len(v)
        m=dict(v=v,weights=np.tile([1.,0.,0.,0.],(n,1)),joints=np.zeros((n,4),int))
        actor=SimpleNamespace(p=np.array([[0.,0.,51.]]),parent=np.array([0]),names=['pelvis'],
                              index={'pelvis':0},rel=np.array([[0.,0.,51.]]),surface=lambda:m,
                              kind='biped',h=170.,aux={})
        self.assertIsNone(low_tail.locate(actor))
        actor.aux['low_tail']=True
        clips=dict(test=dict(loop=True,length=1.,poses=[]))
        frames=clips['test']['poses']
        for t in np.linspace(0.,np.pi*2,60,endpoint=False):
            p=pose.Pose(actor)
            p.root([0.,1.5*np.sin(t),6.*np.cos(t)-7.],pose.rz(.06*np.sin(t)))
            frames.append(p)
        a,bank,audit=low_tail.install(actor,clips)
        report=audit['track']['test']
        self.assertLess(report['before_cm'],-9.)
        self.assertGreater(report['after_cm'],1.9)
        self.assertLessEqual(report['peak_lift_rad'],.47)
        self.assertGreater(report['peak_lag_rad'],0.)
        np.testing.assert_allclose(m['weights'].sum(1),1.,atol=1.e-6)
        self.assertFalse(np.any(m['joints'][:-240,:]==a.index['brush']))
        self.assertEqual(a.parent[-1],a.index['pelvis'])
        out=bank['test']['poses']
        for p,old in zip(out,frames):
            np.testing.assert_array_equal(p.p[:-1],old.p)
            np.testing.assert_array_equal(p.r[:-1],old.r)
            np.testing.assert_allclose(p.p[-1],p.p[0]+p.r[0]@a.rel[-1],atol=1.e-6)
        self.assertLess(np.linalg.norm(out[0].r[-1]-out[-1].r[-1]),.026)


if __name__=='__main__':unittest.main()
