"""Offline checks for a transparent dome mistakenly rendered as opaque."""
import unittest
from types import SimpleNamespace
import cv2
import numpy as np
import trimesh
import visor
import visor_form


def plate():
    image=np.zeros((1024,1024,4),'u1')
    cv2.rectangle(image,(190,295),(834,974),(182,187,197,255),-1)
    cv2.circle(image,(512,172),124,(181,190,201,255),-1)
    cv2.ellipse(image,(512,177),(101,103),0,0,360,(53,51,47,255),-1)
    for x in (452,572):
        cv2.ellipse(image,(x,163),(17,13),0,0,360,(9,10,11,255),-1)
        cv2.circle(image,(x+2,159),4,(251,251,248,255),-1)
    cv2.ellipse(image,(512,197),(49,18),0,0,360,(221,155,61,255),-1)
    return image


def shield(count=2):
    # Include the suit so this is a head-sized part of a full body.
    body=trimesh.creation.icosphere(radius=29,subdivisions=4)
    body.apply_translation([0,0,98])
    pieces=[body]
    for i,(x,y,z) in enumerate([(0,0,154),(10,-10,156),(10,10,156)][:1+count]):
        shape=trimesh.creation.icosphere(radius=2.9 if i else 24,subdivisions=2 if i else 4)
        shape.apply_translation([x,y,z])
        pieces.append(shape)
    mesh=trimesh.util.concatenate(pieces)
    v=np.asarray(mesh.vertices)
    joints=np.zeros((len(v),4),'u1')
    weights=np.zeros_like(joints,dtype='f')
    weights[:,0]=1
    uv=np.full((len(v),2),.1)
    return dict(v=v,n=np.array(mesh.vertex_normals),f=np.array(mesh.faces),uv=uv,
                tex=np.full((32,32,3),14,'u1'),joints=joints,weights=weights,
                tan=np.tile([1.,0.,0.,1.],(len(v),1)))


class ClearDome(unittest.TestCase):
    def test_intent(self):
        key='An upright penguin with a clear bubble helmet.'
        def spec(text=key):
            return dict(original=text,prompt=text,rig='biped')
        self.assertTrue(visor.eligible(spec(),False))
        self.assertFalse(visor.eligible(spec(),True))
        self.assertFalse(visor.eligible(dict(spec(),rig='hover'),False))
        for desc in ('An astronaut with a penguin in a clear visor.',
                     'A penguin wearing an opaque bubble helmet.',
                     key+' A single golden eye.',key+' A helmet with red stripes.',
                     'A penguin with a gold and blue clear bubble helmet.'):
            self.assertFalse(visor.eligible(spec(desc),False),desc)

    def test_design(self):
        image=plate()
        d=visor.inspect_image(image,178)
        self.assertIsNotNone(d)
        self.assertAlmostEqual(np.ptp(d.eyes[:,0]),120,delta=2)
        self.assertIsNone(visor.inspect_image(image[:,:,:3],178))
        self.assertIsNone(visor.inspect_image(image[::3,::3],178))
        image[140:185,544:600]=(45,46,47,255)
        self.assertIsNone(visor.inspect_image(image,178))

    def test_geometry(self):
        d=visor.inspect_image(plate(),178)
        m=shield()
        alpha=np.full((32,32),76,'u1')
        s=visor.measure(m,alpha,178,d)
        self.assertIsNotNone(s)
        self.assertTrue(visor.safe_section(m,0,s))
        self.assertIsNone(visor.measure(shield(1),alpha,178,d))
        self.assertIsNone(visor.measure(m,np.full_like(alpha,255),178,d))
        self.assertFalse(visor.white_shell(m,s))
        m['tex'][:]=[201,204,202]
        self.assertTrue(visor.white_shell(m,s))
        self.assertIsNone(visor.measure(m,alpha,178,d))
        m['joints'][m['v'][:,2]>160,0]=1
        self.assertFalse(visor.safe_section(m,0,s))
        m['joints'][:]=0
        m['v'][-1,1]=55
        self.assertFalse(visor.safe_section(m,0,s))

    def test_atlas(self):
        m=shield()
        d=visor.inspect_image(plate(),178)
        s=visor.measure(m,np.full((32,32),76,'u1'),178,d)
        actor=SimpleNamespace(surface=lambda:m,index={'head':0})
        color=np.full((2048,2048,3),133,'u1')
        pbr=np.full((2048,2048,4),127,'u1')
        result,material=visor_form.build(d,s,actor,color,pbr)
        self.assertEqual(color.shape,result['tex'].shape)
        self.assertEqual(pbr.shape,material.shape)
        self.assertTrue(np.all(material[:1792]==127))
        self.assertTrue(np.all(result['tex'][:1792]==133))
        self.assertLess(result['f'].max(),len(result['v']))
        self.assertGreaterEqual(result['f'].min(),0)
        self.assertGreaterEqual(result['uv'].min(),0)
        self.assertLessEqual(result['uv'].max(),1)
        self.assertTrue(np.isfinite(result['n']).all())
        self.assertTrue(np.allclose(np.linalg.norm(result['n'],axis=1),1))
        self.assertTrue(np.allclose(result['weights'].sum(1),1))
        self.assertIsNone(visor.see_both(m,d,s))
        self.assertEqual(len(visor.see_both(result,d,s)),3)


if __name__=='__main__':
    unittest.main()
