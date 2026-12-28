"""Drawing selection only. The actual reconstructed rig is independently checked."""
from pathlib import Path
import json
import os
import tempfile
import unittest
from unittest.mock import patch

import cv2
import numpy as np
import crawler_layout as layout


def double(half):
    mask=np.hstack([half,half[:,::-1]])
    return np.repeat(mask[:,:,None],4,axis=2)


def raised(width=16,second=True):
    half=np.zeros((340,220),'u1')
    cv2.rectangle(half,(193,19),(219,321),255,-1)
    cv2.line(half,(206,130),(120,65),255,15)
    cv2.line(half,(120,65),(23,139),255,width)
    if second:cv2.line(half,(126,149),(208,171),255,14)
    cv2.line(half,(209,251),(58,236),255,32)
    return double(half)


def crab(tips=3,extra=False):
    half=np.zeros((324,220),'u1')
    cv2.rectangle(half,(44,130),(219,162),255,-1)
    cv2.ellipse(half,(57,62),(36,40),0,0,360,255,-1)
    cv2.line(half,(63,62),(161,144),255,22)
    for i in range(tips):
        x=50+i*31
        cv2.line(half,(x,144),(x-6,292),255,10)
    full=double(half)
    if extra:cv2.line(full,(154,144),(154,292),(255,)*4,11)
    return full


def studio():
    # Connected wedges imitate a gray shadow under the abdomen and feet.
    # The white shirt sits in its own dark outline inside the subject.
    image=np.full((380,560,3),255,'u1')
    subject=np.zeros(image.shape[:2],'u1')
    shadow=subject.copy()
    cv2.ellipse(shadow,(280,261),(182,48),0,0,360,1,-1)
    shade=np.clip(166+(np.indices(shadow.shape)[0]-210)*.78,170,240).astype('u1')
    image[shadow>0]=shade[shadow>0,None]
    cv2.ellipse(subject,(280,155),(143,84),0,0,360,1,-1)
    for side in (1,-1):
        for k in (0,1,2):
            cv2.line(subject,(280+side*(76+k*29),166),
                     (280+side*(117+k*55),318-34*k),1,20)
    image[subject>0]=[37,20,203]
    cv2.rectangle(image,(246,124),(304,202),(235,235,235),-1)
    return image,shadow|subject,subject


class Selection(unittest.TestCase):
    def setUp(self):
        self.folder=Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.mantis=dict(id='demo',rig='crawler',pairs=2,
            original='A mantis with four walking legs and two raised forelegs')
        self.spec=dict(rig='crawler',pairs=3,original='Red crab with six walking legs')
        self.enterContext(patch.dict(os.environ,NIGHT_STUDY_FOREARMS='demo'))

    def order(self,spec,pictures):
        choices={}
        for i,picture in enumerate(pictures,1):
            self.assertTrue(cv2.imwrite(str(self.folder/(str(i)+'.png')),picture))
            choices[i]=dict(seed=i*5,rank=i-1,score=1.3*i)
        order=list(choices)
        first=order.copy()
        result=layout.rerank(spec,choices,order,self.folder)
        self.assertEqual(first,order)
        self.assertCountEqual(result,first)
        for i,row in choices.items():
            self.assertEqual((row['seed'],row['rank'],row['score']),(i*5,i-1,1.3*i))
        json.dumps(choices,allow_nan=False)
        return result

    def test_distal_width_requires_both_sides_and_pair(self):
        thin=raised(4)
        self.assertEqual(layout.describe(self.mantis,thin)['state'],'thin')
        self.assertEqual(self.order(self.mantis,[thin,raised()]),[2,1])
        self.assertEqual(self.order(self.mantis,[thin,raised(second=False)]),[1,2])
        one=raised()
        one[:,220:]=thin[:,220:]
        self.assertEqual(self.order(self.mantis,[thin,one]),[1,2])
        with patch.dict(os.environ,NIGHT_STUDY_FOREARMS='another'):
            self.assertEqual(self.order(self.mantis,[thin,raised()]),[1,2])

    def test_front_fan_only_when_raised(self):
        self.assertEqual(self.order(self.spec,[crab(4),crab()]),[2,1])
        self.assertEqual(self.order(self.spec,[crab(4),crab(extra=True)]),[1,2])
        self.assertEqual(self.order(self.spec,[crab(2),crab()]),[1,2])
        for text in ('crab without pincers','beetle with six legs','spider'):
            self.assertEqual(self.order(dict(self.spec,original=text),[crab(4),crab()]),[1,2])

    def test_ambiguous_and_empty_art(self):
        for image in (None,crab()[:,:,:3],crab().astype(float),crab()[:66],np.zeros_like(crab())):
            self.assertEqual(layout.describe(self.spec,image),{})
        self.assertEqual(layout.rerank(self.spec,{1:{},2:{}},[1,2],self.folder),[1,2])

    def test_remove_only_exterior_neutral_gradient(self):
        image,mask,subject=studio()
        old=image.copy()
        spec=dict(self.spec,original='A red crab in a navy suit with six walking legs')
        clean=layout.cut_shadow(image,mask,spec)
        np.testing.assert_array_equal(image,old)
        self.assertTrue(clean[164,280])
        self.assertLess(np.sum(clean&~subject),20)
        self.assertFalse(np.any(subject&~clean))
        self.assertFalse(np.array_equal(mask,clean))

    def test_reject_uncertain_cast_shadow(self):
        image,mask,subject=studio()
        spec=dict(self.spec,original='A red crab in a navy suit')
        for extra in (' on a platform',' with white shoes',' in a gray coat',' with chrome pincers'):
            np.testing.assert_array_equal(layout.cut_shadow(image,mask,
                dict(spec,original=spec['original']+extra)),mask)
        for other in (None,dict(spec,reference=True),dict(spec,rig='biped'),self.spec):
            np.testing.assert_array_equal(layout.cut_shadow(image,mask,other),mask)
        image[(mask&~subject)>0]=221
        np.testing.assert_array_equal(layout.cut_shadow(image,mask,spec),mask)

    def test_welded_shadow_crossing_the_legs(self):
        spec=dict(self.spec,original='A red crab in a navy suit')
        y,x=np.mgrid[0:1:26j,0:1:26j]
        points=np.stack([x,y,np.full_like(x,.2)],axis=2).reshape(-1,3)
        v=np.vstack([points,[0,0,0],[1,1,1]])
        i=np.arange(x.size).reshape(x.shape)[:-1,:-1].ravel()
        f=np.r_[np.stack([i,i+1,i+26],axis=1),np.stack([i+26,i+1,i+27],axis=1)]
        m=dict(v=v,f=f,uv=v[:,:2],tex=np.full((80,150,3),190,'u1'))
        saved=v.copy()
        self.assertEqual(layout.suspended_shadow(m,spec),
                         dict(height=.2,neutral=1.,area_over_height2=1.,triangles=1250))
        np.testing.assert_array_equal(v,saved)
        for other in (dict(spec,reference=True),self.spec,dict(spec,rig='biped'),
                      dict(spec,original=spec['original']+' on a platform')):
            self.assertIsNone(layout.suspended_shadow(m,other))
        for variant in (dict(f=f[:,::-1]),dict(v=v*[.13,1.,1.]),
                        dict(tex=np.full_like(m['tex'],[190,244,254])),
                        dict(uv=m['uv']+1.)):
            self.assertIsNone(layout.suspended_shadow(dict(m,**variant),spec))
        for z in (.002,.61):
            v[:-2,2]=z
            self.assertIsNone(layout.suspended_shadow(m,spec))


if __name__=='__main__':unittest.main()
