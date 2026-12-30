"""CPU integration tests for the studio. No production images, model loads or network."""
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from contextlib import nullcontext
from types import SimpleNamespace
from unittest.mock import Mock, patch

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent))
import artist
import detached


def subject(split=False):
    # A synthetic rig reference in the same framing as the character studies.
    plate = Image.new('RGB', (240, 240), 'white')
    pen = ImageDraw.Draw(plate)
    pen.ellipse((32, 103, 211, 213), fill='#7563b0')
    pen.rectangle((61, 26, 177, 85 if split else 108), fill='#d77633')
    return plate


def read(name):
    return json.loads(Path(name).read_bytes())


class Study(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.addCleanup(os.chdir, os.getcwd())
        os.chdir(temp.name)
        self.request = {'id': 'p'+'d'*32, 'rig': 'auto', 'prompt': 'A purple-orange flying bottle'}
        self.spec = dict(rig='hover', name='Bottle', prompt=self.request['prompt'],
                         original=self.request['prompt'], seed=141)
        Path('request.json').write_text(json.dumps(self.request))
        self.pipe = Mock(side_effect=[[subject(True)], [subject()], [subject(True)]])
        self.agent = Mock()
        self.agent.expand.return_value = 'A single purple bottle'
        self.image = None

        def cast(agent, job, image):
            self.assertEqual(job, self.request)
            self.image = image
            return self.spec

        # The synthetic pipe consumes no real tensors or GPU preset. Keep
        # this suite runnable in the same CPU environment as the cutouts.
        preset = SimpleNamespace(num_steps=12, mu=0., std=1., alpha=1.)
        self.enterContext(patch.dict(sys.modules, {
            'ideogram4': SimpleNamespace(PRESETS_4_6={'V4_6_TURBO_12': preset}),
            'torch': SimpleNamespace(inference_mode=nullcontext),
        }))
        self.loader = self.enterContext(patch.object(artist,'local_artist',
            return_value=(self.pipe,self.agent,lambda w,h:(w,h))))
        self.enterContext(patch.object(artist.brief, 'choose', side_effect=cast))
        self.rank = self.enterContext(patch.object(artist.brief, 'ask', return_value={'order': [1,2,3]}))

    def guide(self):
        import hashlib
        self.enterContext(patch.dict(os.environ,dict(NIGHT_FREE_WORKER='1')))
        art=subject().convert('RGBA')
        art.putpixel((0,0),(0,0,0,0))
        Path('Repair').mkdir()
        path=Path('Repair/guide.png')
        art.save(path)
        data=dict(id=self.request['id'],prompt=hashlib.sha256(self.request['prompt'].encode()).hexdigest(),
                  sha=hashlib.sha256(path.read_bytes()).hexdigest())
        path.with_suffix('.json').write_text(json.dumps(data))
        return path

    def test_retry_uses_drawing_for_anatomy_render_and_comparison(self):
        self.guide()
        self.pipe.side_effect=[[subject()]]*3
        artist.main()
        self.assertIsNotNone(self.image)
        self.assertTrue(read('choices.json')['guided_retry'])
        self.assertTrue(all(x.kwargs['reference_images'][0]==[self.image] for x in self.pipe.call_args_list))
        self.assertEqual(self.agent.expand.call_args.kwargs['reference_images'],[self.image])
        self.assertEqual(len([x for x in self.rank.call_args.args[2] if x['type']=='image']),4)
        self.assertEqual(self.pipe.call_count,3)
        self.assertFalse(Path('reference.jpg').exists())

    def test_broken_pose_can_relax_one_seed_without_more_pictures(self):
        self.guide()
        self.pipe.side_effect=[[subject(True)], [subject(True)], [subject()]]
        artist.main()
        self.assertIsNotNone(self.image)
        self.assertEqual([len(x.kwargs['reference_images'][0]) for x in self.pipe.call_args_list],[1,1,0])
        self.assertEqual(read('choices.json')['order'],[3])

    def test_guide_cannot_override_upload_or_cross_requests(self):
        path=self.guide()
        self.assertIsNone(artist.retry_reference(dict(self.request,prompt="Other")))
        self.assertIsNone(artist.retry_reference(dict(self.request,id='other')))
        with patch.dict(os.environ,dict(NIGHT_FREE_WORKER="0")):
            self.assertIsNone(artist.retry_reference(self.request))
        Image.new('RGB',(320,320),'white').save('reference.jpg')
        self.assertIsNone(artist.retry_reference(self.request))
        Path('reference.jpg').unlink()
        path.write_bytes(path.read_bytes()+b'changed')
        self.assertIsNone(artist.retry_reference(self.request))
        path.unlink()
        path.symlink_to('guide.json')
        self.assertIsNone(artist.retry_reference(self.request))

    def test_choose_whole_and_reuse_complete_sketches(self):
        artist.main()
        self.assertIsNone(self.image)
        self.assertEqual(read('choices.json')['order'], [2])
        self.assertEqual(sorted(read('Plates/omissions.json')['regions']), ['1','3'])
        self.assertEqual(self.pipe.call_count, 3)
        self.rank.assert_not_called()
        self.assertEqual(read('Plates/2.json')['seed'], 143)
        self.assertIn('plate_3', read('Plates/clock.json')['seconds'])
        Path('choices.json').unlink()
        artist.main()
        self.assertEqual(self.pipe.call_count, 3)
        self.assertEqual(self.agent.expand.call_count, 1)
        self.assertEqual(read('choices.json')['order'], [2])

    def test_minimum_white_margin_rescues_complete_plate_only(self):
        art=subject()
        ImageDraw.Draw(art).rectangle((80,1,112,55),fill='#d77633')
        self.pipe.side_effect=[[art]]*3
        artist.main()
        choices=read("choices.json")
        self.assertEqual(len(choices['order']),3)
        pad=choices['plates']['1']['studio_padding']
        self.assertGreaterEqual(pad,8)
        with Image.open('Concepts/1.png') as im:
            # No resampling or synthetic anatomy.
            self.assertEqual(im.size,(240+pad*2,240+pad*2))
            self.assertEqual(im.getpixel((pad+91,pad+1))[:3],art.getpixel((91,1)))

    def test_actual_crop_widens_next_view_but_never_adds_missing_parts(self):
        cut=subject()
        ImageDraw.Draw(cut).rectangle((80,0,112,55),fill='#d77633')
        self.pipe.side_effect=[[cut]]*5
        with self.assertRaisesRegex(ValueError,'complete silhouette'):
            artist.main()
        self.assertFalse(Path("choices.json").exists())
        self.assertEqual(read("Plates/rejected.json")['reasons'],['frame_cut']*5)
        self.assertNotIn('Pull the camera',read('Plates/1.json')['caption'])
        self.assertIn('Pull the camera',read('Plates/3.json')['caption'])

    def test_new_view_uses_different_seeds_and_retains_resume_receipts(self):
        self.pipe.side_effect=[[subject()]]*2
        with patch.dict(os.environ,{'NIGHT_FIT_VIEW':'wider_view'}):
            artist.main()
            self.assertNotEqual(read('Plates/1.json')['seed'],142)
            self.assertIn('Pull the camera',read('Plates/1.json')['caption'])
            Path('choices.json').unlink()
            artist.main()
        self.assertEqual(self.pipe.call_count,2)

    def test_small_upload_keeps_aspect_and_all_four_edges(self):
        # This thumbnail used to become 128 x 160 in the model.
        src=Image.new('RGB',(159,181),'white')
        pen=ImageDraw.Draw(src)
        pen.rectangle((0,0,158,180),outline='red',width=4)
        src.save('reference.jpg',format='JPEG')
        before=Path('reference.jpg').read_bytes()
        artist.main()
        self.assertEqual(Path('reference.jpg').read_bytes(),before)
        self.assertEqual(self.image.size,(256,320))
        self.assertEqual(self.image.getpixel((4,0)),(236,236,236))
        for x,y in [(0,14),(255,14),(0,304),(255,304)]:
            self.assertGreater(self.image.getpixel((x,y))[0]-self.image.getpixel((x,y))[1],160)
        self.assertEqual(self.pipe.call_args.kwargs['reference_images'],[[self.image]])

    def test_narrow_and_extreme_full_resolution_uploads(self):
        for w,h in [(1,1024),(1024,4),(32,32),(239,87),(255,1023),(256,257),
                    (159,181),(600,1000),(1024,1024),(256,768)]:
            raw=Image.new('RGB',(w,h),'orange')
            clean=artist.prepare_reference(raw)
            self.assertEqual(clean.mode,'RGB')
            self.assertTrue(all(256<=side<=1024 and side%32==0 for side in clean.size))
            self.assertLessEqual(max(clean.size),6*min(clean.size))
            self.assertEqual(clean.tobytes(),artist.prepare_reference(clean).tobytes())
            if min(w,h)>=256 and not (w%32 or h%32):
                self.assertEqual(clean.size,(w,h))
                self.assertEqual(clean.tobytes(),raw.tobytes())
            self.assertEqual((w,h),raw.size)
        with self.assertRaisesRegex(ValueError,'Unnormalized'):
            artist.prepare_reference(Image.new('RGB',(1025,1024)))

    def test_reference_and_missing_receipt(self):
        subject().save('reference.jpg', format='JPEG')
        artist.main()
        self.assertEqual(self.image.size, (256,256))
        self.assertEqual(self.pipe.call_args.kwargs['reference_images'], [[self.image]])
        self.assertEqual(self.agent.expand.call_args.kwargs['reference_images'], [self.image])
        self.assertEqual(read('choices.json')['order'], [2])
        # Simulate power loss after PNG rename but before the plate receipt.
        Path('choices.json').unlink()
        Path('Plates/1.json').unlink()
        self.pipe.side_effect = [[subject()]]
        artist.main()
        self.assertEqual(self.pipe.call_count, 4)
        self.assertEqual(self.pipe.call_args.kwargs['seed'], 142)
        self.assertEqual(set(read('choices.json')['order']), {1,2})
        self.assertEqual(self.rank.call_count, 1)

    def test_rank_the_cutout_and_keep_the_first_ride(self):
        # Matching white regions merge with a studio background on the
        # original plate. Show the judge what reached the sculpture.
        self.spec.update(rig='biped',prompt='A yellow duck. A blue bike.',original='A yellow duck on a blue bike')
        art=subject()
        pen=ImageDraw.Draw(art)
        pen.rectangle((34,175,211,215), fill='white')
        for x in (60,135):pen.rectangle((x,150,x+38,224), fill='#dec193')
        self.pipe.side_effect=[[art] for _ in range(3)]
        artist.main()
        self.assertNotIn('compact folded',read('Plates/1.json')['prompt'])
        for i in (2,3):self.assertIn('folded blue bike',read(f'Plates/{i}.json')['prompt'])
        actual=artist.visible_plate(2,256)
        self.assertEqual(actual.getpixel((1,1)),(230,230,226))
        self.assertEqual(actual.getpixel((120,138)),art.getpixel((120,138)))
        self.assertEqual(self.pipe.call_count,3)

    def test_unfinished_png_has_no_receipt(self):
        with patch.object(Image.Image, 'save', side_effect=OSError('interrupted')):
            with self.assertRaises(OSError):
                artist.main()
        self.assertFalse(Path('Plates/1.json').exists())
        self.assertFalse(Path('Plates/1.png').exists())
        self.assertFalse(list(Path('Plates').glob('*.part')))

    def test_no_usable_body(self):
        self.pipe.side_effect = [[subject(True)] for _ in range(3)]
        with self.assertRaisesRegex(ValueError, 'complete silhouette'):
            artist.main()
        self.assertFalse(Path('choices.json').exists())
        self.assertEqual(self.pipe.call_count, 3)

    def test_optional_accessory_and_floor(self):
        data = np.array([[0,0,250,250, 41000], [25, 28, 180,147, 13000],
                         [25,220,180,15,1900], [64,84,64,55,2000]])
        self.assertIsNone(detached.from_components(data, 1, 62500))
        data[3, :4] = [85, 192, 57, 45]
        missing = detached.from_components(data, 1, 62500)
        self.assertTrue(missing)
        self.assertEqual(list(detached.eligible({1: dict(detached=missing)})), [1])
        self.assertEqual(list(detached.eligible({1: dict(detached=missing), 2:{}})), [2])


if __name__ == "__main__":
    unittest.main()
