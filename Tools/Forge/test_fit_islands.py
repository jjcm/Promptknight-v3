"""Synthetic fitted surfaces only. No GPU or player files."""
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch
import json
import tempfile
import unittest
import numpy as np

import fit_islands as islands
import fit_recovery as recovery


def figure(fused=False,clean=False):
    torso=['pelvis','waist','chest','head','kneeL','kneeR']
    names=torso+[p+s for p in ('shoulder','elbow','wrist','palm') for s in 'LR']
    index={name:i for i,name in enumerate(names)}
    vertices=[]
    faces=[]
    weights=[]
    sections={}
    def patch_surface(label,n,x,y,z,joint,second=None,fraction=0.):
        start=len(vertices)
        for i in range(n):
            vertices.append((x+(i%4)*.05,y+(i//4)*.004,z))
            w=np.zeros(len(names))
            w[index[joint]]=1.-fraction
            if second:w[index[second]]=fraction
            weights.append(w)
            if i>1:faces.append((start+i-2,start+i-1,start+i))
        sections[label]=np.arange(start,start+n)
    for i,name in enumerate(['pelvis','kneeL','kneeR']):
        patch_surface(name,400,0.,(-1)**i*2.,41.-i*8.,name)
        if i:faces.append((0,i*400,i*400+1))
    patch_surface('L',130,0.,-37.,45.,'palmL')
    patch_surface('R',130,0.,37.,45.,'palmR')
    patch_surface('hair',26,0.,8.,91.,'head','shoulderR',0. if clean else .29)
    patch_surface('belt',17,.0,-19.,43.,'waist','wristL',0. if clean else .58)
    # Connected through the trunk. The long edge does not give the palms
    # a continuous route to the buckle.
    faces.append((1,*sections['belt'][:2]))
    if fused:faces.append((0,*sections['L'][:2]))
    patch_surface('chain',14,0.,-20.,42.,'waist' if clean else 'wristL')
    patch_surface('ring',5,0.,-33.,45.,'palmL')
    # Duplicate UV vertex shares only its position with a real buckle vertex.
    copy=sections['belt'][0]
    vertices.append(vertices[copy])
    weights.append(weights[copy])
    rows=np.array(weights)
    joint=np.argsort(-rows,axis=1)[:,:4]
    m=dict(v=np.array(vertices),f=np.array(faces),joints=joint,
           weights=np.take_along_axis(rows,joint,axis=1).astype('f'))
    a=SimpleNamespace(kind='biped',h=100.,names=names,index=index,surface=lambda:m,
                      aux=dict(hipZ=41.,shoulderZ=70.,torso=dict(collar=81.)),
                      at=lambda name:np.array([0.,(-1 if name.endswith('L') else 1)*
                                               (37. if name.startswith('palm') else 18.),45.]))
    return a,sections


class Islands(unittest.TestCase):
    def test_clear_gap_and_collar(self):
        actor,labels=figure()
        before=recovery.dense(actor)
        self.assertTrue(islands.rebind(actor,before,recovery.assign))
        after=recovery.dense(actor)
        for name in ('pelvis','kneeL','kneeR','L','R','ring'):
            np.testing.assert_array_equal(after[labels[name]],before[labels[name]])
        for name in ('belt','chain'):
            self.assertLess(after[labels[name],actor.index['wristL']].max(),1e-5)
        np.testing.assert_allclose(after[labels['hair'],actor.index['head']],1.)
        np.testing.assert_array_equal(after[-1],after[labels['belt'][0]])
        np.testing.assert_allclose(after.sum(axis=1),1.,atol=1e-6)

    def test_ambiguous_bodies_and_clean_geometry(self):
        for options in ({'fused':True},{'clean':True}):
            a,_=figure(**options)
            before=recovery.dense(a)
            self.assertFalse(islands.rebind(a,before,recovery.assign))
            np.testing.assert_array_equal(before,recovery.dense(a))
        for feature in ('case','wing_mount','hinges','breast'):
            a,_=figure()
            a.aux['torso'][feature]=True
            self.assertFalse(islands.rebind(a,recovery.dense(a),recovery.assign))

    def test_worst_edge_and_phase_guards(self):
        for peak,baseline,transfer,expected in ((7.,38.,False,True),(13.,38.,False,False),
                                             (7.,6.,False,False),(7.,38.,True,False)):
            with self.subTest(peak=peak,baseline=baseline,transfer=transfer),tempfile.TemporaryDirectory() as tmp:
                folder=Path(tmp)
                a,_=figure()
                np.savez(folder/'surface.npz',**a.surface())
                (folder/'rig.json').write_text('{}')
                before=(folder/'surface.npz').read_bytes()
                def probe(key,dest,phase=0.):
                    record=dict(accepted=True,checks={},tests=[dict(max=peak if phase else 5.)])
                    (dest/'fitcheck.json').write_text(json.dumps(record))
                    return True
                base=dict(kind='biped',accepted=False,checks={'no widespread stretching':False},
                          tests=[dict(max=baseline)])
                with patch.object(recovery,'Actor',side_effect=lambda _:figure()[0]), \
                     patch.object(recovery,'relax',return_value=False):
                    result=recovery.correct('fixture',folder,base,probe,(),transfer=transfer)
                self.assertEqual(result['accepted'],expected)
                self.assertEqual((folder/'surface.npz').read_bytes()==before,not expected)
                if expected:self.assertEqual(result['recovery']['methods'],['tension','islands'])


if __name__=='__main__':unittest.main()
