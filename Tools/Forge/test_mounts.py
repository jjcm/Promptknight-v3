"""Tests for missed sockets on small generated sculptures."""
import unittest
import numpy as np
import mounts
import pare


def globe(center,radii,sides=12):
    # A watertight ellipsoid with two distinct poles.
    phi=np.arange(1,sides)*np.pi/sides
    theta=np.arange(sides)*2*np.pi/sides
    x,y=np.meshgrid(theta,phi)
    v=np.column_stack([(np.cos(x)*np.sin(y)).ravel(),
                       (np.sin(x)*np.sin(y)).ravel(),np.cos(y).ravel()])
    v=np.vstack(((0,0,1),v,(0,0,-1)))
    tri=[]
    for i in range(sides):
        for j in range(sides-1):
            a=1+j*sides+i
            b=1+j*sides+(i+1)%sides
            if j==0:tri.append([a,b,0])
            if j==sides-2:tri.append([b,a,len(v)-1])
            else:tri.extend(((a,b,b+sides),(b+sides,a+sides,a)))
    return v*radii+center,np.array(tri,dtype=np.int32)


def assemble(*items):
    vertices=[]
    faces=[]
    for v,f in items:
        faces.append(f+len(vertices))
        vertices.extend(v)
    n=len(vertices)
    return dict(v=np.array(vertices),n=np.tile([0.,0.,1.],(n,1)),uv=np.tile([.5,.5],(n,1)),
                f=np.concatenate(faces),tex=np.full((2,2,3),128,dtype=np.uint8),
                weights=np.tile([1.,0.,0.,0.],(n,1)),joints=np.tile([3,0,0,0],(n,1)).astype('u1'))


class MountTests(unittest.TestCase):
    def sculpture(self,fragments=True):
        parts=[globe([0,0,40],[56,44,40],60),globe([8,0,99],[8,9,8],20)]
        if fragments:
            parts.extend(globe(p,[1,1,1.15],5) for p in [(0,0,82),(0,0,85),(0,0,88),(2,0,91),(4,0,93)])
        m=assemble(*parts)
        m['joints'][m['v'][:,2]>80,0]=9
        return m

    def test_mounted_light(self):
        m=self.sculpture()
        before=m['tex']
        post=mounts.reinforce(m,dict(rig='crawler',original='Blue crab with a lamp on its shell'))
        self.assertIsNotNone(post)
        self.assertGreater(post['mounted'],280)
        self.assertTrue((m['joints'][:,0]==3).all())
        self.assertIs(before,m['tex'])
        for k in ('n','v','uv','joints','weights'):
            self.assertEqual(len(m['v']),len(m[k]))
            self.assertTrue(np.isfinite(m[k]).all())
        self.assertEqual(np.unique(m['f']).size,len(m['v']))
        tri=m['v'][m['f']]
        area=np.linalg.norm(np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]),axis=1)
        self.assertGreater(area.min(),0.)

    def test_leave_intentional_gaps(self):
        for text in ('an orb floating over its shell','a glowing light hovering over its back',
                     'lantern held between its claws','a sea star on its back'):
            m=self.sculpture()
            self.assertIsNone(mounts.reinforce(m,dict(rig='crawler',original=text)))
        self.assertIsNone(mounts.locate(self.sculpture(False)))

    def separate(self):
        core=globe([0,0,.45],[.63,.25,.32],52)
        links=[globe([0,s*y,z],size,12) for s in (-1,1) for y,z,size in (
            (.441,.417,[.045,.183,.071]),(.625,.263,[.041,.051,.157]),(.625,.051,[.04,.05,.047]))]
        feet=np.array([[[x,s*y,z] for s in (-1,1)] for x,y,z in (
            (.48,.13,.32),(0,.625,.02),(-.48,.13,.32))])
        return assemble(core,*links),feet,len(core[0])

    def test_whole_chains(self):
        m,feet,n=self.separate()
        cut=pare.loose_sockets(m['v'],m['f'],feet,1)
        self.assertIsNotNone(cut)
        mask,y=cut
        self.assertLess(y,.31)
        fixed=pare.remove_islands(m,mask)
        self.assertTrue(np.array_equal(m['v'][:n],fixed['v']))
        self.assertTrue(np.array_equal(m['uv'][:n],fixed['uv']))
        self.assertEqual(fixed['f'].max(),n-1)

    def test_no_shared_limbs(self):
        m,feet,n=self.separate()
        feet[2,0]=feet[1,0]
        self.assertIsNone(pare.loose_sockets(m['v'],m['f'],feet,1))
        mask=np.zeros(len(m['v']),bool)
        mask[0]=True
        with self.assertRaises(ValueError):pare.remove_islands(m,mask)


if __name__=='__main__':unittest.main()
