"""Reference restoration is available only for the same measured skeleton."""
from pathlib import Path
from types import SimpleNamespace
import tempfile
import unittest

import numpy as np
import pose
import stock_reference


class Calibration(unittest.TestCase):
    def setUp(self):
        holder=tempfile.TemporaryDirectory()
        self.addCleanup(holder.cleanup)
        self.ref=Path(holder.name)
        self.a=self.make()
        for i in range(5):self.save(i)

    def make(self,kind='biped'):
        # A different shoulder height and span from the original camera replay.
        h=149.
        depth=h*.241
        pivot=.305*depth
        p=np.array([[0,0,55],[4,0,90],[pivot,20,95],[pivot,-20,95],[4,24,69.]])
        parent=np.array([-1,0,1,1,2])
        aux={'torso':dict(breast=83.)}
        return SimpleNamespace(index=dict(chest=1,shoulderR=2,shoulderL=3),
             parent=parent,p=p,rel=p-p[parent],aux=aux,meta=dict(aux=aux),kind=kind,h=h,
             length=dict(elbowR=27.,wristR=17.,palmR=6.).get)

    def save(self,index,*,dx=0.,angle=0.,shift=0.,other=None,scale=None,mirror=False):
        a=self.a
        # All five cameras deliberately place the body at different world
        # translations and rotations. The stock is constant relative to it.
        r=pose.rx(.07)@pose.rz((index+1)*.33)
        rot=np.tile(r,(len(a.p),1,1))
        pos=a.p@r.T+np.array([22.*index,-7.,19.])
        origin=pos[1]+r@np.array([.241*a.h+dx,.008*a.h+angle,(.034-.061*.27)*a.h])
        pos[-1,2]+=shift
        if mirror:rot[0,:,0]*=-1
        slot=pose.WEAPONS[index]+'.npz'
        np.savez(self.ref/slot,positions=pos[None],rotations=rot[None],prop=origin[None],
                 scale=[.83*50./71. if scale is None else scale],gun=index if other is None else other)

    def test_restore_without_changing_source(self):
        for previous in (None,24.7):
            a=self.make()
            original=a.aux
            if previous is not None:original['torso']['wing_mount']=previous
            self.assertEqual(stock_reference.recover(a,self.ref),'wing_mount')
            self.assertAlmostEqual(pose.forward_mount(a),.241*a.h)
            self.assertEqual(original['torso'].get('wing_mount'),previous)
            self.assertEqual(a.meta['aux'],a.aux)
            self.assertIsNone(stock_reference.recover(a,self.ref))

    def test_intact_shape_or_unrelated_body_stays_unchanged(self):
        for shape in ({},{'breast':81.,'wing_mount':.241*self.a.h},{'breast':81.,'case':42.,'close_hold':45.}):
            a=self.make()
            a.aux['torso']=shape
            self.assertIsNone(stock_reference.recover(a,self.ref))
            self.assertIs(a.aux['torso'],shape)
        self.assertIsNone(stock_reference.recover(self.make('radial'),self.ref))

    def test_refuse_lone_match_wrong_take_or_foreign_bind(self):
        for change in (dict(dx=1.4),dict(shift=.9),dict(other=1),dict(scale=.3),dict(dx=float('nan')),
                       dict(angle=.19),dict(mirror=True)):
            with self.subTest(change=change):
                self.save(4,**change)
                self.assertIsNone(stock_reference.recover(self.a,self.ref))
                self.assertIsNone(pose.forward_mount(self.a))
        f=self.ref/'sniper.npz'
        f.write_bytes(b'broken archive')
        self.assertIsNone(stock_reference.recover(self.a,self.ref))
        f.unlink()
        self.assertIsNone(stock_reference.recover(self.a,self.ref))

    def test_regular_mount_requires_existing_key_and_its_own_range(self):
        for i in range(5):self.save(i,dx=.122*self.a.h)
        for key in ('case','close_hold'):
            a=self.make()
            for invalid in (None,-1.,'37.2',float('inf'),True):
                a.aux['torso']={key:invalid}
                self.assertIsNone(stock_reference.recover(a,self.ref))
            a.aux['torso']={key:42.}
            self.assertEqual(stock_reference.recover(a,self.ref),key)
            self.assertAlmostEqual(pose.forward_mount(a),a.h*.363)
        for shape in (dict(breast=76.),dict(socket=37.),dict(case=49.,close_hold=47.)):
            a=self.make()
            a.aux['torso']=shape
            self.assertIsNone(stock_reference.recover(a,self.ref))

    def test_decline_nonwing_geometry_and_wrong_mount_class(self):
        for key in ('case','close_hold'):
            a=self.make()
            a.aux['torso']={key:42.}
            self.assertIsNone(stock_reference.recover(a,self.ref))
        self.a.index.pop('shoulderL')
        self.assertIsNone(stock_reference.recover(self.a,self.ref))

    def test_respect_the_existing_pivot(self):
        for i in range(5):self.save(i,dx=1.)
        self.assertIsNone(stock_reference.recover(self.a,self.ref))
        self.assertIsNone(pose.forward_mount(self.a))


if __name__=='__main__':unittest.main()
