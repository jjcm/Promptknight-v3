"""A head with a partly open rear shell, plus intact and unreliable controls."""
from pathlib import Path
from types import SimpleNamespace
from tempfile import TemporaryDirectory
import json
import unittest

import numpy as np
import lining


def fixture(root,h=180.,gap=True):
    a=SimpleNamespace(names=['chest','head'],index={'chest':0,'head':1},h=h,folder=root,kind='biped',aux={})
    a.p=np.array([[0.,0.,.62],[0.,0.,.84]])*h
    a.at=lambda n:a.p[a.index[n]]
    y,z=np.mgrid[-.17:.17:105j,-.185:.14:105j]
    shape=y.shape
    y=y.ravel()
    z=z.ravel()
    v=np.c_[np.full_like(y,-.095),y,z]
    grid=lining.grid(shape)
    slit=(abs(y)<.005)&(z>-.13)&(z<.049)
    opening=(abs(abs(y)-.022)<.010)&(abs(z-.03)<.011)
    cut=(opening|slit)[grid].any(1) if gap else np.zeros(len(grid),bool)
    rear=lining.triangles(grid[~cut])
    front=lining.triangles(grid)+len(v)
    border=np.arange(len(v)).reshape(shape)
    side=[lining.triangles(np.c_[b[:-1],b[1:],b[:-1]+len(v),b[1:]+len(v)])
          for b in (border[0],border[-1],border[:,0],border[:,-1])]
    f=np.vstack([rear,front,*side]).astype('i4')
    v=np.vstack([v,v+[.215,0.,0.]])*h+a.at('head')
    uv=np.full((len(v),2),.5)
    m=dict(v=v.astype('f'),n=np.tile([1.,0.,0.],(len(v),1)),f=f,uv=uv,
           tex=np.full((128,128,3),45,'u1'),joints=np.zeros((len(v),4),'u1'),
           weights=np.zeros((len(v),4),'f'),tan=np.tile([0.,1.,0.,1.],(len(v),1)))
    m['weights'][:,0]=1.
    m['joints'][:,0]=np.tile(z>-.063,2)
    m['bind_vital']=m['joints'][:,0]*255
    a.m=m
    a.surface=lambda:a.m
    pose=SimpleNamespace(p=a.p.copy(),r=np.tile(np.eye(3),(2,1,1)))
    clips={i:{'poses':[pose]} for i in range(51)}
    sockets=a.folder/'sockets.npz'
    pts=np.array([[.11,-.022,.03],[.11,.022,.03]])*h
    np.savez(sockets,pts0=pts[:1],pts1=pts[1:],forward0=[1,0,0],forward1=[1,0,0])
    record=dict(type='animal',enabled=True,eyes=[dict(coverage=.99,rigid=.99)]*2)
    (a.folder/'socket.json').write_text(json.dumps(record))
    (a.folder/'undercoat.json').write_text(json.dumps(dict(stitch=dict(open_edges=22000,remaining=9000))))
    return a,clips


class Tests(unittest.TestCase):
    def setUp(self):
        tmp=TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root=Path(tmp.name)

    def test_through_hole_at_two_scales_keeps_original_indices_and_critical_weights(self):
        import influences
        for size in (106.,211.):
            a,clips=fixture(self.root,h=size)
            original=a.surface()
            byte=influences.quantize(a)
            data=lining.apply(a,self.root,clips)
            self.assertGreater(data['through_before'],1200)
            self.assertEqual(data['through_after'],0)
            self.assertEqual(data['frames'],51)
            self.assertEqual(data['front_views'],5)
            after=a.surface()
            for name,value in original.items():
                np.testing.assert_array_equal(after[name][:len(value)],value)
            updated=influences.quantize(a)
            np.testing.assert_array_equal(updated[:len(byte)],byte)
            np.testing.assert_array_equal(updated.sum(1),255)
            np.testing.assert_array_equal((updated*influences.face(a)).sum(1),after['bind_vital'])
            self.assertIsNone(lining.apply(a,self.root,clips))

    def test_intact_shell_even_with_eyes(self):
        a,clips=fixture(self.root,gap=False)
        self.assertIsNone(lining.apply(a,self.root,clips))

    def test_lateral_misaligned_or_unreliable_eyes(self):
        a,clips=fixture(self.root)
        reference=a.m
        info=json.loads((self.root/'socket.json').read_bytes())
        for key,value in [('type','human'),('enabled',False),('eyes',[dict(rigid=.72,coverage=.25)]*2)]:
            (self.root/'socket.json').write_text(json.dumps(dict(info,**{key:value})))
            self.assertIsNone(lining.apply(a,self.root,clips))
        (self.root/'socket.json').write_text(json.dumps(info))
        for side in ([1,0,0],[.1,1.,0.],[float('nan'),0.,0.]):
            np.savez(self.root/'sockets.npz',pts0=[[18,5,-5]],pts1=[[18,-5,-5]],
                     forward0=side,forward1=[1,0,0])
            self.assertIsNone(lining.apply(a,self.root,clips))
        self.assertIs(a.m,reference)

    def test_no_cover_over_front(self):
        a,clips=fixture(self.root)
        m=a.surface()
        bad=dict(m,v=m['v'].copy())
        bad['v'][:,0]+=.04*a.h
        self.assertFalse(lining.clear(a,m,bad,lining.ocular(a,self.root)))

    def test_invalid_pose_or_unsafe_motion_rolls_back(self):
        a,clips=fixture(self.root)
        original=a.surface()
        clips[50]['poses'][0].p[1,0]+=a.h*1.5
        self.assertIsNone(lining.apply(a,self.root,clips))
        clips[50]['poses'][0].p[1,0]=float('nan')
        self.assertIsNone(lining.apply(a,self.root,clips))
        self.assertIs(a.surface(),original)

    def test_skip_non_fur_and_partial_movies(self):
        a,clips=fixture(self.root)
        self.assertIsNone(lining.apply(a,self.root,{k:v for k,v in clips.items() if k}))
        (self.root/'visor.json').write_text('{}')
        self.assertIsNone(lining.apply(a,self.root,clips))
        (self.root/'visor.json').unlink()
        a.m['tex'][:]=[190,121,29]
        self.assertIsNone(lining.apply(a,self.root,clips))


if __name__=='__main__':
    unittest.main()
