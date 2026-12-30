"""Synthetic sleeves, no camera, downloaded meshes or model weights."""
from types import SimpleNamespace
import unittest
import numpy as np
from scipy.sparse import coo_matrix

import case_fit as fit


def silhouette():
    t,angle=np.mgrid[.32:.76:131j,0:2*np.pi:42j].reshape(2,-1)
    outside=np.c_[.076*np.cos(angle)+.097*(t<.48),.383+.08*np.sin(angle),t]
    return np.r_[outside,outside*[1,-1,1]]


def trace(*,detached=False,join=False):
    # Three close paths, with the left hand 1 mm from the body at 1 m
    # scale. Paths meet only at the top unless an extra bridge is added.
    def path(side,start,count):
        t=np.linspace(start,.665,count)
        return np.c_[np.zeros_like(t),np.full_like(t,side),t]
    v=np.vstack((path(-.271,.31,280),path(-.27,0.,1460),path(.327,.31,280)))
    v[280:1740,1]=np.linspace(-.27,.27,1460)
    src=np.arange(len(v)-1)
    src=src[(src!=279)&(src!=1739)]
    edges=[(279,1739)]
    if not detached:edges.append((1739,2019))
    if join:edges.append((20,610))
    edges=np.vstack((np.c_[src,src+1],edges))
    left,right=edges.T
    d=np.linalg.norm(v[left]-v[right],axis=1)
    net=coo_matrix((d,(left,right)),shape=(len(v),)*2)
    return v,(net+net.T).tocsr()


class Cabinet(unittest.TestCase):
    def test_sockets_require_two_similar_sleeves(self):
        points=silhouette()
        a=fit.measure(points,.27)
        self.assertEqual(a.shape,(4,3))
        self.assertLess(a[2,2],a[1,2])
        self.assertGreater(a[3,0],a[2,0])
        self.assertIsNone(fit.measure(points[points[:,1]>0],.27))
        points[points[:,1]>0,0]+=.028
        self.assertIsNone(fit.measure(points,.27))
        self.assertIsNone(fit.measure(points*.34,.27))

    def test_follow_the_mesh_across_a_narrow_open_gap(self):
        v,net=trace()
        gain=fit.sleeves(v,net,.265,.69)
        self.assertGreater(gain[1],.99)
        door=np.argmin(abs(v[280:1740,2]-v[1,2]))+280
        self.assertLess(gain[door],.01)
        self.assertGreater(gain[1740],.99)
        self.assertTrue(np.all((gain>=0)&(gain<=1)))
        for k in ('join','detached'):
            self.assertIsNone(fit.sleeves(*trace(**{k:True}),.265,.69))
        v[1740:,1]*=-1.
        self.assertIsNone(fit.sleeves(v,net,.265,.69))

    def test_splits_share_a_vertex_but_nearby_surfaces_do_not(self):
        m=dict(v=np.array([[0.,0.,0.],[1.,0.,0.],[0.,1.,0.],[0.,0.,0.],[0.,0.,.003]]),
               f=np.array([[0,1,2],[3,2,4]]))
        v,ids,net=fit.graph(m,100.)
        self.assertEqual(ids[0],ids[3])
        self.assertNotEqual(ids[0],ids[4])
        self.assertEqual(net.shape,(4,4))
        self.assertAlmostEqual(net[ids[0],ids[2]],.01)
        self.assertAlmostEqual(net[ids[0],ids[4]],.00003)

    def test_packed_arms_have_four_weights_and_closed_seams(self):
        from influences import quantize
        arm=fit.measure(silhouette(),.27)
        v,net=trace()
        ids=np.r_[np.arange(len(v)),0,1739,1740]
        gain=fit.sleeves(v,net,.265,.69)
        names=['pelvis','chest','head']+[k+s for s in 'RL' for k in
            ('shoulder','elbow','wrist','palm','hip','knee','ankle','toe')]
        rest={'knee':[0.,0.,.17],'ankle':[0.,0.,.06],'toe':[.127,0.,.024]}
        actor=SimpleNamespace(names=names,index={k:i for i,k in enumerate(names)},h=1.,
                              at=lambda b:rest[b[:-1]],aux={'hipZ':.3})
        joints,w=fit.paint(actor,arm,v,ids,net,gain)
        self.assertEqual(w.shape,(len(ids),4))
        self.assertFalse((w<0).any())
        np.testing.assert_allclose(w.sum(1),1.,atol=.0000002)
        actor.surface=lambda:dict(joints=joints,weights=w)
        packed=quantize(actor)
        np.testing.assert_array_equal(packed.sum(1),255)
        for mat in (joints,packed):np.testing.assert_array_equal(mat[-3:],mat[[0,1739,1740]])

    def test_never_revise_an_unrelated_rig(self):
        class Actor:
            kind='biped'
            spec={}
            h=1.
            def surface(self):raise AssertionError('must not read mesh')
            def length(self,k):return .1 if k.startswith('wrist') else .2
        a=Actor()
        cabinet={'case':.39,'width':.28}
        for t in ('rear_mount','drape','low_tail','centaur','claws','collar'):
            a.aux={'hipZ':.29,'torso':cabinet,t:True}
            self.assertIsNone(fit.propose(a))
        for t in ('back_gap','hanging','hinges','rear_center','wing_mount','elbow_turn'):
            a.aux={'hipZ':.29,'torso':dict(cabinet,**{t:True})}
            self.assertIsNone(fit.propose(a))
        a.aux={'hipZ':.29,'torso':cabinet}
        a.length=lambda k:.2
        self.assertIsNone(fit.propose(a))
        a.aux={'torso':{}}
        self.assertIsNone(fit.propose(a))


if __name__=='__main__':unittest.main()
