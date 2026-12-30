"""Bilateral separation of shoulders, hands and wider rear appendages."""
from types import SimpleNamespace
import unittest

import numpy as np
import scipy.sparse as sp

import wing_arms


def branches(h=180.,*,paired=True,arms=True,behind=True,second=False,boots=False):
    """Synthetic tapered arms with broad upper and lower fans in a second plane."""
    clouds=[]
    faces=[]
    def sheet(x,y,z):
        n,m=x.shape
        k=sum(map(len,clouds))
        clouds.append(np.column_stack([q.ravel() for q in (x,y,z)]))
        a=np.arange(n*m).reshape(n,m)[:-1,:-1].ravel()+k
        faces.extend([np.column_stack(tri) for tri in ((a,a+1,a+m),(a+1,a+m,a+m+1))])
    d,w=np.meshgrid(np.linspace(0.,1.,42),np.linspace(-1.,1.,10))
    for s in (1,-1):
        if arms:
            sheet(.027+.012*w,s*(.10+.254*d),.78-.235*d+.025*w)
            if second:sheet(.116+.012*w,s*(.106+.254*d),.77-.225*d+.025*w)
        if paired or s==1:
            x=(-.091 if behind else .078)+.013*w
            sheet(x,s*(.11+.31*d),.87-.114*d+.076*w)
            sheet(x+.018,s*(.11+.34*d),.585-.345*d+.106*w)
        if boots:
            sheet(.03+.06*w,s*(.053+.024*w),.39*d)
            sheet(.022+.008*w,s*(.05+.11*d),.054+.1*d+.018*w)
    v=np.vstack(clouds)*h
    v=np.vstack([v,[0,0,0],[0,0,h]])
    return dict(v=v,f=np.vstack(faces))


def rig_for(mesh,h=180.):
    names=['pelvis','waist','chest','neck','head']+[name+k for k in 'RL' for name in
             ('clavicle','shoulder','elbow','wrist','palm','hip','knee','ankle','toe')]
    points={n:np.zeros(3) for n in names}
    points['head'][2]=h*.85
    points['pelvis'][2]=h*.42
    return SimpleNamespace(size=np.array([10,h,h]),names=names,p=points,v=mesh['v'],
        aux=dict(shoulderZ=.77*h,grip=[0.,0.]),surface=mesh,tip=lambda *args:None,
        manual={},sleeves=None)


class WingTests(unittest.TestCase):
    def test_hands_on_the_near_branches_at_several_scales(self):
        for h in (95.,171.,245.):
            rig=rig_for(branches(h),h)
            solution=wing_arms.install(rig)
            self.assertIsNotNone(solution)
            self.assertNotIn('sole_axis',rig.aux['separate_arms'])
            for k,sign in zip('RL',(1,-1)):
                cuff,hand=[rig.p[n+k]/h for n in ('wrist','palm')]
                self.assertTrue(.275<sign*hand[1]<.341)
                self.assertLess(sign*cuff[1],sign*hand[1])
                self.assertGreater(hand[0],0.)
                self.assertAlmostEqual(hand[2],.59,delta=.03)
        self.assertGreater(rig.p['chest'][0],0.)

    def test_no_automatic_override_on_ambiguous_or_special_rigs(self):
        for options in (dict(paired=False),dict(behind=False),dict(arms=False),dict(second=True)):
            rig=rig_for(branches(**options))
            self.assertIsNone(wing_arms.install(rig),options)
            self.assertNotIn('separate_arms',rig.aux)
        for overrides in (dict(manual={'head':[0,0,2]}),dict(sleeves={}),
                          dict(aux={'collar':{}}),dict(aux={'torso':{}}),dict(aux={'low_tail':True})):
            rig=rig_for(branches())
            vars(rig).update(overrides)
            self.assertIsNone(wing_arms.install(rig))

    def test_feathers_follow_chest_even_with_erroneous_initial_palm_weights(self):
        mesh=branches()
        # Split every triangle as at a UV boundary. Welding must restore each limb.
        cloud=mesh['v'][mesh['f']].reshape(-1,3)
        rig=rig_for(dict(v=cloud,f=np.arange(len(cloud)).reshape(-1,3)))
        rig.arm_plan=wing_arms.install(rig)
        sides,graph,_,_=rig.arm_plan
        p=np.unique(cloud.round(3),axis=0)
        self.assertEqual(len(p),graph.shape[0])
        w=np.zeros((len(p),len(rig.names)))
        for k,s in zip('RL',(1,-1)):w[s*p[:,1]>0,rig.names.index('palm'+k)]=1.
        A=sp.diags(1./np.maximum(graph.sum(axis=1).A1,1.e-10))@graph
        out=wing_arms.bind(rig,p,w,A)
        for k,side in zip('RL',sides):
            palm=rig.names.index('palm'+k)
            self.assertGreater(np.min(out[side.rear,rig.names.index('chest')]),.98)
            self.assertLess(np.max(out[side.rear,palm]),1.e-4)
            # The shoulder transition may share the chest. Require complete
            # ownership through the distal hand, away from that blend.
            tip=side.arm[abs(p[side.arm,1])>.25*rig.size[2]]
            self.assertGreater(np.min(out[tip,palm]),.999)
            self.assertGreater(np.mean(out[side.arm,palm]),.99)
        np.testing.assert_allclose(out.sum(axis=1),1.,atol=1.e-5)

    def test_ankle_decorations_do_not_move_knees(self):
        rig=rig_for(branches(boots=True))
        self.assertIsNotNone(wing_arms.install(rig))
        self.assertTrue(rig.aux['separate_arms']['sole_axis'])
        for k in 'RL':
            self.assertAlmostEqual(abs(rig.p['knee'+k][1])/180.,.053,delta=.001)
            self.assertTrue(.37<rig.p['hip'+k][2]/180.<.41)

    def test_contact_uses_surface_ownership_and_not_proximity_alone(self):
        names=['chest','palmL','palmR','wristL','wristR']
        rest=np.arange(15.).reshape(-1,3)*10.
        m=dict(joints=np.array([[0,1],[1,0],[2,0],[3,0],[4,0]]),
               weights=np.tile([.81,.19],(5,1)),v=rest+np.array([13.,0.,0.]))
        m['v'][0]=rest[1]  # chest point exactly on a palm pivot
        gaps=wing_arms.contact_distances(names,rest,m)
        self.assertEqual(gaps['palmL'],13.)
        self.assertFalse(wing_arms.supported(gaps,180.,refit=False))
        gaps['palmR']=3.
        self.assertTrue(wing_arms.supported(gaps,180.,refit=False))
        self.assertFalse(wing_arms.supported(gaps,180.,refit=True))
        gaps['palmL']=2.
        self.assertTrue(wing_arms.supported(gaps,180.,refit=True))
        del gaps['palmL']
        self.assertFalse(wing_arms.supported(gaps,180.,refit=True))


if __name__=='__main__':unittest.main()
