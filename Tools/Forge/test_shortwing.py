"""Guard the shoulder fit and low pelvis anchor for short-winged birds."""
import unittest
from types import SimpleNamespace
import numpy as np
import shortwing

BIRD='A red chicken walking on two yellow feet with very short rounded wings and a golden beak.'


class BirdTests(unittest.TestCase):
    def test_only_fitted_wing_tips_settle_against_the_prop(self):
        # Keep the material vertex positions fixed while exercising a
        # proximal arm, a loose feather, a wing tip and two controls.
        x=np.array([6.,18.,20.,24.,24.,24.])
        points=np.column_stack((x,x*0,x*0))
        q=np.array([[.35,.25,.31,.09]]*4+[[.06,.12,.45,.37],[0.,0.,.7,.3]],'f')
        m=dict(v=points.copy(),joints=np.tile([1,2,3,0],(len(x),1)),weights=q.copy())
        model=SimpleNamespace(kind='biped',aux=dict(torso=dict(wing_mount=42.)),
            index=dict(elbowR=0,wristR=1,palmR=2),parent=[-1,0,1],surface=lambda:m,
            length={'elbowR':29.,'wristR':18.,'palmR':5.}.__getitem__,
            p=np.zeros((3,3)),rel=np.array([[0.,0.,0.],[18.,0.,0.],[5.,0.,0.]]))
        self.assertEqual(shortwing.feather_grip(model,'R'),3)
        np.testing.assert_array_equal(points,m['v'])
        np.testing.assert_allclose(m['weights'].sum(1),1.,atol=1.e-6)
        np.testing.assert_array_equal(m['weights'][[0,4,5]],q[[0,4,5]])
        ratio=(m['weights']*np.isin(m['joints'],[1,2])).sum(1)
        self.assertTrue(ratio[0]<ratio[1]<ratio[2]<ratio[3])
        self.assertAlmostEqual(float(ratio[3]),.6+.57*.4,places=5)
        model.aux['torso']={}
        self.assertEqual(shortwing.feather_grip(model,'R'),0)

    def test_wing_contact_requires_measured_fold_and_short_stock(self):
        lengths={'elbowR':28.,'wristR':17.,'palmR':5.5,'palmL':6.}
        model=SimpleNamespace(kind='biped',aux=dict(torso=dict(wing_mount=42.)),length=lengths.__getitem__)
        self.assertFalse(shortwing.stock_reachable(model,1,.588))
        self.assertTrue(shortwing.stock_reachable(model,1,.70))
        for g in (0,2,3,4):self.assertTrue(shortwing.stock_reachable(model,g,.588))
        for delta in (dict(kind='quadruped'),dict(aux=dict(torso=dict(case=42.))),
                      dict(aux=dict(torso=dict(wing_mount=42.),handFans=dict(R=True))),
                      dict(length=lambda name:19.)):
            other=SimpleNamespace(**{**vars(model),**delta})
            self.assertTrue(shortwing.stock_reachable(other,1,.588))
            self.assertFalse(shortwing.curved_tip(other))

    def pair(self,h=1.,right=True,notch=True,head=.126):
        rng=np.random.default_rng(52)
        def span(low,high,n=3000):
            return rng.uniform(low,high,(n,3))
        chest=span([-.21,-.226,.237],[.21,.226,.565],7000)
        crest=span([-.166,-.222,.54],[.166,.222,.698])
        beak=span([-.063,-head,.703],[.11,head,.88])
        left=span([-.036,.282 if notch else .224,.34],[.05,.394,.49])
        arrays=[chest,crest,beak,left]
        if right:arrays.append(left*[1.,-1.,1.])
        return np.vstack(arrays)*h

    def apply(self,h=1.,spec=None,shape_extra=None,**kw):
        shape={key:value*h for key,value in
               dict(width=.226,pit=.449,depth=.525,shoulder=.526).items()}
        shape.update(shape_extra or {})
        model=dict(rig='biped',original=BIRD)
        model.update(spec or {})
        shortwing.outline(model,self.pair(h=h,**kw),h,.3,shape)
        return shape

    def test_symmetric_gaps_and_narrow_crest_required(self):
        for h in (1.,139.):
            result=self.apply(h)
            self.assertAlmostEqual(result['breast']/h,.449)
            self.assertTrue(.591<result['shoulder']/h<.643)
            self.assertLess(result['socket'],result['seam'])
        for kw in (dict(right=False),dict(notch=False),dict(head=.216),
                   dict(spec=dict(rig='flier')),dict(spec=dict(landmarks={'wrist':[0.,0.,0.]})),
                   dict(spec=dict(original='A human with tiny wings')),
                   dict(shape_extra=dict(case=True)),dict(shape_extra=dict(hinges=True)),
                   dict(shape_extra=dict(width=.15)),dict(shape_extra=dict(depth=.72))):
            self.assertNotIn('breast',self.apply(**kw),kw)

    def test_raised_wings_use_the_notch_above_the_socket(self):
        def measure(h,side=True,join=True,actor=BIRD):
            rng=np.random.default_rng(22)
            def sample(low,high,count):
                return rng.uniform(low,high,(count,3))
            body=sample([-.245,-.294,.217],[.265,.294,.448],4400)
            chest=sample([-.247,-.207,.44],[.26,.207,.73],9300)
            wing=sample([-.06,.247 if join else .19,.594],[.044,.389,.687],3200)
            cloud=[body,chest,wing]
            if side:cloud.append(wing*[1.,-1.,1.])
            return shortwing.raised(dict(original=actor,rig='biped'),np.vstack(cloud)*h,h,.308)
        for h in (1.,178.):
            shape=measure(h)
            self.assertTrue(.23<shape['wing_mount']/h<.266)
            self.assertLess(shape['socket'],shape['seam'])
            self.assertLess(shape['pit'],shape['shoulder'])
            self.assertLess(shape['cap'],shape['collar'])
            self.assertNotIn('case',shape)
            rig=SimpleNamespace(size=[h,h,h],names=('pelvis','chest','waist','arm','leg'),
                                aux=dict(hipZ=.308*h,torso=shape))
            src=np.array([[0.,.133,.023],[0.,.1,.221],[0.,.341,.633]])
            w=np.tile([0.,0.,0.,0.,1.],(3,1))
            fixed=shortwing.belly(rig,src*h,w)
            np.testing.assert_allclose(fixed.sum(1),1.)
            np.testing.assert_array_equal(fixed[[0,2]],w[[0,2]])
            self.assertGreater(fixed[1,0],.7)
        for spec in (dict(side=False),dict(join=False),dict(actor='A wizard with a winged helmet.')):
            self.assertIsNone(measure(1.,**spec))

    def test_level_wings_need_matching_depth_changes_on_both_sides(self):
        def model(scale=1.,right=True,tip=.32,uniform=False,gap=False,wide=False,skew=0.,
                  subject=BIRD,manual=False):
            rng=np.random.default_rng(71)
            belly=rng.uniform([-.287,-.272,.22],[.287,.272,.39],(2800,3))
            # Occlusion is total in the front projection. The shallow band
            # at the outer end and the narrow head distinguish the wing.
            u=rng.uniform(.071,tip,(5200,))
            extent=.26 if uniform else .057+.204*np.clip((.230-u)/.097,0.,1.)
            wing=np.column_stack([rng.uniform(-1.,1.,len(u))*extent,u,rng.uniform(.514,.606,len(u))])
            if gap:wing=wing[(u<.18)|(u>.222)]
            crown=.237 if wide else .112
            head=rng.uniform([-.091,-crown,.691],[.184,crown,.79],(500,3))
            front=rng.uniform([.257,-.081,.469],[.29,.081,.55],(330,3))
            cloud=[belly,wing,head,front]
            if right:cloud.append(wing*[1.,-1.,1.]+[0,0,skew])
            spec=dict(rig='biped',original=subject)
            if manual:spec.update(landmarks={'palm':[1,2,3]})
            return shortwing.shelf(spec,np.vstack(cloud)*scale,scale,.308)
        for scale in (1.,150.,212.):
            out=model(scale=scale)
            self.assertIsNotNone(out)
            self.assertTrue(.13<out['socket']/scale<.195)
            self.assertTrue(.49<out['shoulder']/scale<.55)
            self.assertLess(out['pit'],out['shoulder'])
            self.assertLess(out['seam'],out['width'])
        for args in (dict(right=False),dict(tip=.27),dict(uniform=True),dict(gap=True),
                     dict(wide=True),dict(skew=.058),dict(manual=True),
                     dict(subject='A knight in a winged helmet'),dict(subject=BIRD+' Wearing gloves.')):
            self.assertIsNone(model(**args),args)

    def test_feather_an_influence_before_it_swaps_at_the_wing_seam(self):
        source=np.array([[.61,.21,.06,.0601,.0599,0.],
                         [.61,.21,.06,.0599,.0601,0.],
                         [.2,.2,.2,.2,.2,0.],
                         [.58,.2,.14,.08,0.,0.]])
        ordered=np.sort(source,axis=1)[:,::-1][:,:4]
        actual=shortwing.feather(source,ordered)
        np.testing.assert_array_equal(actual[2:],ordered[2:])
        np.testing.assert_array_equal(actual[:2,:2],ordered[:2,:2])
        self.assertLess(actual[:2,2:].max(),1.e-5)
        self.assertGreater(actual.sum(1).min(),.7)
        np.testing.assert_array_equal(actual,shortwing.feather(source[:,::-1],ordered))

    def test_taper_only_at_pelvis_and_tail(self):
        h=123.
        p=np.array([[.11,.118,.245],[-.199,.059,.116],
                    [0.,.318,.405],[.05,.12,.046],[.011,.181,.53]])
        w=np.zeros((len(p),5))
        w[:,4]=1.
        shape=self.apply(h=h)
        rig=SimpleNamespace(size=[h,h,h],names=('pelvis','chest','waist','arm','leg'),
                            aux=dict(hipZ=.30*h,torso=shape))
        fixed=shortwing.belly(rig,p*h,w)
        self.assertTrue(np.isfinite(fixed).all())
        self.assertGreaterEqual(fixed.min(),0.)
        np.testing.assert_allclose(fixed.sum(1),1.)
        self.assertTrue(np.all(fixed[:2,0]>.77))
        np.testing.assert_array_equal(fixed[2:],w[2:])
        shape.pop('breast')
        self.assertIs(shortwing.belly(rig,p*h,w),w)


class LowerBody(unittest.TestCase):
    @staticmethod
    def bird():
        rng=np.random.default_rng(7305)
        toes=rng.uniform([-.115,.04,.0],[.105,.125,.03],(350,3))
        shin=rng.uniform([-.035,.047,.063],[.036,.115,.125],(180,3))
        belly=rng.uniform([-.118,-.202,.144],[.161,.202,.195],(2500,3))
        side=np.vstack((toes,shin))
        return np.vstack((side,side*[1,-1,1],belly))

    def test_requires_two_shins_and_central_shelf(self):
        v=self.bird()
        self.assertTrue(.144<shortwing.underside(v)<.156)
        x,y,z=v.T
        for bad in (v[y>0],v[z<.13],v[z>.059],v[z<.024],
                    np.vstack((v,[.01,.001,.094])),np.vstack((v,[0.,0.,.021])),
                    v*[1.,1.,1.68],v*[2.7,1.,1.]):
            self.assertIsNone(shortwing.underside(bad))

    def test_no_knee_on_the_heels_no_toe_on_the_breast(self):
        names=['pelvis','waist','kneeR','kneeL','ankleR','ankleL','hipR','hipL','toeR','toeL','palmL']
        extra=np.array([[.1,.08,.001],[0.,-.08,.002],[0.,0.,.169],[.08,-.332,.291],[0.,0.,.5]])
        v=np.vstack((self.bird(),extra))
        w=np.zeros((len(v),len(names)))
        w[:,2:4]=np.c_[v[:,1]>=0,v[:,1]<0]
        w[-3:]=np.eye(len(names))[[8,10,0]]
        original=w.copy()
        out=shortwing.shins(names,v,w)
        np.testing.assert_array_equal(original,w)
        np.testing.assert_allclose(out.sum(1),1.)
        self.assertTrue(np.all(out>=0.))
        np.testing.assert_allclose(out[-5:-3],np.eye(len(names))[[4,5]])
        np.testing.assert_allclose(out[-3,:2],[.81,.19])
        np.testing.assert_array_equal(out[-2:],w[-2:])
        small=w[-5:]
        self.assertIs(shortwing.shins(names,extra,small),small)


if __name__=='__main__':
    unittest.main()
