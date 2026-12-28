"""Synthetic boots with and without a shared reconstruction artifact."""
import unittest
import numpy as np

import groundprint


def boots(connected=True,offset=0,closed=False):
    # Six edges per side of each shoe. Independent corners as at UV seams.
    points=[]
    def face(a,b,c):
        points.extend([a,b,c])
    def quad(a,b,c,d):
        face(a,b,c)
        face(c,d,a)
    for k in (-1,1):
        ring=np.array([(0,6),(3,6),(6,6),(6,9),(6,12),(3,12),(0,12),(0,9)])*[1,k]
        for i,(a,b) in enumerate(zip(ring,np.roll(ring,-1,axis=0))):
            for z,w in zip(range(36),range(1,37)):
                quad([*a,z],[*b,z],[*b,w],[*a,w])
            if closed or connected:face([*a,0],[*b,0],[3,9*k,0])
    if connected:
        for i in range(-6,6):
            for a,b in [(0,3),(3,6)]:
                quad([a,i,0],[b,i,0],[b,i+1,0],[a,i+1,0])
    # Extra distant geometry. The test sheet must be a minor fraction.
    for j in range(62):
        face([1,j,65],[0,j,83],[1,j,100])
    v=np.array(points,'f4')
    v[:,2]+=offset
    u=np.tile([.51,.86],(len(v),1)).astype('f4')
    u[v[:,2]<=offset,0]=.12
    weights=np.zeros((len(v),4),'f4')
    weights[:,0]=1.
    joints=np.zeros((len(v),4),'i4')
    joints[:,0]=np.where(v[:,1]<0,7,9)
    return dict(v=v,f=np.arange(len(v),dtype='i4').reshape(-1,3),n=np.zeros_like(v),uv=u,
                joints=joints,weights=weights,tan=np.zeros((len(v),4),'f4'))


class Surface(unittest.TestCase):
    def test_joined(self):
        for z in (-55.,0.,30.):
            mesh=boots(offset=z)
            result=groundprint.separate(mesh)
            self.assertEqual(result['removed_faces'],64)
            self.assertEqual(result['sealed_edges'],16)
            self.assertEqual(result['soles'],2)
            v=mesh['v']
            feet=v[:,2]<=z
            self.assertTrue(np.all(abs(v[feet,1])>=6))
            np.testing.assert_array_equal(mesh['joints'][feet,0],np.where(v[feet,1]<0,7,9))
            np.testing.assert_allclose(mesh['weights'].sum(axis=1),1.)
            f=mesh['f']
            self.assertLess(f.max(),len(v))
            caps=f[-16:]
            a,b,c=np.moveaxis(v[caps],1,0)
            # Oriented Unreal space reverses triangle winding from glTF.
            self.assertTrue(np.all(np.cross(b-a,c-a)[:,2]>0))
            self.assertTrue(np.all(mesh['n'][caps][:,:,2]==-1))
            self.assertTrue(np.all(mesh['uv'][caps][:,:,0]>.4))
            self.assertIsNone(groundprint.separate(mesh))

    def test_open_and_closed_shoes(self):
        for closed in (False,True):
            data=boots(False,closed=closed)
            before={k:a.copy() for k,a in data.items()}
            self.assertIsNone(groundprint.separate(data))
            for k,a in before.items():np.testing.assert_array_equal(data[k],a)

    def test_vertical_fabric(self):
        mesh=boots()
        mesh['v'][abs(mesh['v'][:,1])<6,2]=.7
        self.assertIsNone(groundprint.separate(mesh))

    def test_fan_rejects_hole(self):
        def fan(xy):
            p=np.column_stack([xy,np.zeros(len(xy))])
            s=np.arange(len(p))
            return groundprint.close(p,s,np.stack([s,np.roll(s,-1)],axis=1))
        self.assertFalse(fan([[0,0],[4,0],[4,4],[3,4],[3,1],[1,1],[1,4],[0,4]]))
        ring=fan([[0,0],[6,0],[6,1],[1,1],[1,6],[0,6]])
        self.assertEqual(len(ring),1)
        self.assertTrue(np.all((ring[0][1][:2]>0)&(ring[0][1][:2]<1)))


if __name__=='__main__':unittest.main()
