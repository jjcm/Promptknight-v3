"""Synthetic, shareable tests for hidden knees, split sleeves and a closed hem."""
from pathlib import Path
from types import SimpleNamespace
import json, tempfile, unittest
from unittest.mock import patch
import numpy as np

import fit_recovery,hem_fit


def figure(h=167.):
    # Surface samples in fractions of body height, with paired seam rows.
    z=np.linspace(.058,.99,100)
    y=np.linspace(-.135,.135,79)
    v=np.array([[.045,p,q] for p in y for q in z])
    t=np.linspace(-.012,.012,32)
    joints={k:[0.,0.,u] for k,u in zip(('pelvis','waist','chest','neck','head'),(.401,.52,.65,.73,.8))}
    for side,s in [('R',1),('L',-1)]:
        for name,u,w in [('clavicle',.055,.69),('shoulder',.122,.69),('elbow',.22,.604),
                         ('wrist',.315,.56),('palm',.345,.54),('hip',.08,.401),('knee',.08,.23),
                         ('ankle',.084,.059),('toe',.081,.02)]:
            joints[name+side]=[.079 if name=='toe' else 0.,s*u,w]
        v=np.vstack([v,np.array(joints['toe'+side])+np.c_[t,t*.5,t*.35],
                     np.array(joints['palm'+side])+np.c_[t,t*.8,t]])
    v=np.vstack([v,v[:100]])*h
    j=np.zeros((len(v),4),dtype=np.int32)
    w=np.zeros_like(j,dtype='f')
    w[:,0]=1
    m=dict(v=v,joints=j,weights=w)
    return SimpleNamespace(kind='biped',h=h,meta={'spec':{'prompt':'A scholar in long blue robes.'}},
                           names=list(joints),index={k:i for i,k in enumerate(joints)},
                           surface=lambda:m,aux=dict(hipZ=.401*h,shoulderZ=.69*h,headZ=.75*h),
                           at=lambda name:np.array(joints[name])*h)


class TestContinuousHem(unittest.TestCase):
    def test_four_slots_every_scale_and_coincident_copies(self):
        reference=None
        for h in (88.,167.,251.):
            a=figure(h)
            m=a.surface()
            before=m['v'].copy()
            self.assertTrue(hem_fit.rebind(a))
            np.testing.assert_array_equal(m['v'],before)
            dense=fit_recovery.dense(a)
            np.testing.assert_allclose(dense,hem_fit.weights(a),atol=2.e-7)
            np.testing.assert_allclose(dense.sum(axis=1),1.,atol=2.e-7)
            np.testing.assert_array_equal(dense[:100],dense[-100:])
            self.assertTrue(np.all(dense>=0))
            center=(abs(before[:,1])<.001)&(abs(before[:,2]/h-.17)<.04)
            self.assertGreater(int(center.sum()),2)
            for s in 'LR':
                chain=[a.index[k+s] for k in ('hip','knee','ankle','toe')]
                np.testing.assert_allclose(dense[center][:,chain].sum(axis=1),.5,atol=2.e-7)
                self.assertTrue(np.all(dense[center,a.index['knee'+s]]>dense[center,a.index['hip'+s]]))
                for k in ('palm','toe'):
                    self.assertGreater(np.count_nonzero(dense[:,a.index[k+s]]>.19),9)
            if reference is not None:np.testing.assert_allclose(dense,reference,atol=2.e-7)
            reference=dense

    def test_measured_hem_and_free_hands_required(self):
        for case in ('open','no shoes','hand tucked','cape','wrong rig','ordinary','manual','broad'):
            with self.subTest(case=case):
                a=figure()
                xyz=a.surface()['v']
                if case=='open':xyz[abs(xyz[:,1])<.04*a.h,1]=.072*a.h
                if case=='no shoes':xyz[xyz[:,2]<.05*a.h,2]=.10*a.h
                if case=='hand tucked':xyz[xyz[:,1]>.30*a.h,1]=.08*a.h
                if case=='cape':xyz[0,0]=-.65*a.h
                if case=='wrong rig':a.kind='quadruped'
                if case=='ordinary':a.meta['spec']['prompt']='A scholar in a shirt and jeans.'
                if case=='manual':a.aux['torso']={}
                if case=='broad':a.aux['hipZ']=.55*a.h
                self.assertFalse(hem_fit.rebind(a))
                self.assertTrue(np.all(a.surface()['weights'][:,0]==1))

    def test_fifth_influence_is_rejected(self):
        a=figure()
        w=hem_fit.weights(a)
        w[0]=0.
        w[0,:5]=.2
        with patch.object(hem_fit,'weights',return_value=w):
            self.assertFalse(hem_fit.rebind(a))
        self.assertTrue(np.all(a.surface()['weights'][:,0]==1))

    def test_original_frozen_until_both_phases_pass(self):
        for mode in ('accepted','holdout','worst','transfer','not stretch'):
            with self.subTest(mode=mode),tempfile.TemporaryDirectory() as tmp:
                root=Path(tmp)
                a=figure()
                np.savez(root/'surface.npz',**a.surface())
                (root/'rig.json').write_text('{}')
                before=(root/'surface.npz').read_bytes()
                base=dict(accepted=False,checks={'seams' if mode=='not stretch' else 'no widespread stretching':False},
                          kind='biped',tests=[{'max':22.}])
                def probe(key,folder,*,phase=0.):
                    self.assertEqual((root/'surface.npz').read_bytes(),before)
                    ok=not (phase and mode=='holdout')
                    result=dict(accepted=ok,checks={'no widespread stretching':ok},
                                tests=[dict(max=16. if mode=='worst' else 5.)])
                    (folder/'fitcheck.json').write_text(json.dumps(result))
                    return ok
                with patch.object(fit_recovery,'Actor',return_value=a), \
                     patch.object(fit_recovery,'relax',return_value=False), \
                     patch.object(fit_recovery,'seam',return_value=False), \
                     patch('fit_islands.rebind',return_value=False), \
                     patch('compact_fit.rebind',return_value=False):
                    result=fit_recovery.correct('example',root,base,probe,[],transfer=mode=='transfer')
                self.assertEqual(mode=='accepted',result['accepted'])
                self.assertEqual(mode!='accepted',before==(root/'surface.npz').read_bytes())
                if mode=='accepted':self.assertEqual(result['recovery']['methods'][-1],'hem')


if __name__=='__main__':unittest.main()
