"""Lock down the automatic rig choice at the local and model boundaries."""
import unittest
from unittest.mock import patch

import brief
import courier


class AutomaticBody(unittest.TestCase):
    def setUp(self):
        self.job = dict(id='p' + 'a' * 32, prompt='A six-legged field cricket with a satchel.')

    def test_legacy_body_never_reaches_the_classifier(self):
        for legacy in ('biped', 'radial', 'unknown', None, {'invalid': 'field'}):
            job = dict(self.job, rig=legacy)
            self.assertEqual(courier.spec(job), dict(self.job, rig='auto'))
            answer = dict(rig='crawler', name='Fennel', design=self.job['prompt'])
            with patch.object(brief, 'ask', return_value=answer) as ask:
                cast = brief.choose(None, job)
            self.assertEqual((cast['rig'], cast['pairs']), ('crawler', 3))
            self.assertEqual(ask.call_count, 1)
            self.assertEqual(ask.call_args[0][1], brief.INSTRUCTIONS)
            self.assertEqual(ask.call_args[0][2], [
                dict(type='text', text='Character description: "' + self.job['prompt'] + '"')])

    def test_reference_is_forwarded_without_legacy_preferences(self):
        ref = object()
        job = dict(self.job, prompt='A corgi carrying a satchel.', rig='hover')
        response = dict(rig='quadruped', name='Pip', design=job['prompt'])
        with patch.object(brief, 'ask', return_value=response) as ask:
            result = brief.choose(None, job, reference=ref)
        self.assertEqual(result['rig'], 'quadruped')
        self.assertEqual(ask.call_args[0][2][-1], dict(type='image', image=ref))
        self.assertIn('Determine anatomy', ask.call_args[0][1])

    def test_no_manual_fallback_for_unusable_answers(self):
        job = dict(self.job, rig='biped')
        with patch.object(brief, 'ask', return_value={'rig':'decline'}):
            self.assertIsNone(brief.choose(None, job))
        with patch.object(brief, 'ask', return_value={'rig':'arbitrary'}):
            with self.assertRaises(ValueError):
                brief.choose(None, job)


if __name__ == '__main__':
    unittest.main()
