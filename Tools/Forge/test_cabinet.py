"""Measured panel and sleeve guards for walking appliances."""
import unittest
from types import SimpleNamespace
from unittest.mock import patch
import numpy as np
import torso


class Cabinet(unittest.TestCase):
    def sample(self,*,hint='vending machine',top=.182,depth=.32,rear=True,hinges=False):
        frame=np.mgrid[-.16:.16:19j,-.18:.18:21j]
        x,y=frame.reshape(2,-1)
        roof=np.stack([x,y*top/.18,np.full_like(x,.927)],1)
        panel=np.stack([x,y,np.full_like(x,.534)],1)
        sleeve=np.stack([np.linspace(-.051,.048,122),np.full(122,.24),np.full(122,.686)],1)
        wing=sleeve.copy()
        wing[:,0]=np.linspace(-.157,-.101,122)
        arm=np.r_[sleeve,wing]
        opposite=arm if rear else sleeve
        v=np.r_[roof,panel,arm,opposite*[1,-1,1]]
        shape=dict(width=.18,depth=depth,shoulder=.74)
        if hinges:shape['hinges']={}
        torso.cabinet(dict(original='An arcade cabinet',prompt=hint),v,1.,shape)
        return shape

    def test_requires_case_and_geometry(self):
        self.assertNotIn('case',self.sample(hint='anthropomorphic knight'))
        self.assertNotIn('case',self.sample(top=.079))
        self.assertNotIn('case',self.sample(depth=.17))
        self.assertNotIn('case',self.sample(hinges=True))
        for kind in ('refrigerator','freezer','a blue fridge with arms','vending machine'):
            self.assertGreater(self.sample(hint=kind)['case'],.347)

    def test_two_separate_back_panels(self):
        self.assertNotIn('back_gap',self.sample(rear=False))
        np.testing.assert_allclose(self.sample()['back_gap'],[-.101,-.051])


class Reload(unittest.TestCase):
    def dip(self,depth=37.,step=False,squat=False,label='reload',loop=False):
        import feet
        names=['pelvis','hipR','ankleR','hipL','ankleL']
        class Row:
            def at(self,name):return self.p[names.index(name)]
        rig=SimpleNamespace(length=lambda k:22.,h=174.)
        rows=[Row() for _ in range(96)]
        for row,x in zip(rows,np.linspace(0.,1.,len(rows))):
            row.p=np.zeros((5,3))
            row.p[:,2]=[52.,52.,10.,52.,10.]
            descent=depth*np.sin(x*np.pi)**4
            row.p[[0,1,3],2]-=descent
            if not squat:
                row.p[2,2]-=descent
                if not step:row.p[4,2]-=descent
        clip=SimpleNamespace(actor=rig,poses=rows,loop=loop,name=label,meta={})
        limbs=[dict(goal=np.tile([0.,0.,10.],(len(rows),1)),
                    chain=[label+s for label in ('hip','knee','ankle')]) for s in 'RL']
        original=np.stack([p.p.copy() for p in rows])
        feet.recover_stance(clip,limbs)
        return clip,np.stack([p.p for p in rows])-original

    def test_pair_below_the_floor(self):
        clip,diff=self.dip()
        self.assertGreater(clip.prop_lift.max(),34.)
        self.assertLess(clip.prop_lift.max(),38.)
        self.assertLess(np.abs(np.diff(clip.prop_lift,2)).max(),.19)
        np.testing.assert_allclose(diff[:,:,2],np.repeat(clip.prop_lift[:,None],5,axis=1),atol=1.e-8)
        np.testing.assert_allclose(diff[:,:,:2],0.)

    def test_a_crouch_or_single_bad_ankle_does_not_raise_the_body(self):
        for options in (dict(step=True),dict(depth=8.),dict(label='jump'),dict(loop=True),
                        dict(squat=True),dict(depth=88.)):
            clip,diff=self.dip(**options)
            self.assertFalse(hasattr(clip,'prop_lift'))
            np.testing.assert_array_equal(diff,0.)

    def test_fixed_wrist_roll(self):
        from test_bracing import example
        import cuff
        actor,clip=example()
        actor.aux={'torso':{'case':True}}
        clip.name='reload'
        clip.loop=False
        clip.duration=1.45
        import copy
        clip.poses=[copy.deepcopy(clip.poses[0]) for _ in range(96)]
        p0,r0=clip.matrices()
        def attempt(success):
            def cloud(a,p,r,ids):
                return np.zeros((len(p),len(ids),3)) if not success else r[:,a.index['wristR']]
            def distances(g,x,t):
                gap=np.zeros(len(t))
                gap[30:69]=2.
                if success and np.abs(x[48,1,2])>.28:gap[30:69]=.18
                return gap[:,None]
            with patch('cuff.vertices',side_effect=cloud),patch('cuff.palmfit.samples',
                    return_value=(np.arange(40),np.ones(40))),patch('cuff.palmfit.articulate',
                    side_effect=distances):
                cuff.primary(clip)
        attempt(False)
        np.testing.assert_array_equal(clip.matrices()[1],r0)
        attempt(True)
        p,r=clip.matrices()
        self.assertIn('mitten',clip.meta)
        np.testing.assert_array_equal(p,p0)
        np.testing.assert_array_equal(r[[0,-1]],r0[[0,-1]])
        arm=actor.index['palmR']
        loc=actor.parent[arm]
        np.testing.assert_allclose(p[:,arm],p[:,loc]+r[:,loc]@actor.rel[arm],atol=1.e-7)
        stable=[k for k in range(len(actor.names)) if k not in (loc,arm)]
        np.testing.assert_array_equal(r[:,stable],r0[:,stable])
        np.testing.assert_allclose(np.linalg.det(r),1.,atol=1.e-7)


if __name__=='__main__':unittest.main()
