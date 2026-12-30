"""An analytic two-legged carrier, two separate loads and no recorded player data."""
from contextlib import nullcontext
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import numpy as np
import rider_mount as mount


def carrier(h=180.,extra_foot=False,fused=False,mounted=False):
    verts=[]
    faces=[]
    def sheet(grid,mask):
        ii,jj=np.where(mask)
        names=np.full(mask.shape,-1)
        names[ii,jj]=len(verts)+np.arange(len(ii))
        verts.extend(grid[ii,jj])
        i,j=np.where(mask[:-1,:-1]&mask[:-1,1:]&mask[1:,:-1]&mask[1:,1:])
        faces.extend(np.c_[names[i,j],names[i,j+1],names[i+1,j]])
        faces.extend(np.c_[names[i+1,j],names[i,j+1],names[i+1,j+1]])

    y,z=np.meshgrid(np.linspace(-.34,.34,101),np.linspace(0.,1.,131))
    k=abs(y)
    x=.002+.46*k**2+.13*mount.ease(.085-z,0.,.062)
    # A broad tail and tapering crown extend beyond the carried load.
    x-=.288*np.exp(-((z-.298)/.033)**2-(y/.063)**2)
    x+=.139*mount.ease(z,.59,.695)
    body=(k<.146)&(z>.21)&((z<.637)|(k<.081))
    feet=(k>.067)&(k<.152)&(z<.298)
    wings=(k>(.094 if fused else .19))&(k<.339)&(z>.356)&(z<.545)
    shoulders=(k<.291)&(z>.521)&(z<.594)
    sheet(np.stack([x,y,z],axis=2),body|feet|wings|shoulders|((k<.04)&(z<.22)&extra_foot))
    nbody=len(verts)
    for side in (-1,1):
        y,z=np.meshgrid(np.linspace(.006,.16,38)*side,np.linspace(.577,.714,28))
        x=-.078-.147*(y/.16)**2-.017*((z-.65)/.073)**2+(.081 if mounted else 0.)
        sheet(np.stack([x,y,z],axis=2),np.ones_like(y,bool))
    n=len(verts)
    # Duplicate a chart over each type of surface.
    indices=np.r_[np.arange(n),np.arange(0,n,29)]
    verts=np.array(verts)[indices]*h
    mesh=dict(v=verts,f=np.array(faces),uv=np.ones((len(verts),2)),
              tex=np.array([1,5,6]),n=np.zeros_like(verts),tan=np.ones((len(verts),4)),
              weights=np.tile([1.,0.,0.,0.],(len(verts),1)).astype('f'),
              joints=np.zeros((len(verts),4),np.uint8))
    p={'pelvis':[0,0,.31],'waist':[.02,0,.445],'chest':[.052,0,.559],
       'neck':[0,0,.646],'head':[0,0,.69]}
    for side,s in [('R',1),('L',-1)]:
        for key,x,y,z in [('clavicle',.015,.05,.62),('shoulder',.015,.106,.618),
                           ('elbow',.023,.21,.5),('wrist',.035,.288,.451),
                           ('palm',.041,.319,.426),('hip',.002,.06,.31),('knee',.01,.095,.17),
                           ('ankle',.006,.11,.059),('toe',.122,.119,.022)]:
            p[key+side]=[x,s*y,z]
    p={key:np.array(value)*h for key,value in p.items()}
    r=SimpleNamespace(names=list(p),p=p,bind=np.stack(list(p.values())),surface=mesh,
                      size=np.ptp(verts,axis=0),aux=dict(hipZ=.31*h),h=h,
                      spec=dict(rig='biped',original='A stork riding a bicycle',prompt='A stork.'))
    return r,indices>=nbody,indices


class TestRearMount(unittest.TestCase):
    def test_one_rigid_translation_across_sizes_and_seams(self):
        for h in (94.,180.,246.):
            with self.subTest(h=h):
                r,prop,source=carrier(h)
                mesh=r.surface
                original={k:v.copy() for k,v in mesh.items()}
                rest=r.bind.copy()
                self.assertTrue(mount.attach(r))
                self.assertGreater(r.aux['rear_mount']['original_gap_cm'],.04*h)
                self.assertEqual(r.aux['rear_mount']['vertices'],prop.sum())
                for k in ('f','n','uv','tex','tan'):
                    np.testing.assert_array_equal(mesh[k],original[k])
                np.testing.assert_array_equal(mesh['v'][~prop],original['v'][~prop])
                delta=mesh['v'][prop]-original['v'][prop]
                self.assertLess(abs(delta-delta[0]).max(),1.e-7)
                for k in ('v','weights','joints'):
                    np.testing.assert_array_equal(mesh[k],mesh[k][source])
                self.assertTrue(np.all(mesh['joints'][prop,0]==r.names.index('chest')))
                self.assertTrue(np.all(mesh['weights'][prop,0]==1.))
                self.assertTrue(np.all(mesh['weights']>=0))
                np.testing.assert_allclose(mesh['weights'].sum(1),1.,atol=2.e-7)
                for j in ('toeR','toeL','palmR','palmL'):
                    self.assertGreater((mesh['weights'][mesh['joints']==r.names.index(j)]>.19).sum(),9)
                for j,name in enumerate(r.names):
                    if name in ('neck','head'):self.assertGreater(r.p[name][0],rest[j,0])
                    else:np.testing.assert_array_equal(r.p[name],rest[j])
                self.assertTrue(mount.check(r,mesh['v']))
                self.assertFalse(mount.attach(r))
                dislodged=mesh['v'].copy()
                dislodged[prop,0]-=.08*h
                self.assertFalse(mount.check(r,dislodged))

    def test_postprocess_can_never_turn_bad_indices_into_contacts(self):
        r,_,_=carrier()
        self.assertTrue(mount.attach(r))
        v=r.surface['v']
        pairs=r.aux['rear_mount']['pairs']
        for bad in (pairs[0],[[0,len(v)],pairs[1]],[[0,-1],pairs[1]],
                    [[.01,1.],pairs[1]]):
            r.aux['rear_mount']['pairs']=bad
            self.assertFalse(mount.check(r,v))

    def test_veto_keeps_original_bind_and_positions(self):
        for case in ('attached','third foot','fused','ordinary','custom','reference grip',
                     'propeller','short elbow','one boot','light','slots'):
            with self.subTest(case=case):
                r,prop,_=carrier(extra_foot=case=='third foot',fused=case=='fused',mounted=case=='attached')
                if case=='ordinary':r.spec.update(original='A long necked bird')
                if case=='custom':r.spec.update(landmarks={'elbowR':[1,2,3]})
                if case=='reference grip':r.aux['handFans']={}
                if case=='propeller':r.surface['v'][prop,2]+=.264*r.h
                if case=='short elbow':r.p['elbowR'][1]=.28*r.h
                if case=='one boot':r.p['ankleL'][:]=r.p['ankleR']
                if case=='light':r.surface['v'][prop,0]-=.226*r.h
                v=r.surface['v'].copy()
                b=r.bind.copy()
                with patch.object(mount,'weights',return_value=None) if case=='slots' else nullcontext():
                    self.assertFalse(mount.attach(r))
                    self.assertNotIn('rear_mount',r.aux)
                np.testing.assert_array_equal(r.surface['v'],v)
                np.testing.assert_array_equal(r.bind,b)
                self.assertTrue(np.all(r.surface['weights'][:,0]==1))


if __name__=='__main__':unittest.main()
