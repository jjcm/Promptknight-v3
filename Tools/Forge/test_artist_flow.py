"""CPU integration tests for the studio. No production images, model loads or network."""
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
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

        self.loader = self.enterContext(patch.object(artist.artist_loader, 'load', return_value=self.pipe))
        self.enterContext(patch.object(artist.Qwen3VlLoraMagicPrompt, 'from_pipeline', return_value=self.agent))
        self.enterContext(patch.object(artist.brief, 'choose', side_effect=cast))
        self.rank = self.enterContext(patch.object(artist.brief, 'ask', return_value={'order': [1,2,3]}))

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

    def test_reference_and_missing_receipt(self):
        subject().save('reference.jpg', format='JPEG')
        artist.main()
        self.assertEqual(self.image.size, (240,240))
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
