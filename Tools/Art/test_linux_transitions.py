"""Checks for conservative bounds from the aggregate Linux shipping reports."""

import unittest
from linux_transitions import bounds, transitions


def window(phase='drop', start=0, at=.06, peak=45, slow=1, late=0, stall=0):
    return dict(phase=phase, a=start, b=start+15, at=start+at, total=15000, n=1700,
                peak=peak, slow=slow, late=late, stall=stall)


class TestBounds(unittest.TestCase):
    def test_at_is_end_and_relative_to_launch(self):
        self.assertEqual(bounds(window(start=23)), (45000, 45000, 60000))

    def test_only_slow_frame_was_later(self):
        self.assertEqual(bounds(window(at=14)), (0, 25000, 14000000))
        self.assertEqual(bounds(window(at=14, slow=2)), (0, 45000, 14000000))

    def test_nested_thresholds(self):
        self.assertEqual(bounds(window(at=1, peak=122, slow=4, late=1, stall=1))[1], 50000)
        self.assertEqual(bounds(window(at=1, peak=122, slow=4, late=2, stall=1))[1], 100000)
        self.assertEqual(bounds(window(at=1, peak=25, slow=0))[1], 25000)

    def test_rounding_around_cutoff(self):
        self.assertEqual(bounds(window(at=.0999))[:2], (45000, 45000))
        self.assertEqual(bounds(window(at=.1001))[:2], (0, 45000))
        self.assertEqual(bounds(window(at=.1002))[:2], (0, 25000))

    def test_inconsistent_counts_or_clock(self):
        for w in [window(slow=0), window(late=1), window(at=.04), window(at=16)]:
            with self.subTest(w=w), self.assertRaises(ValueError):
                bounds(w)

    def test_uses_first_window_of_each_phase(self):
        phases = ['countdown', 'drop', 'drop', 'battle', 'battle']
        run = [window(phase, start=i*15, peak=30+i) for i, phase in enumerate(phases)]
        result = transitions(run)
        self.assertEqual(result['drop'][0], 31000)
        self.assertEqual(result['battle'][0], 33000)
        with self.assertRaises(ValueError):
            transitions(run[1:])
        run[3]['a'] += .01
        with self.assertRaises(ValueError):
            transitions(run)


if __name__ == '__main__':
    unittest.main()
