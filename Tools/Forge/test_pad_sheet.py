"""Conservative handling of a duplicated, neutral floor beneath a crawler."""
import unittest
import numpy as np
import pad_sheet


def specimen(*,count=6,thickness=.003,paint=222):
    vertices=[]
    triangles=[]
    for z,flip in [(0.,True),(thickness,False)]:
        start=len(vertices)
        for x in np.linspace(-.7,.7,14):
            for y in np.linspace(-.7,.7,14):vertices.append([x,y,z])
        for i in range(13):
            for j in range(13):
                k=start+14*i+j
                for f in [(k,k+14,k+15),(k,k+15,k+1)]:triangles.append(f[::-1] if flip else f)
    for k in range(count):
        x=.42*((k//2)-1)
        y=.32*(-1 if k%2 else 1)
        start=len(vertices)
        for z in (.003,.024,1.):
            for i in range(12):
                angle=2*np.pi*i/12
                vertices.append((x+.046*np.cos(angle),y+.046*np.sin(angle),z))
        for row in range(2):
            for i in range(12):
                a=start+12*row+i
                b=start+12*row+(i+1)%12
                triangles.extend([(a,b+12,b),(a,a+12,b+12)])
    return dict(v=np.array(vertices),f=np.array(triangles,dtype=np.int32),
                uv=np.full((len(vertices),2),.5),n=np.tile([0.,0.,1.],(len(vertices),1)),
                tex=np.full((8,8,3),paint,dtype='uint8'))


class Feet(unittest.TestCase):
    spec=dict(rig='crawler',mirror_legs=True,original='A scarlet crab',pairs=3)

    def test_new_caps_and_intact_original_leg_surfaces(self):
        m=specimen()
        upper=m['v'][m['v'][:,2]>.02].copy()
        report=pad_sheet.recover(m,self.spec)
        self.assertIsNotNone(report)
        self.assertEqual(report['sealed_rims'],6)
        self.assertAlmostEqual(m['v'][:,2].min(),.0082)
        self.assertTrue(pad_sheet.closed_below(m,1.))
        self.assertTrue(np.array_equal(upper,m['v'][m['v'][:,2]>.02]))
        self.assertLess(m['f'].max(),len(m['v']))
        self.assertGreaterEqual(m['f'].min(),0)
        self.assertEqual(len(m['uv']),len(m['v']))
        self.assertTrue(np.allclose(np.linalg.norm(m['n'],axis=1),1.))

    def test_preserve_when_in_doubt(self):
        cases=[({},dict(original='A crab on a white ceramic base')),
               ({},dict(original='A hermit crab with a wheel')),
               ({},dict(mirror_legs=False)),({},dict(rig='quadruped')),
               (dict(paint=52),{}),(dict(thickness=.00001),{}),
               (dict(count=5),{}),(dict(count=7),{})]
        for changes,spec in cases:
            m=specimen(**changes)
            original={k:v.copy() for k,v in m.items()}
            self.assertIsNone(pad_sheet.recover(m,dict(self.spec,**spec)))
            for k,value in original.items():np.testing.assert_array_equal(value,m[k])


if __name__=='__main__':unittest.main()
