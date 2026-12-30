"""White-studio mask and on-foot fallback regressions. No player data."""
from pathlib import Path
import tempfile
import unittest

import cv2
import numpy as np

import pale_surface
import rider
import silhouette


def subject(shade=239):
    bg=np.full((320,280,3),255,np.uint8)
    def box(x,y,w,h,k):
        bg[y:y+h,x:x+w]=k
    head=(shade,shade,shade)
    box(90,112,100,126,(160,90,60))
    box(111,60,58,59,head)
    box(120,74,11,10,(22,30,15))
    box(146,74,11,10,(22,30,15))
    box(122,89,36,8,(34,140,200))
    box(94,225,29,68,(56,40,12))
    box(156,225,29,68,(56,40,12))
    box(110,145,65,78,head)
    box(33,116,65,17,(140,65,45))
    box(184,116,60,17,(140,65,45))
    return bg


def cut(a,t):
    with tempfile.TemporaryDirectory() as root:
        path=Path(root)/'test.png'
        dest=Path(root)/'candidate.png'
        path.with_suffix('.json').write_text('{"prompt":"round snowperson"}')
        if not cv2.imwrite(str(path),a):raise OSError()
        r=silhouette.cut(path,dest,t)
        image=cv2.imread(str(dest),-1)
        np.testing.assert_array_equal(image[:,:,:3],a)
        return r,image[:,:,3]>140


class PaleTests(unittest.TestCase):
    def test_wide_highlights_and_disconnected_eyes(self):
        for t in (23,39,61,81):
            r,mask=cut(subject(246),t)
            self.assertTrue(mask[61:102,114:165].all())
            self.assertTrue(mask[150:209,125:160].all())
            self.assertFalse(mask[246:289,135:150].any())
            self.assertGreater(r['pale_repair']['pixels'],6000)

    def test_arm_opening_and_gap(self):
        a=subject()
        a[132:198,33:47]=58
        a[181:198,42:105]=58
        a[280:302,30:255]=244
        a[270:294,99:120]=43
        a[270:294,158:182]=43
        r,mask=cut(a,61)
        self.assertTrue(mask[84,130])
        self.assertFalse(mask[137:172,50:85].any())
        self.assertFalse(mask[278:297,127:153].any())

    def test_shadow_at_base_is_excluded(self):
        a=subject(242)
        a[290:307,11:269]=240
        r,mask=cut(a,39)
        self.assertTrue(mask[80,132])
        self.assertFalse(mask[295:,:].any())

    def test_dark_sheet_and_uniform_subject(self):
        a=subject(165)
        r,m=cut(a,23)
        self.assertNotIn('pale_repair',r)
        d=np.linalg.norm(255.-a,axis=2)
        out,info=pale_surface.repair(d,np.array([210,210,210]),m.astype('u1'),61)
        self.assertIsNone(info)
        np.testing.assert_array_equal(out,m)

    def test_noisy_studio(self):
        a=subject()
        a[:5]=230
        d=np.linalg.norm(255.-a,axis=2)
        mask=(d>61).astype('u1')
        out,info=pale_surface.repair(d,np.array([255]*3),mask,61)
        self.assertIsNone(info)
        np.testing.assert_array_equal(out,mask)

    def test_single_fragment_not_proof(self):
        a=subject()
        d=np.linalg.norm(255.-a,axis=2)
        mask=np.zeros(d.shape,'u1')
        mask[75:82,121:130]=1
        with self.assertRaises(ValueError):pale_surface.repair(d,np.array([255]*3),mask,61)


class RideTests(unittest.TestCase):
    def test_preserve_the_subject(self):
        original='A white duck riding a lilac bicycle in a red coat'
        spec=dict(rig='biped',original=original,prompt='A white duck in a red coat. A lilac bicycle with black pedals.')
        changed=rider.alternative(spec)
        self.assertEqual(changed['original'],original)
        self.assertNotIn('pack',spec['prompt'])
        for word in ('white duck','red coat','folded lilac bicycle','wing tips','flat'):
            self.assertIn(word,changed['prompt'])
        self.assertNotIn('pedals',changed['prompt'])

    def test_walkers_and_explicit_arms(self):
        for text in ('A painter astride a mountain bike','A gull with hands riding on a bicycle'):
            proposed=rider.alternative(dict(prompt=text,original=text,rig='biped'))
            self.assertIn('folded',proposed['prompt'])
            self.assertNotIn('wing tips',proposed['prompt'])

    def test_engine_clear_of_legs(self):
        for kind in ('motorcycle','motorbike'):
            text=f'An orange cat in steel goggles riding a red {kind}'
            idea=rider.alternative(dict(prompt=f'An orange cat in steel goggles on a red {kind}.',original=text,rig='biped'))
            self.assertIn('miniature model of the red '+kind,idea['prompt'])
            self.assertIn('orange cat',idea['prompt'])
            self.assertNotIn('riding',idea['prompt'])
            self.assertEqual(idea['original'],text)
        self.assertIsNone(rider.alternative(dict(rig='biped',original='Cat with a motorcycle logo on a suit')))

    def test_keep_non_riders_unchanged(self):
        for text in ('A bicycle with feet','A red dog with a bicycle patch','A gull not riding a bike',
                     'A teacher sitting on a dirt bike','A student in a bike helmet','A bike riding a bike logo'):
            self.assertIsNone(rider.alternative(dict(rig='biped',prompt=text,original=text)))
        text='A duck on a bike'
        self.assertIsNone(rider.alternative(dict(rig='ray',prompt=text,original=text)))


if __name__=='__main__':unittest.main()
