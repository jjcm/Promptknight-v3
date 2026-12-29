"""Geometry regression tests for the snow depth bake."""
import unittest

import numpy as np

from snowdrifts import CELL, N, X0, Y0, check_surface, pack


class SnowContact(unittest.TestCase):
    def setUp(self):
        self.cell = np.zeros(1, dtype=CELL)
        self.cell["key"][0] = X0 + 1024 * Y0
        self.samples = self.cell["sample"][0]
        self.keep = np.zeros((N + 1, N + 1), bool)
        self.terrain = np.zeros((Y0 + 2, X0 + 2), dtype="<i2")
        self.corners = self.terrain[-2:, -2:]

    def test_both_sides_of_diagonal(self):
        mid = N // 2
        self.keep[mid, mid] = True
        self.samples[mid, mid] = (105, 128)
        self.assertEqual(check_surface(self.cell, self.keep, self.terrain), 4)

    def test_steep_snow_lip_on_both_halves(self):
        mid = N // 2
        self.keep[mid, mid] = True
        # The midpoint is 187.5 cm from each edge. A 25 cm lift gives a
        # grade of 388/375, just under tan(46°). One more stored unit
        # (0.25 cm) takes the steepest child to 388.5/375, over the limit.
        for corners in ([[0, 338], [0, 338]], [[338, 0], [338, 0]],
                        [[0, 0], [338, 338]], [[338, 338], [0, 0]]):
            with self.subTest(corners=corners):
                self.corners[:] = corners
                self.samples[mid, mid] = (100, 128)
                self.assertEqual(check_surface(self.cell, self.keep, self.terrain), 4)
                self.samples[mid, mid] = (101, 128)
                with self.assertRaisesRegex(ValueError, "blocks a walkable face"):
                    check_surface(self.cell, self.keep, self.terrain)

    def test_existing_cliff_and_unreachable_sample(self):
        self.corners[0, 1] = 500
        self.samples[1, 1, 0] = 255
        self.assertEqual(check_surface(self.cell, self.keep, self.terrain), 2)

    def test_last_split_at_shared_boundary(self):
        # This child slopes along both axes. Its gradient goes from
        # (36, 386)/375 to (38, 388)/375. Only the combined slope
        # of the second case crosses the threshold.
        height = np.zeros((2 * N + 1, 2 * N + 1), dtype="u1")
        shade = np.zeros_like(height)
        ground = np.zeros((Y0 + 3, X0 + 3), dtype="<i2")
        ground[Y0:, :] = np.array([0, 350, 700])[:, None]
        height[N - 1, N] = 18
        self.assertTrue(pack(height, shade, 0, ground).startswith(b"PND1"))
        height[N - 1, N] = 19
        with self.assertRaisesRegex(ValueError, "blocks a walkable face"):
            pack(height, shade, 0, ground)

    def test_unmatched_edge(self):
        self.keep[1, 1] = True
        with self.assertRaisesRegex(ValueError, "unmatched terrain splits"):
            check_surface(self.cell, self.keep, self.terrain)


if __name__ == "__main__":
    unittest.main()
