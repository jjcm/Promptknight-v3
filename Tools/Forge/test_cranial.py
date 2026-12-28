"""Synthetic skull coverage tests with no player assets or GPU dependency."""
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
import numpy as np
import cranial,faceview,recovery


class Cranial(unittest.TestCase):
    def test_turn(self):
        rng=np.random.default_rng(91)
        samples=rng.normal(size=(2000,3))
        samples/=np.linalg.norm(samples,axis=1,keepdims=True)
        samples*=np.array([19.,12.,13.])
        samples[:,1]=np.abs(samples[:,1])
        samples[:,0]+=np.maximum(-samples[:,2],0)*.78
        pivot=np.array([42.,0.,79.])
        actor=SimpleNamespace(index={'earL':0,'head':1,'earR':2},h=100.,at=lambda _:pivot-[0.,0.,14.])
        for yaw in (-67.,56.):
            theta=np.radians(yaw)
            rot=np.array([[np.cos(theta),np.sin(theta),0.],[-np.sin(theta),np.cos(theta),0.],[0.,0.,1.]])
            verts=np.vstack([samples,samples*[1.,-1.,1.]])@rot+pivot
            ids=np.where(verts[:,1]<-3,0,np.where(verts[:,1]>12,2,1))
            m=dict(v=verts,joints=ids[:,None])
            points,c,fitted=faceview.skull(actor,m,pivot,1.)
            self.assertAlmostEqual(fitted,yaw,delta=3.)
            self.assertIsNone(faceview.skull(actor,m,c,fitted))
            self.assertEqual(len(points),len(verts))

    def test_intentional_opening(self):
        orig=np.full((256,256),12.,"f")
        orig[96:120,79:113]=-np.inf
        self.assertEqual(cranial.deficit(orig,orig.copy(),50.),0)
        # A through-hole can be fully backed by another surface.
        bad=orig.copy()
        bad[103:121,145:171]=-6.
        self.assertGreater(cranial.deficit(orig,bad,50.),.0024)
        bad[103:121,145:171]=11.
        bad[:18,:]=-np.inf
        self.assertEqual(cranial.deficit(orig,bad,50.),0)

    def test_retry_requires_geometry(self):
        with TemporaryDirectory() as tree:
            root=Path(tree)
            recovery.save(root/'boxes.json',dict(type='animal',eyes=[]))
            recovery.save(root/'socket.json',dict(enabled=False))
            recovery.save(root/'done.json',dict(verified=False))
            self.assertFalse(recovery.missing(root,root))
            recovery.save(root/'skull.json',dict(severe=False))
            self.assertFalse(recovery.missing(root,root))
            recovery.save(root/'skull.json',dict(severe=True))
            self.assertTrue(recovery.missing(root,root))
            recovery.save(root/'done.json',dict(verified=True))
            self.assertFalse(recovery.missing(root,root))

    def test_same_pose_on_two_surfaces(self):
        import standing,pigment
        pad=np.array([[-.4,.18,0],[-.4,-.18,0],[.42,.155,0],[.46,-.205,0]])
        target=pad.copy()
        target[2:,1]+=.025
        stance=dict(shift=.025,source=pad.tolist(),target=target.tolist())
        # Two different samplings of the same legs must end up in the
        # same stance. UV duplicates keep the same position and normal.
        for count in (12,18):
            z,t=np.mgrid[0:.68:32j,0:2*np.pi:complex(0,count)]
            limb=np.column_stack([.049*np.cos(t).ravel(),.049*np.sin(t).ravel(),z.ravel()])
            initial=np.vstack([p+limb for p in pad])*100.
            vertices=np.vstack([initial,initial[:37]])
            m=dict(v=vertices.copy(),n=np.tile([1.,0.,0.],(len(vertices),1)))
            standing.replay(m,100.,stance)
            np.testing.assert_allclose(m['v'][:37],m['v'][-37:],atol=1.e-7)
            np.testing.assert_allclose(m['v'][vertices[:,2]>55],vertices[vertices[:,2]>55])
            np.testing.assert_allclose(np.linalg.norm(m['n'],axis=1),1.)
            feet=m['v'][:len(initial)].reshape(4,32,count,3)
            np.testing.assert_allclose(feet[:,0,:-1].mean(axis=1),target*100.,atol=.02)
        with TemporaryDirectory() as directory:
            root=Path(directory)
            a=SimpleNamespace(kind='quadruped',h=100.,folder=root,meta=dict(conversion=dict(stance=stance)))
            path=root/'material_pose.npy'
            np.save(path,vertices)
            recovery.save(root/'felt.json',dict(material_pose_sha256=pigment.sha(path)))
            np.testing.assert_array_equal(pigment.material_pose(a,m['v']),vertices)
            np.save(path,m['v'])
            with self.assertRaises(ValueError):pigment.material_pose(a,m['v'])
        with self.assertRaises(ValueError):standing.replay(m,100.,dict(stance,shift=.10))

    def test_off_center_concept(self):
        import animal_face
        # Full-body landscape with the head in the top left corner.
        rgba=np.full((500,900,4),255,'u1')
        rgba[::2,:,:3]=26
        pair=[[57,90,89,138],[127,95,161,140]]
        detection=dict(type="animal",eyes=pair[::-1])
        boxes=animal_face.source_boxes(rgba,detection)
        np.testing.assert_allclose(boxes[0],[51.3,45,80.1,69])
        for bad in [dict(detection,type="hidden"),dict(detection,type="human"),
                    dict(detection,eyes=pair[:1]),dict(detection,eyes=[pair[0],pair[0]]),
                    dict(detection,eyes=[pair[0],[127,95,120,140]]),
                    dict(detection,eyes=[pair[0],[127,np.nan,161,140]]),
                    dict(detection,eyes=[pair[0],[127,252,161,296]])]:
            with self.assertRaises(ValueError):animal_face.source_boxes(rgba,bad)
        blank=rgba.copy()
        blank[:,:,:3]=133
        with self.assertRaises(ValueError):animal_face.source_boxes(blank,detection)
        rgba[45:69,53:80,3]=0
        with self.assertRaises(ValueError):animal_face.source_boxes(rgba,detection)

    def test_lids_sample_the_coat(self):
        import ocular
        x=np.linspace(64.,192.,49)
        columns=np.c_[x,x*0+106,x*0+152]
        coat=np.full((256,256,3),[52,48,36],dtype='u1')
        original=ocular.band_color(coat,columns,'animal')
        np.testing.assert_array_equal(ocular.eyelid_fur(coat,columns,original),original)
        # Bright stripe above the upper half, dark fur around the eye.
        coat[:102,95:170]=[246,229,194]
        baseline=ocular.band_color(coat,columns,'animal')
        adjusted=ocular.eyelid_fur(coat,columns,baseline)
        self.assertGreater(np.max(baseline[:,0]),180.)
        self.assertLess(np.max(adjusted[:,0]),96.)
        self.assertLess(np.max(abs(adjusted[:,1]-original[:,1])),1.)

    def test_ear_anchoring(self):
        import animal_face
        actor=SimpleNamespace(names=['head','earL','earR','neck','paw'],
                              index=dict(head=0,earL=1,earR=2,neck=3,paw=4))
        eyes=np.array([[90,110],[190,110]],float)
        points=np.array([[90,110,10],[190,110,10],[100,110,-30],[300,110,10]])
        screen=np.repeat(points,16,axis=0)
        ids=np.tile([1,2,0,3],(64,1)).astype('u1')
        weights=np.tile([.80,.13,.05,.02],(64,1)).astype('f')
        bad=dict(joints=ids.copy(),weights=weights.copy())
        bad['joints'][:16,0]=4
        with self.assertRaises(ValueError):
            animal_face.anchor(actor,bad,screen,eyes,100.,.1,10.)
        mesh=dict(joints=ids.copy(),weights=weights.copy())
        self.assertEqual(animal_face.anchor(actor,mesh,screen,eyes,100.,.1,10.),32)
        self.assertTrue((mesh['joints'][:32,0]==0).all())
        np.testing.assert_allclose(mesh['weights'][:32,0],.98)
        np.testing.assert_allclose(mesh['weights'].sum(1),1.)
        np.testing.assert_array_equal(mesh['weights'][32:],weights[32:])
        np.testing.assert_array_equal(mesh['joints'][32:],ids[32:])

    def test_projection_ignores_hidden_layers(self):
        import animal_face
        from unittest.mock import patch
        import ctypes
        size=256
        def fake(used,samples,*_):
            # Two halves of the atlas see identical pixels but the second
            # is behind the visible surface and must retain its own color.
            uv=np.ctypeslib.as_array((ctypes.c_float*(size*size*3)).from_address(samples))
            coords=uv.reshape(size,size,3)
            coords[:,:,1],coords[:,:,0]=np.mgrid[:size,:size]
            coords[:,:,1]%=128
            coords[128:,:,2]=-31
            np.ctypeslib.as_array((ctypes.c_uint8*(size*size)).from_address(used))[:]=1
        mesh=dict(tex=np.full((size,size,3),60,'u1'),uv=np.zeros((3,2)),f=[[0,1,2]])
        drawing=np.full((size,size,4),255,'u1')
        eyes=np.array([[75,60],[169,60]],float)
        with patch.object(animal_face.studio,'raster',return_value=fake):
            animal_face.transfer(mesh,np.zeros((3,3)),np.zeros((size,size)),drawing,eyes,eyes,.1)
        self.assertTrue((mesh['tex'][60,[75,169]]==255).all())
        self.assertTrue((mesh['tex'][128:]==60).all())
        self.assertTrue((mesh['tex'][:,122]==60).all())

    def test_seam_gate(self):
        rig=dict(spec=dict(rig='quadruped'),names=['back','earR','head','earL'])
        self.assertFalse(recovery.eligible(dict(stitch=dict(affected=[900,1,33,5])),{},rig))
        self.assertTrue(recovery.eligible(dict(stitch=dict(affected=[1,42,31,6])),{},rig))


class LidTiming(unittest.TestCase):
    @staticmethod
    def pair(hz):
        x=np.arange(hz*2)/hz
        return np.interp(x,[0,.33,.421,.58,.673,.765,.962,1.073,2],
                         [0,0,1,1,.36,.98,.98,0,0])

    def test_paired_closures_keep_the_intermediate_opening(self):
        import readface
        for hz in (24,30,60,120,144):
            with self.subTest(hz=hz):
                data=self.pair(hz)
                out=readface.condense(data,hz)
                self.assertEqual(len(out),len(data))
                self.assertLess((out>.86).sum(),(data>.86).sum())
                self.assertLessEqual(np.max(abs(np.diff(out))),np.max(abs(np.diff(data)))+.001)
                # Two contacts stay separate with a partial opening, no
                # extra sampled pause and no fabricated open frame.
                for signal in (data,out):
                    contacts=np.flatnonzero(signal>.85)
                    dip=signal[contacts[0]:contacts[-1]+1]
                    self.assertLess(dip.min(),.48)
                    self.assertGreater(dip.min(),.30)
                    self.assertTrue(np.allclose(signal[:int(.31*hz)],0.))
                    self.assertTrue(np.allclose(signal[int(1.14*hz):],0.))
                gap=lambda v:v[np.flatnonzero(v>.85)[0]:np.flatnonzero(v>.85)[-1]+1]
                np.testing.assert_allclose(gap(data)[gap(data)<.83],gap(out)[gap(out)<.83])
                off=round(.66*hz)
                np.testing.assert_allclose(readface.condense(np.roll(data,-off),hz,True),
                                           np.roll(out,-off),atol=1e-9)

    def test_short_dropouts_are_not_second_blinks(self):
        import readface
        curve=np.r_[0.,.35,.68,np.ones(18),.61,.29,0.]
        for value in (.39,.77):
            noisy=curve.copy()
            noisy[10]=value
            self.assertIsNone(readface.paired_holds(noisy,0,len(noisy)-1,60.,.86))
        partial=self.pair(60)*.52
        np.testing.assert_array_equal(readface.condense(partial,60.),partial)

    def test_pair_from_24fps_preserves_gaze(self):
        import readface
        t=np.arange(48)/24.
        curve=np.stack([self.pair(24),np.cos(2*t)*.08,np.sin(3*t)*.04],axis=1)
        sample=readface.sample_take(curve)
        plain=readface.sample_take(curve*[0.,1.,1.])
        np.testing.assert_array_equal(plain[:,1:],sample[:,1:])
        self.assertLess(np.max(abs(np.diff(sample[:,0]))),.4)
        self.assertTrue(np.isfinite(sample).all())


if __name__=='__main__':
    unittest.main()
